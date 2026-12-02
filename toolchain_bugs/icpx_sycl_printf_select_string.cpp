// Reported: not yet (https://github.com/TApplencourt/ffmt/issues/113)
// icpx SYCL on PVC, -O2: printf("%s") of `s ? s : "(null)"` segfaults, even
// when s is a string literal; without the ternary, s itself prints.
//
//   icpx -fsycl -O2 icpx_sycl_printf_select_string.cpp && ./a.out
//   Segmentation fault
//   icpx -fsycl -O2 -DWITH_TERNARY=0 icpx_sycl_printf_select_string.cpp && ./a.out
//   hello world
//
// At -O0 both segfault; without the ternary that is AuroraBugTracking#132
// (icpx_sycl_O0_printf_char_pointer.cpp). The crash also loses the output of
// kernels that ran before it in the same program: one kernel per build.
#include <sycl/sycl.hpp>

#ifndef WITH_TERNARY
#define WITH_TERNARY 1
#endif

int main() {
  sycl::queue q;
  q.single_task([=] {
    const char *s = "hello world";
#if WITH_TERNARY
    ::sycl::ext::oneapi::experimental::printf("%s\n", s ? s : "(null)");
#else
    ::sycl::ext::oneapi::experimental::printf("%s\n", s);
#endif
  }).wait();
  return 0;
}
