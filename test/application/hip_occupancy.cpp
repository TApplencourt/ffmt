// Query the exact gfx942 image without re-compiling or launching the benchmark.
#include <cstdio>
#include <cstdlib>
#include <hip/hip_runtime.h>

static void check(hipError_t status) {
  if (status != hipSuccess) {
    std::fprintf(stderr, "HIP module query failed: %s\n",
                 hipGetErrorString(status));
    std::exit(1);
  }
}

int main(int argc, char **argv) {
  if (argc < 3)
    return 2;
  check(hipInit(0));
  hipDeviceProp_t props{};
  check(hipGetDeviceProperties(&props, 0));
  for (int i = 2; i < argc; ++i) {
    hipModule_t image;
    hipFunction_t kernel;
    check(hipModuleLoad(&image, argv[i]));
    check(hipModuleGetFunction(&kernel, image, argv[1]));
    int bytes, blocks;
    check(hipFuncGetAttribute(&bytes, HIP_FUNC_ATTRIBUTE_SHARED_SIZE_BYTES,
                              kernel));
    check(hipModuleOccupancyMaxActiveBlocksPerMultiprocessor(&blocks, kernel,
                                                             256, 0));
    std::printf("%d %d %d\n", bytes, blocks, props.maxThreadsPerMultiProcessor);
    check(hipModuleUnload(image));
  }
}
