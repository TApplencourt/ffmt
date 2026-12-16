// nvc++ OpenMP offload, -O2: a lambda's rvalue-reference parameter, passed
// on by reference through an identity function, is read from a bad address
// on the device, and the program dies (exit 1):
//
//   Accelerator Fatal Error: call to cuMemcpyDtoHAsync returned error 716
//   (CUDA_ERROR_MISALIGNED_ADDRESS): Misaligned address
//
// Fine at -O0 (prints 0xdeadbeef, exit 0); fine at -O2 without the inner
// lambda, or without id.
// clang 23.1.6 (-fopenmp --offload-arch=sm_80 -O2) runs it: exit 0.
//
// ffmt: the tests' PRINT (test/test_body.inc) is a lambda that hands each
// argument to ffmt through test_arg, which returns pointers and strings by
// T&& like id here: on the nvc++ -O2 id (225) the pointer and null-string
// cases fault (fill:32, pointer:1, null_string:1). ffmt alone prints them right.
//
// Seen with nvc++ 26.11 (x86-64), on an A100 (-gpu=cc80).
//
//   nvc++ -std=c++20 -mp=gpu -gpu=cc80 -O2 nvcxx_omp_O2_lambda_param_through_identity.cpp -o identity
//   OMP_TARGET_OFFLOAD=MANDATORY ./identity
//
// Expected: 0xdeadbeef, exit 0. nvc++ -O2: the fatal error above, exit 1.
#include <cstdio>
template <typename T> T &&id(T &&v) { return static_cast<T &&>(v); }
template <typename T> void show(const T &a, unsigned long *r) { *r = reinterpret_cast<unsigned long>(a); }
int main() {
  unsigned long r = 0;
  auto c = [](unsigned long *r) {
    [r](void *&&a) { show(id(static_cast<void *&&>(a)), r); }(reinterpret_cast<void *>(0xdeadbeef));
  };
#pragma omp target map(from : r)
  c(&r);
  printf("%#lx\n", r);
  return r != 0xdeadbeef;
}
