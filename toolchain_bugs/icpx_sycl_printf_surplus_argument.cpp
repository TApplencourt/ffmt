// Reported: not yet
// icpx SYCL on PVC, -O0 and -O2: a printf whose format is picked at run time
// (`c ? f : g`, both in constant memory) and that gets more arguments than
// the format converts prints, then segfaults in the GPU driver
// (libze_intel_gpu.so) when the host waits for the kernel. The excess
// argument is allowed: "If the format is exhausted while arguments remain,
// the excess arguments are evaluated but are otherwise ignored" (C11
// 7.21.6.1p2).
//
//   icpx -fsycl -O2 icpx_sycl_printf_surplus_argument.cpp && ./a.out
//   v=1
//   Segmentation fault
//   icpx -fsycl -O2 -DWITH_SURPLUS=0 icpx_sycl_printf_surplus_argument.cpp && ./a.out
//   v=1
//
// With one format (-DWITH_TERNARY=0), the surplus argument segfaults at -O0
// only.
// icpx OpenMP (__spirv_ocl_printf) segfaults the same way with the picked
// format, at -O0 and -O2. ffmt avoids it: every format a print can pick on
// the specifiers path converts every argument.
#include <sycl/sycl.hpp>

#ifdef __SYCL_DEVICE_ONLY__
#define CONSTANT __attribute__((opencl_constant))
#else
#define CONSTANT
#endif
#ifndef WITH_SURPLUS
#define WITH_SURPLUS 1
#endif
#ifndef WITH_TERNARY
#define WITH_TERNARY 1
#endif

int main(int argc, char **) {
  int one = argc; // 1, unknown to the compiler
  sycl::queue q;
  q.single_task([=] {
    static const CONSTANT char f[] = "v=%d\n";
#if WITH_TERNARY
    static const CONSTANT char g[] = "w=%d\n";
  // Straight into the call: at -O0 a format pointer kept in a variable
  // segfaults even without the surplus argument.
  #define FORMAT (one == 1 ? f : g)
#else
  #define FORMAT f
#endif
#if WITH_SURPLUS
    ::sycl::ext::oneapi::experimental::printf(FORMAT, one, one);
#else
    ::sycl::ext::oneapi::experimental::printf(FORMAT, one);
#endif
  }).wait();
  return 0;
}
