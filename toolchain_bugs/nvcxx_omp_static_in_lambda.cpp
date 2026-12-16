// nvc++ OpenMP offload: a lambda with a static local, called in a target
// region. nvc++ does not support static locals in device routines and says
// so, but only as a warning (-Werror does not make it an error), then:
//
//   NVC++-W-1057-Static variables are not supported in acc routine
//
//   -O0: the device code calls the lambda without defining it, which its own
//        device compiler rejects:
//        nvnvvmd: error: ... parse use of undefined value '@_ZZ4mainENKUlvE_clEv'
//   -O2: it builds, and the kernel faults (Accelerator Fatal Error), exit 1.
//
// clang 23.1.6 (-fopenmp --offload-arch=sm_80 -O2) runs it: exit 0. A
// function called in a target region is implicitly declare target, and so
// are its static locals.
//
// ffmt's tests hit it: the sweeps (test/sweep_values.inc) read a static table
// (static to avoid llvm#245290), and the nvc++ ids run each case in a lambda
// (test/capture.hpp), so the sweeps and buffer_cap did not compile on 224
// (-O0) and faulted on 225 (-O2), until the sweeps computed 10^j instead.
//
// Seen with nvc++ 26.11 (x86-64), on an A100 (-gpu=cc80).
//
//   nvc++ -std=c++20 -mp=gpu -gpu=cc80 -O2 nvcxx_omp_static_in_lambda.cpp -o static_in_lambda
//   OMP_TARGET_OFFLOAD=MANDATORY ./static_in_lambda
//
// Expected: builds, prints r=1, exit 0. nvc++: the warning, then -O0 does
// not build and -O2 faults, exit 1.
#include <cstdio>
int main() {
  int r = 0;
  auto c = [] { static int s = 1; [](int a) { printf("%d\n", a); }(s); return s; };
#pragma omp target map(from : r)
  r = c();
  printf("r=%d\n", r);
  return r != 1;
}
