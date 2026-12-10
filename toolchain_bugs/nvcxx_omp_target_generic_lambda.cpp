// nvc++ OpenMP offload: a generic lambda (an `auto` parameter) written inside
// a target region crashes the front end:
//
//   internal error: assertion failed at: "lexical.h", line 3991 in get_last_token
//
// The same lambda defined before the region and called inside it compiles,
// as does one in a function template that the region calls. -mp (host only),
// and `omp parallel for` with -mp=gpu, compile it too.
//
// ffmt: the tests' PRINT macro (test/test_body.inc) is a generic lambda
// written in the RUN target region (test/capture.hpp), so with nvc++
// DEVICE_RUN runs the case in a lambda written before the region.
//
// Seen with nvc++ 26.5 and 26.11 (x86-64, -gpu=cc80), at -O0 and -O2.
// clang 23.1.6 (-fopenmp --offload-arch=sm_80 -O2) builds it; it exits 0.
//
//   nvc++ -std=c++20 -mp=gpu -gpu=cc80 nvcxx_omp_target_generic_lambda.cpp -o generic_lambda
//   OMP_TARGET_OFFLOAD=MANDATORY ./generic_lambda
//
// Expected: builds, exit 0. nvc++: the internal error above.
int main() {
  int r = 0;
#pragma omp target map(from : r)
  r = [](auto x) { return x + 1; }(41);
  return r != 42;
}
