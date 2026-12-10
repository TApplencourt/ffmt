// nvc++ OpenMP offload, -O2: a lambda's rvalue-reference parameter, passed
// on by reference through an identity function, is read from a bad address
// on the device: CUDA_ERROR_MISALIGNED_ADDRESS.
//
// Fine at -O0; fine at -O2 without the inner lambda, or with a named local
// instead of the parameter, or without the call to id.
//
// ffmt: the tests' PRINT (test/test_body.inc) is a lambda that hands each
// argument to ffmt through test_arg, which returns pointers and strings by
// T&& like id here: on the nvc++ -O2 id (225) every pointer and null-string
// case faults (fill:32, misc:18, null_string:1). ffmt alone prints them right.
//
// Seen with nvc++ 26.11 (x86-64), on an A100 (-gpu=cc80).
//
//   nvc++ -std=c++20 -mp=gpu -gpu=cc80 -O2 nvcxx_omp_O2_lambda_param_through_identity.cpp -o identity
//   OMP_TARGET_OFFLOAD=MANDATORY ./identity
//
// Expected: 0xdeadbeef. nvc++ -O2: "Accelerator Fatal Error: call to
// cuMemcpyDtoHAsync returned error 716 (CUDA_ERROR_MISALIGNED_ADDRESS)".
#include <cstdio>

template <typename T> T &&id(T &&v) { return static_cast<T &&>(v); }
template <typename T> void show(const T &a) { printf("%p\n", a); }

int main() {
  // Defined outside the target region: a generic lambda written inside one
  // crashes nvc++ (nvcxx_omp_target_generic_lambda.cpp); this one is not
  // generic, but the tests' is.
  auto c = [=] {
    [](void *&&a) { show(id(static_cast<void *&&>(a))); }(reinterpret_cast<void *>(0xdeadbeef));
  };
#pragma omp target teams distribute parallel for
  for (int i = 0; i < 1; i++) c();
  return 0;
}
