// Numerical and text validation are outside the reported timing intervals.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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

// The work items i = 0, stride, 2 * stride, ... print, emit_count of them:
// stride 1 keeps them in one wavefront, 64 puts each in its own on every GPU.
APP_HD inline void work_item(const double* input, double* output,
                             int n, int emit_count, int stride, int i) {
  if (i >= n) return;
  app::State state{};
  for (int k = 0; k < app::input_count; ++k)
    state.v[k] = input[static_cast<size_t>(k) * n + i];
  app::compute(state, i);
  // Keep the numerical outputs live across the diagnostic, as when inspecting
  // an intermediate value before committing it to the application's arrays.
  if (i % stride == 0 && i / stride < emit_count) app::emit_record(state, i);
  for (int k = 0; k < app::output_count; ++k)
    output[static_cast<size_t>(k) * n + i] = state.v[k];
}

#if APP_BACKEND == 1 || APP_BACKEND == 2
__global__ void app_kernel(const double* input, double* output, int n, int emit_count,
                           int stride) {
  int i = static_cast<int>(blockIdx.x * blockDim.x + threadIdx.x);
  work_item(input, output, n, emit_count, stride, i);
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

static int integer(const char* text, const char* name, long most = 1000) {
  char* end = nullptr;
  long value = std::strtol(text, &end, 10);
  if (!*text || *end || value < 0 || value > most)
    throw std::runtime_error(std::string("Invalid ") + name);
  return static_cast<int>(value);
}

// "0,1,32": a comma-separated list of integers.
static std::vector<int> integers(const char* text, const char* name, long most) {
  std::vector<int> values;
  std::string all(text);
  for (size_t start = 0, end; start <= all.size(); start = end + 1) {
    end = std::min(all.find(',', start), all.size());
    values.push_back(integer(all.substr(start, end - start).c_str(), name, most));
  }
  return values;
}

// The host's input and reference, in one file: false if it does not
// exist; one of another size is an error.
static bool read_host(const std::string& path, std::vector<double>& input,
                      std::vector<double>& reference) {
  FILE* file = fopen(path.c_str(), "rb");
  if (!file) return false;
  bool whole = fread(input.data(), sizeof(double), input.size(), file) == input.size() &&
               fread(reference.data(), sizeof(double), reference.size(), file) == reference.size() &&
               fgetc(file) == EOF;
  fclose(file);
  if (!whole) throw std::runtime_error("Host file of the wrong size: " + path);
  return true;
}

// Through a temporary file, so that no process reads a partial one.
static void write_host(const std::string& path, const std::vector<double>& input,
                       const std::vector<double>& reference) {
  std::string temporary = path + ".tmp";
  FILE* file = fopen(temporary.c_str(), "wb");
  if (!file) throw std::runtime_error("Cannot write " + temporary);
  bool whole = fwrite(input.data(), sizeof(double), input.size(), file) == input.size() &&
               fwrite(reference.data(), sizeof(double), reference.size(), file) == reference.size();
  if (fclose(file) || !whole || std::rename(temporary.c_str(), path.c_str()))
    throw std::runtime_error("Cannot write " + path);
}

// test/application/README.md: the protocol's sizes. The smoke runs take
// the default work items; run.py passes the full runs' grid, large enough to
// fill the GPU, so that the registers a print adds can cost occupancy.
constexpr int smoke_work_items = 262144, block = 256;

int main(int argc, char** argv) try {
  // <emits> and <strides> are lists, one condition each: the process runs
  // <warmups> + <repetitions> launches of each in turn (run.py passes every
  // condition of every round: one GPU context and host file for them all).
  if (argc < 4 || argc > 7)
    throw std::runtime_error(
        "usage: <emits> <warmups> <repetitions> [<work items> [<host file> [<strides>]]]");
  const std::vector<int> emits = integers(argv[1], "emit", 1000);
  const int warmups = integer(argv[2], "warmups"), repetitions = integer(argv[3], "repetitions");
  const int n = argc > 4 ? integer(argv[4], "work items", 1L << 26) : smoke_work_items;
  if (n == 0 || n % block) throw std::runtime_error("Work items must be a multiple of 256");
  const std::vector<int> strides =
      argc == 7 ? integers(argv[6], "stride", 1L << 20) : std::vector<int>(emits.size(), 1);
  if (strides.size() != emits.size()) throw std::runtime_error("One stride per emit count");
  for (size_t c = 0; c < emits.size(); ++c)
    if (strides[c] == 0 || static_cast<long>(emits[c]) * strides[c] > n)
      throw std::runtime_error("Invalid stride");

  std::vector<double> input(static_cast<size_t>(n) * app::input_count);
  std::vector<double> output(static_cast<size_t>(n) * app::output_count);
  std::vector<double> reference(output.size());
  // The input and the host reference are the same for every variant of a
  // kernel: run.py passes one file per kernel, which the first process
  // writes and the others read, instead of computing them again.
  const char* host_file = argc >= 6 ? argv[5] : nullptr;
  if (!host_file || !read_host(host_file, input, reference)) {
    for (int i = 0; i < n; ++i) {
      app::State state{};
      app::initialize(state, i);
      for (int k = 0; k < app::input_count; ++k)
        input[static_cast<size_t>(k) * n + i] = state.v[k];
      app::compute(state, i);
      for (int k = 0; k < app::output_count; ++k)
        reference[static_cast<size_t>(k) * n + i] = state.v[k];
    }
    if (host_file) write_host(host_file, input, reference);
  }

  std::string device_name, runtime_version;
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
  gpu_check(APP_GPU(Malloc)(reinterpret_cast<void**>(&device_input), input_bytes));
  gpu_check(APP_GPU(Malloc)(reinterpret_cast<void**>(&device_output), output_bytes));
  gpu_check(APP_GPU(Memcpy)(device_input, input.data(), input_bytes,
                           APP_GPU(MemcpyHostToDevice)));
  APP_GPU(Event_t) start_event, stop_event;
  gpu_check(APP_GPU(EventCreate)(&start_event));
  gpu_check(APP_GPU(EventCreate)(&stop_event));
#elif APP_BACKEND == 3
  sycl::queue queue{sycl::gpu_selector_v,
      [](sycl::exception_list errors) {
        for (const auto& error : errors) std::rethrow_exception(error);
      }, {sycl::property::queue::in_order{}, sycl::property::queue::enable_profiling{}}};
  if (!queue.get_device().is_gpu()) throw std::runtime_error("SYCL selected a non-GPU");
  device_name = queue.get_device().get_info<sycl::info::device::name>();
  runtime_version = queue.get_device().get_info<sycl::info::device::driver_version>();
  device_input = sycl::malloc_device<double>(input.size(), queue);
  device_output = sycl::malloc_device<double>(output.size(), queue);
  if (!device_input || !device_output) throw std::runtime_error("SYCL allocation failed");
  queue.memcpy(device_input, input.data(), input_bytes).wait_and_throw();
#endif

  fputs("APP_JSON {\"kind\":\"device\",\"device\":", stderr); json_string(device_name);
  fputs(",\"runtime_version\":", stderr); json_string(runtime_version);
  fputs("}\n", stderr);

  using clock = std::chrono::steady_clock;
  // Every launch computes the same outputs: the first one's are copied back
  // and checked, and give every launch's expected records. Checking each of
  // 4194304 work items after each launch took most of a process's time.
  double max_scaled_error = 0;
  const int per_condition = warmups + repetitions;
  for (int trial = 0; trial < per_condition * static_cast<int>(emits.size()); ++trial) {
    const int emit_count = emits[trial / per_condition], stride = strides[trial / per_condition];
    fprintf(stdout, "APP_BEGIN %d\n", trial);
    if (fflush(stdout)) throw std::runtime_error("stdout flush failed");
    auto wall_start = clock::now();
    double device_ms;
#if APP_BACKEND == 1 || APP_BACKEND == 2
    gpu_check(APP_GPU(EventRecord)(start_event));
    app_kernel<<<(n + block - 1) / block, block>>>(device_input, device_output, n, emit_count,
                                                     stride);
    gpu_check(APP_GPU(GetLastError)());
    gpu_check(APP_GPU(EventRecord)(stop_event));
    gpu_check(APP_GPU(DeviceSynchronize)());
#elif APP_BACKEND == 3
    size_t global_size = static_cast<size_t>((n + block - 1) / block) * block;
    auto event = queue.parallel_for<class AppSyclKernel>(
        sycl::nd_range<1>{sycl::range<1>{global_size}, sycl::range<1>{static_cast<size_t>(block)}},
        [=](sycl::nd_item<1> item) {
          work_item(device_input, device_output, n, emit_count, stride,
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
    if (trial == 0)
      gpu_check(APP_GPU(Memcpy)(output.data(), device_output, output_bytes,
                               APP_GPU(MemcpyDeviceToHost)));
#elif APP_BACKEND == 3
    auto event_start = event.get_profiling_info<sycl::info::event_profiling::command_start>();
    auto event_end = event.get_profiling_info<sycl::info::event_profiling::command_end>();
    device_ms = static_cast<double>(event_end-event_start)*1e-6;
    if (trial == 0) queue.memcpy(output.data(), device_output, output_bytes).wait_and_throw();
#endif
    for (size_t k = 0; trial == 0 && k < output.size(); ++k) {
      double actual = output[k], expected = reference[k];
      if (!std::isfinite(actual) || !std::isfinite(expected))
        throw std::runtime_error("Nonfinite numerical result");
      double difference = std::abs(actual-expected);
      double scale = std::max(1.0, std::abs(expected));
      max_scaled_error = std::max(max_scaled_error, difference/scale);
      if (difference > 5e-12*scale)
        throw std::runtime_error("Numerical result differs from host reference");
    }
    fprintf(stderr, "APP_JSON {\"kind\":\"trial\",\"trial\":%d,\"m\":%d,\"stride\":%d,"
                    "\"wall_ms\":%.17g,\"device_ms\":%.17g,\"max_scaled_error\":%.17g,"
                    "\"expected_records\":[",
            trial, emit_count, stride, wall_ms, device_ms, max_scaled_error);
    bool first = true;
    if constexpr (APP_METHOD != 0) {
      for (int i = 0; i < emit_count * stride; i += stride) {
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
