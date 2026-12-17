#include <cuda.h>
#include <cstdio>
#include <cstdlib>

static void check(CUresult result, const char *what) {
  if (result == CUDA_SUCCESS) return;
  const char *text = nullptr;
  cuGetErrorString(result, &text);
  std::fprintf(stderr, "%s: %s\n", what, text ? text : "unknown CUDA driver error");
  std::exit(1);
}

int main(int argc, char **argv) {
  if (argc != 3) {
    std::fprintf(stderr, "Usage: %s KERNEL.cubin MANGLED_ENTRY\n", argv[0]);
    return 2;
  }
  check(cuInit(0), "cuInit");
  CUdevice device;
  check(cuDeviceGet(&device, 0), "cuDeviceGet");
  char name[256] = {};
  check(cuDeviceGetName(name, sizeof(name), device), "cuDeviceGetName");
  int max_threads = 0, warp_size = 0, multi_processors = 0;
  check(cuDeviceGetAttribute(&max_threads, CU_DEVICE_ATTRIBUTE_MAX_THREADS_PER_MULTIPROCESSOR,
                             device), "max threads/SM");
  check(cuDeviceGetAttribute(&warp_size, CU_DEVICE_ATTRIBUTE_WARP_SIZE, device), "warp size");
  check(cuDeviceGetAttribute(&multi_processors, CU_DEVICE_ATTRIBUTE_MULTIPROCESSOR_COUNT,
                             device), "SM count");
  CUcontext context;
  CUctxCreateParams context_params = {};
  check(cuCtxCreate(&context, &context_params, 0, device), "cuCtxCreate");
  CUmodule module;
  check(cuModuleLoad(&module, argv[1]), "cuModuleLoad");
  CUfunction function;
  check(cuModuleGetFunction(&function, module, argv[2]), "cuModuleGetFunction");
  int registers = 0, shared = 0, local = 0, max_threads_block = 0;
  check(cuFuncGetAttribute(&registers, CU_FUNC_ATTRIBUTE_NUM_REGS, function), "registers");
  check(cuFuncGetAttribute(&shared, CU_FUNC_ATTRIBUTE_SHARED_SIZE_BYTES, function), "shared");
  check(cuFuncGetAttribute(&local, CU_FUNC_ATTRIBUTE_LOCAL_SIZE_BYTES, function), "local");
  check(cuFuncGetAttribute(&max_threads_block, CU_FUNC_ATTRIBUTE_MAX_THREADS_PER_BLOCK, function),
        "max threads per block");
  int blocks = 0;
  check(cuOccupancyMaxActiveBlocksPerMultiprocessor(&blocks, function, 256, 0),
        "cuOccupancyMaxActiveBlocksPerMultiprocessor");
  std::printf("{\"device\":\"%s\",\"entry\":\"%s\",\"block_size\":256,"
              "\"registers\":%d,\"shared_bytes\":%d,\"local_bytes\":%d,"
              "\"max_threads_per_block\":%d,\"max_active_blocks_per_sm\":%d,"
              "\"max_threads_per_sm\":%d,\"warp_size\":%d,\"sm_count\":%d,"
              "\"theoretical_active_warps_per_sm\":%d,"
              "\"theoretical_occupancy_fraction\":%.17g}\n",
              name, argv[2], registers, shared, local, max_threads_block, blocks, max_threads,
              warp_size, multi_processors, blocks * 256 / warp_size,
              static_cast<double>(blocks * 256) / max_threads);
  check(cuModuleUnload(module), "cuModuleUnload");
  check(cuCtxDestroy(context), "cuCtxDestroy");
  return 0;
}
