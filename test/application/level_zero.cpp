// Query the final IGC program image outside measured launches. localMemSize
// before setting kernel arguments is the static allocation per work-group.
#include <fstream>
#include <iostream>
#include <level_zero/ze_api.h>
#include <stdexcept>
#include <sycl/ext/oneapi/backend/level_zero.hpp>
#include <sycl/ext/oneapi/group_local_memory.hpp>
#include <sycl/sycl.hpp>
#include <vector>

constexpr auto backend = sycl::backend::ext_oneapi_level_zero;

static void check(ze_result_t result) {
  if (result != ZE_RESULT_SUCCESS)
    throw std::runtime_error("Level Zero error " + std::to_string(result));
}

static unsigned local_bytes(ze_kernel_handle_t kernel) {
  ze_kernel_properties_t props{};
  props.stype = ZE_STRUCTURE_TYPE_KERNEL_PROPERTIES;
  check(zeKernelGetProperties(kernel, &props));
  return props.localMemSize;
}

template <bool Shared> class LocalControl;

template <bool Shared> static unsigned control(sycl::queue &queue) {
  using Name = LocalControl<Shared>;
  int *values = sycl::malloc_shared<int>(1024, queue);
  if (!values)
    throw std::bad_alloc();
  queue
      .parallel_for<Name>(
          sycl::nd_range<1>(1024, 256),
          [=](sycl::nd_item<1> item) {
            int i = item.get_global_linear_id();
            if constexpr (Shared) {
              auto data = sycl::ext::oneapi::group_local_memory_for_overwrite<
                  int[1024]>(item.get_group());
              int lane = item.get_local_linear_id();
              for (int j = 0; j < 4; ++j)
                (*data)[lane + 256 * j] = i + j;
              sycl::group_barrier(item.get_group());
              values[i] =
                  (*data)[(lane + 1) % 256 + 256 * item.get_group_linear_id()];
            } else {
              values[i] = i;
            }
          })
      .wait_and_throw();
  for (int i = 0; i < 1024; ++i) {
    int expected = Shared ? (i / 256) * 257 + (i + 1) % 256 : i;
    if (values[i] != expected)
      throw std::runtime_error("Invalid control result");
  }
  sycl::free(values, queue);
  auto bundle = sycl::get_kernel_bundle<sycl::bundle_state::executable>(
      queue.get_context(), {queue.get_device()}, {sycl::get_kernel_id<Name>()});
  auto kernel = bundle.template get_kernel<Name>();
  return local_bytes(sycl::get_native<backend>(kernel));
}

int main(int argc, char **argv) {
  sycl::queue queue;
  if (!queue.get_device().is_gpu() || queue.get_backend() != backend)
    throw std::runtime_error("Expected a Level Zero GPU");
  if (argc == 1) {
    auto zero = control<false>(queue);
    auto positive = control<true>(queue);
    std::cout << zero << " " << positive << std::endl;
    return zero != 0 || positive != 4096;
  }
  if (argc < 3)
    return 2;
  auto context = sycl::get_native<backend>(queue.get_context());
  auto device = sycl::get_native<backend>(queue.get_device());
  for (int i = 2; i < argc; ++i) {
    std::ifstream input(argv[i], std::ios::binary);
    std::vector<unsigned char> image(std::istreambuf_iterator<char>(input), {});
    if (image.empty())
      throw std::runtime_error("Missing native image");
    ze_module_desc_t desc{};
    desc.stype = ZE_STRUCTURE_TYPE_MODULE_DESC;
    desc.format = ZE_MODULE_FORMAT_NATIVE;
    desc.inputSize = image.size();
    desc.pInputModule = image.data();
    ze_module_handle_t module;
    check(zeModuleCreate(context, device, &desc, &module, nullptr));
    ze_kernel_desc_t kd{};
    kd.stype = ZE_STRUCTURE_TYPE_KERNEL_DESC;
    kd.pKernelName = argv[1];
    ze_kernel_handle_t kernel;
    check(zeKernelCreate(module, &kd, &kernel));
    std::cout << local_bytes(kernel) << std::endl;
    check(zeKernelDestroy(kernel));
    check(zeModuleDestroy(module));
  }
}
