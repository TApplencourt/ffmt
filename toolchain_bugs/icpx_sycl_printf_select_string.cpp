// Reported: not yet (https://github.com/TApplencourt/ffmt/issues/113)
// icpx SYCL on PVC: printf("%s") of `s ? s : "(null)"` segfaults at -O0 and
// -O2, even when s is a string literal. The literal itself prints; through a
// local pointer it fails at -O0 only (icpx_sycl_O0_printf_char_pointer.cpp).
#include <sycl/sycl.hpp>

int main() {
  sycl::queue q;
  q.single_task([=] {
    const char *s = "hello world";
    ::sycl::ext::oneapi::experimental::printf("%s\n", s ? s : "(null)");
  }).wait();
  return 0;
}
