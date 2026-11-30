// Not reported yet. Related to AuroraBugTracking#132
// (icpx_sycl_O0_printf_char_pointer.cpp), but the format string itself, in
// OpenMP, without %s.
//
// icpx -fiopenmp -fopenmp-targets=spir64 -O0: __spirv_ocl_printf called
// through a wrapper function segfaults, even an always_inline one; called
// directly with the same constant literal it prints. -O2 prints both.
#include <cstdio>

#if defined(__SPIR__) || defined(__SPIRV__)
#define CONST_AS __attribute__((opencl_constant))
template <typename... Args>
extern int __spirv_ocl_printf(const CONST_AS char *, Args...);
#define DEVICE_PRINTF __spirv_ocl_printf
#else  // host pass of the same file
#define CONST_AS
#define DEVICE_PRINTF ::printf
#endif

template <typename... Args>
__attribute__((always_inline)) inline int wrapper(
    const CONST_AS char *fmt, Args... args) {
  return DEVICE_PRINTF(fmt, args...);
}

int main() {
#pragma omp target
  {
    static constexpr CONST_AS char direct[] = "direct\n";
    DEVICE_PRINTF(direct);  // prints
  }
#pragma omp target
  {
    static constexpr CONST_AS char wrapped[] = "wrapped\n";
    wrapper(wrapped);  // segfaults at -O0
  }
  return 0;
}
