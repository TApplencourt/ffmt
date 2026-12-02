// Reported: not yet (https://github.com/TApplencourt/ffmt/issues/116)
// AdaptiveCpp 25.10.0 generic target: sycl::stream prints a string as a printf
// format on NVIDIA and AMD GPUs ('%%' prints '%', '%d' reads a missing
// argument); on the host backend the same binary prints it verbatim.
//
//   acpp --acpp-targets=generic acpp_stream_percent.cpp
//   ACPP_VISIBILITY_MASK=cuda ./a.out    # V100; hip on MI300X: the same
//   50% left
//   ACPP_VISIBILITY_MASK=omp ./a.out
//   50%% left
#include <sycl/sycl.hpp>

int main() {
  sycl::queue q;
  q.submit([&](sycl::handler &cgh) {
    sycl::stream os(1024, 256, cgh);
    cgh.single_task([=] { os << "50%% left\n"; });
  }).wait();
  return 0;
}
