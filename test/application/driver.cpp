// Numerical and text validation are outside the reported timing intervals.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

// The programming model, from the compiler, as in test/capture.hpp.
#if defined(SYCL_LANGUAGE_VERSION)
#define APP_BACKEND 3
#elif defined(__HIPCC__)
#define APP_BACKEND 2
#elif defined(__CUDACC__)
#define APP_BACKEND 1
#else
#error "Compile for CUDA, HIP or SYCL"
#endif
#ifndef APP_METHOD
#error "Set APP_METHOD explicitly: 0 no diagnostic, 1 printf, 2 ffmt"
#endif
#ifndef APP_KERNEL
#error "Set APP_KERNEL explicitly"
#endif

#if APP_BACKEND == 1
#include <cuda_runtime.h>
#define APP_GPU(name) cuda##name
#define APP_HD __host__ __device__
using AppDeviceProperties = cudaDeviceProp;
#elif APP_BACKEND == 2
#include <hip/hip_runtime.h>
#define APP_GPU(name) hip##name
#define APP_HD __host__ __device__
using AppDeviceProperties = hipDeviceProp_t;
#elif APP_BACKEND == 3
#include <sycl/sycl.hpp>
#define APP_HD
#else
#error "Unsupported APP_BACKEND"
#endif

#if APP_METHOD == 2
#include <ffmt/base.hpp>
#define APP_PRINT(native, formatted, ...) FFMT_PRINT(formatted __VA_OPT__(,) __VA_ARGS__)
#elif APP_METHOD == 1
#if APP_BACKEND == 3
#define APP_PRINT(native, formatted, ...) \
  ::sycl::ext::oneapi::experimental::printf(native __VA_OPT__(,) __VA_ARGS__)
#else
#define APP_PRINT(native, formatted, ...) ::printf(native __VA_OPT__(,) __VA_ARGS__)
#endif
#elif APP_METHOD == 0
#define APP_PRINT(native, formatted, ...) ((void)0)
#else
#error "Unsupported APP_METHOD"
#endif

#include "formats.hpp"

APP_HD inline void work_item(const double* input, double* output,
                             int n, int emit_count, int i) {
  if (i >= n) return;
  app::State state{};
  for (int k = 0; k < app::input_count; ++k)
    state.v[k] = input[static_cast<size_t>(k) * n + i];
  app::compute(state, i);
  // Keep the numerical outputs live across the diagnostic, as when inspecting
  // an intermediate value before committing it to the application's arrays.
  if (i < emit_count) app::emit_record(state, i);
  for (int k = 0; k < app::output_count; ++k)
    output[static_cast<size_t>(k) * n + i] = state.v[k];
}

#if APP_BACKEND == 1 || APP_BACKEND == 2
__global__ void app_kernel(const double* input, double* output, int n, int emit_count) {
  int i = static_cast<int>(blockIdx.x * blockDim.x + threadIdx.x);
  work_item(input, output, n, emit_count, i);
}
static void gpu_check(APP_GPU(Error_t) error) {
  if (error != APP_GPU(Success))
    throw std::runtime_error(APP_GPU(GetErrorString)(error));
}
#endif

static void json_string(const std::string& value) {
  fputc('"', stderr);
  for (unsigned char c : value) {
    if (c == '"' || c == '\\') { fputc('\\', stderr); fputc(c, stderr); }
    else if (c == '\n') fputs("\\n", stderr);
    else if (c == '\r') fputs("\\r", stderr);
    else if (c == '\t') fputs("\\t", stderr);
    else if (c < 0x20) fprintf(stderr, "\\u%04x", c);
    else fputc(c, stderr);
  }
  fputc('"', stderr);
}

static int integer(const char* text, const char* name, bool allow_zero = false) {
  char* end = nullptr;
  long long value = std::strtoll(text, &end, 10);
  if (!*text || *end || value < (allow_zero ? 0 : 1) || value > 100000000)
    throw std::runtime_error(std::string("Invalid ") + name);
  return static_cast<int>(value);
}

int main(int argc, char** argv) try {
  int n = 262144, emit_count = 0, warmups = 5, repetitions = 30, block = 256;
  std::string expected_device;
  for (int a = 1; a < argc; ++a) {
    if (a + 1 == argc) throw std::runtime_error("Every option needs a value");
    std::string option = argv[a++];
    if (option == "--n") n = integer(argv[a], "n");
    else if (option == "--emit") emit_count = integer(argv[a], "emit", true);
    else if (option == "--warmups") warmups = integer(argv[a], "warmups", true);
    else if (option == "--repetitions") repetitions = integer(argv[a], "repetitions");
    else if (option == "--block") block = integer(argv[a], "block");
    else if (option == "--expected-device") expected_device = argv[a];
    else throw std::runtime_error("Unknown option " + option);
  }
  if (emit_count > n || block > 1024)
    throw std::runtime_error("emit must be <= n, and block must be <= 1024");

  std::vector<double> input(static_cast<size_t>(n) * app::input_count);
  std::vector<double> output(static_cast<size_t>(n) * app::output_count);
  std::vector<double> reference(output.size());
  for (int i = 0; i < n; ++i) {
    app::State state{};
    app::initialize(state, i);
    for (int k = 0; k < app::input_count; ++k)
      input[static_cast<size_t>(k) * n + i] = state.v[k];
    app::compute(state, i);
    for (int k = 0; k < app::output_count; ++k)
      reference[static_cast<size_t>(k) * n + i] = state.v[k];
  }

  std::string device_name, runtime_version;
  const char* backend = nullptr;
  double* device_input = nullptr;
  double* device_output = nullptr;
  size_t input_bytes = input.size() * sizeof(double);
  size_t output_bytes = output.size() * sizeof(double);

#if APP_BACKEND == 1 || APP_BACKEND == 2
  int device = 0, version = 0;
  AppDeviceProperties properties{};
  gpu_check(APP_GPU(GetDevice)(&device));
  gpu_check(APP_GPU(GetDeviceProperties)(&properties, device));
  gpu_check(APP_GPU(RuntimeGetVersion)(&version));
  device_name = properties.name;
  runtime_version = std::to_string(version);
  if (block > properties.maxThreadsPerBlock)
    throw std::runtime_error("Block exceeds device limit");
#if APP_BACKEND == 1
  backend = "cuda";
  // 32 short records are far below this configured FIFO. Output is still
  // counted and checked; requested byte capacity alone cannot prove no loss.
  gpu_check(cudaDeviceSetLimit(cudaLimitPrintfFifoSize, 8 * 1024 * 1024));
#else
  backend = "hip";
#endif
  gpu_check(APP_GPU(Malloc)(reinterpret_cast<void**>(&device_input), input_bytes));
  gpu_check(APP_GPU(Malloc)(reinterpret_cast<void**>(&device_output), output_bytes));
  gpu_check(APP_GPU(Memcpy)(device_input, input.data(), input_bytes,
                           APP_GPU(MemcpyHostToDevice)));
  APP_GPU(Event_t) start_event, stop_event;
  gpu_check(APP_GPU(EventCreate)(&start_event));
  gpu_check(APP_GPU(EventCreate)(&stop_event));
#elif APP_BACKEND == 3
  backend = "sycl";
  sycl::queue queue{sycl::gpu_selector_v,
      [](sycl::exception_list errors) {
        for (const auto& error : errors) std::rethrow_exception(error);
      }, {sycl::property::queue::in_order{}, sycl::property::queue::enable_profiling{}}};
  if (!queue.get_device().is_gpu()) throw std::runtime_error("SYCL selected a non-GPU");
  device_name = queue.get_device().get_info<sycl::info::device::name>();
  runtime_version = queue.get_device().get_info<sycl::info::device::driver_version>();
  if (static_cast<size_t>(block) >
      queue.get_device().get_info<sycl::info::device::max_work_group_size>())
    throw std::runtime_error("Work-group exceeds device limit");
  device_input = sycl::malloc_device<double>(input.size(), queue);
  device_output = sycl::malloc_device<double>(output.size(), queue);
  if (!device_input || !device_output) throw std::runtime_error("SYCL allocation failed");
  queue.memcpy(device_input, input.data(), input_bytes).wait_and_throw();
#endif
  if (!expected_device.empty() && device_name.find(expected_device) == std::string::npos)
    throw std::runtime_error("Unexpected device: " + device_name);

  fprintf(stderr, "APP_JSON {\"kind\":\"device\",\"backend\":"); json_string(backend);
  fputs(",\"device\":", stderr); json_string(device_name);
  fputs(",\"runtime_version\":", stderr); json_string(runtime_version);
  fputs(",\"kernel\":", stderr); json_string(app::kernel_name);
  fprintf(stderr, ",\"method\":%d,\"n\":%d,\"emit\":%d,\"block\":%d,"
                  "\"format_case\":%d}\n", APP_METHOD, n, emit_count, block, app::format_case);

  using clock = std::chrono::steady_clock;
  for (int trial = 0; trial < warmups + repetitions; ++trial) {
    fprintf(stdout, "APP_BEGIN %d\n", trial);
    if (fflush(stdout)) throw std::runtime_error("stdout flush failed");
    auto wall_start = clock::now();
    double device_ms = -1;
#if APP_BACKEND == 1 || APP_BACKEND == 2
    gpu_check(APP_GPU(EventRecord)(start_event));
    app_kernel<<<(n + block - 1) / block, block>>>(device_input, device_output, n, emit_count);
    gpu_check(APP_GPU(GetLastError)());
    gpu_check(APP_GPU(EventRecord)(stop_event));
    gpu_check(APP_GPU(DeviceSynchronize)());
#elif APP_BACKEND == 3
    size_t global_size = static_cast<size_t>((n + block - 1) / block) * block;
    auto event = queue.parallel_for<class AppSyclKernel>(
        sycl::nd_range<1>{sycl::range<1>{global_size}, sycl::range<1>{static_cast<size_t>(block)}},
        [=](sycl::nd_item<1> item) {
          work_item(device_input, device_output, n, emit_count,
                    static_cast<int>(item.get_global_linear_id()));
        });
    event.wait_and_throw();
#endif
    if (fflush(stdout)) throw std::runtime_error("stdout flush failed");
    double wall_ms = std::chrono::duration<double, std::milli>(clock::now()-wall_start).count();
    fprintf(stdout, "APP_END %d\n", trial);
    if (fflush(stdout)) throw std::runtime_error("stdout flush failed");

#if APP_BACKEND == 1 || APP_BACKEND == 2
    float elapsed = 0;
    gpu_check(APP_GPU(EventElapsedTime)(&elapsed, start_event, stop_event));
    device_ms = elapsed;
    gpu_check(APP_GPU(Memcpy)(output.data(), device_output, output_bytes,
                             APP_GPU(MemcpyDeviceToHost)));
#elif APP_BACKEND == 3
    auto event_start = event.get_profiling_info<sycl::info::event_profiling::command_start>();
    auto event_end = event.get_profiling_info<sycl::info::event_profiling::command_end>();
    device_ms = static_cast<double>(event_end-event_start)*1e-6;
    queue.memcpy(output.data(), device_output, output_bytes).wait_and_throw();
#endif
    double max_abs_error = 0, max_scaled_error = 0;
    for (size_t k = 0; k < output.size(); ++k) {
      double actual = output[k], expected = reference[k];
      if (!std::isfinite(actual) || !std::isfinite(expected))
        throw std::runtime_error("Nonfinite numerical result");
      double difference = std::abs(actual-expected);
      double scale = std::max(1.0, std::abs(expected));
      max_abs_error = std::max(max_abs_error, difference);
      max_scaled_error = std::max(max_scaled_error, difference/scale);
      if (difference > 5e-12*scale)
        throw std::runtime_error("Numerical result differs from host reference");
    }
    fprintf(stderr, "APP_JSON {\"kind\":\"trial\",\"trial\":%d,\"warmup\":%s,"
                    "\"wall_ms\":%.17g,\"device_ms\":",
            trial, trial < warmups ? "true" : "false", wall_ms);
    if (device_ms < 0) fputs("null", stderr); else fprintf(stderr, "%.17g", device_ms);
    fprintf(stderr, ",\"max_abs_error\":%.17g,\"max_scaled_error\":%.17g,\"expected_records\":[",
            max_abs_error, max_scaled_error);
    bool first = true;
    if constexpr (APP_METHOD != 0) {
      for (int i = 0; i < emit_count; ++i) {
        app::State state{};
        for (int k = 0; k < app::input_count; ++k)
          state.v[k] = input[static_cast<size_t>(k)*n+i];
        app::compute(state, i);
        for (int k = 0; k < app::output_count; ++k)
          state.v[k] = output[static_cast<size_t>(k)*n+i];
        char record[1024];
        int length = app::expected_record(record, sizeof(record), state, i);
        if (length < 0 || static_cast<size_t>(length) >= sizeof(record))
          throw std::runtime_error("Expected record exceeds validation buffer");
        if (!first) fputc(',', stderr);
        json_string(std::string(record, static_cast<size_t>(length)));
        first = false;
      }
    }
    fputs("]}\n", stderr);
  }

#if APP_BACKEND == 1 || APP_BACKEND == 2
  gpu_check(APP_GPU(EventDestroy)(start_event));
  gpu_check(APP_GPU(EventDestroy)(stop_event));
  gpu_check(APP_GPU(Free)(device_output));
  gpu_check(APP_GPU(Free)(device_input));
#elif APP_BACKEND == 3
  sycl::free(device_output, queue);
  sycl::free(device_input, queue);
#endif
  return 0;
} catch (const std::exception& error) {
  fputs("APP_JSON {\"kind\":\"error\",\"message\":", stderr);
  json_string(error.what());
  fputs("}\n", stderr);
  return 1;
}
