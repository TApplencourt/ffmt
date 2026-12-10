// nvc++ OpenMP offload: a lambda with a static local, called in a target
// region. nvc++ does not support static locals in device routines and says
// so, but only as a warning (-Werror does not make it an error), then:
//
//   NVC++-W-1057-Static variables are not supported in acc routine
//
//   -O0: the device code calls the lambda without defining it, which its own
//        device compiler rejects:
//        nvnvvmd: error: ... parse use of undefined value '@_ZZ4mainENKUlvE_clEv'
//   -O2: it builds, and the kernel faults:
//        Accelerator Fatal Error: ... error 719 (CUDA_ERROR_LAUNCH_FAILED)
//
// Without the nested lambda, -O0 builds and prints 1; -O2 still faults.
// clang OpenMP (23.1.6) prints 1 at -O0 and -O2: a function called in a
// target region is implicitly declare target, and so are its static locals.
//
// ffmt: the sweeps (test/sweep_values.inc) read a static table, static to
// avoid llvm#245290, and the nvc++ ids run each case in a lambda
// (test/capture.hpp): the sweeps and buffer_cap do not compile on 224 (-O0)
// and fault on 225 (-O2).
//
// Seen with nvc++ 26.11 (x86-64), on an A100 (-gpu=cc80).
//
//   nvc++ -std=c++20 -mp=gpu -gpu=cc80 -O0 nvcxx_omp_static_in_lambda.cpp -o static_in_lambda
//   nvc++ -std=c++20 -mp=gpu -gpu=cc80 -O2 nvcxx_omp_static_in_lambda.cpp -o static_in_lambda
//   OMP_TARGET_OFFLOAD=MANDATORY ./static_in_lambda
//
// Expected: compiles, prints 1. nvc++: the warning, then the errors above.
#include <cstdio>

int main() {
  auto c = [] { static int s = 1; [](int a) { printf("%d\n", a); }(s); };
#pragma omp target
  c();
}
