// The body of every test file, each its own binary: main() prints each
// RUN(...) case of TEST_INC through {fmt} on the host (the reference pass),
// then through ffmt on the device, one case at a time, and compares the two
// as it goes (tap_reporter, capture.hpp). Only how a case reaches the device
// depends on the programming model: DEVICE_RUN, in capture.hpp. An exception
// (a SYCL error, say) ends the binary like a crash: in the test it names.
//
// The reference pass is in an object of its own, the same file built with
// -DFFMT_REFERENCE_PASS by FFMT_ORACLE_CXX without the id's flags
// (Makefile.id): {fmt}'s header templates are part of the reference, and
// with the id's -ffast-math they printed a NaN as a number.
#include "capture.hpp"

#define STR2(a) #a
#define STR(a) STR2(a)

#ifdef FFMT_REFERENCE_PASS
// A function body: a file's own declarations stay local to the pass, and
// RUN(...) sits at the top level of a function body.
void ffmt_reference_pass(tap_reporter &_t) {
  [[maybe_unused]] ieee_subnormals _ieee;  // {fmt} without FTZ/DAZ
#define FFMT_STD_PATH
#define PRINT(fmt_str, ...) \
  std::cout << ffmt_reference(fmt_str __VA_OPT__(,) __VA_ARGS__)
#define PRINTLN(fmt_str, ...) \
  std::cout << ffmt_reference<true>(fmt_str __VA_OPT__(,) __VA_ARGS__)
#define RUN(...) do { _t.reference_begin(); \
  for (int _i = 0; _i < N; _i++) { __VA_ARGS__; } _t.reference_end(); } while (0)
#define RUN_PARALLEL(n, ...) do { _t.reference_begin(); \
  for (int _i = 0; _i < n; _i++) { __VA_ARGS__; } _t.reference_end(); } while (0)
#include TEST_INC
}
#else
void ffmt_reference_pass(tap_reporter &_t);

int main() try {
  TEST_SETUP
  tap_reporter _t{STR(TEST_NAME)};
  fprintf(stderr, "# device: %s\n", std::string(TEST_DEVICE).c_str());

  ffmt_reference_pass(_t);
  _t.plan();

  // In its own lambda: a file's own declarations stay local to the pass,
  // and RUN(...) sits at the top level of a function body.
  [&]() {
// Each argument through test_arg (capture.hpp): a generic lambda, not a
// macro over the arguments, whose commas a braced argument (point{1, 2})
// would split; the format string stays a literal in its body.
#define PRINT(fmt_str, ...) [](auto &&..._a) { \
  FFMT_PRINT(fmt_str __VA_OPT__(, test_arg(static_cast<decltype(_a) &&>(_a))...)); }(__VA_ARGS__)
#define PRINTLN(fmt_str, ...) [](auto &&..._a) { \
  FFMT_PRINTLN(fmt_str __VA_OPT__(, test_arg(static_cast<decltype(_a) &&>(_a))...)); }(__VA_ARGS__)
#define RUN DEVICE_RUN
#define RUN_PARALLEL DEVICE_RUN_PARALLEL
#include TEST_INC
#undef RUN_PARALLEL
#undef RUN
#undef PRINTLN
#undef PRINT
  }();

  return _t.status();
} catch (const std::exception& error) {
  fprintf(stderr, "# exception: %s\n", error.what());
  return 1;
}
#endif
