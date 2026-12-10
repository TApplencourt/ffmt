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
// written in the RUN target region (test/capture.hpp), so 47 of the 50 test
// files of the nvc++ -mp=gpu ids hit it.
//
// Seen with nvc++ 26.5 and 26.11 (x86-64, -gpu=cc80), at -O0 and -O2.
//
//   nvc++ -mp=gpu -gpu=cc80 nvcxx_omp_target_generic_lambda.cpp -o generic_lambda
//
// Expected: compiles. nvc++: the internal error above.
int main() {
#pragma omp target
  [](auto) {}(0);
}
