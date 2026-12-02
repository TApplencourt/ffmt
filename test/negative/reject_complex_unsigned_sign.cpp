// Explicit signs remain invalid for unsigned components. The formatter's
// own separator between real and imaginary parts is independent of that rule.
#include "negative.hpp"
#include <complex>
#ifdef NEG_CHECK_FMT
#include <fmt/std.h>
#endif
int main() {
  NEG_EXPECT_REJECTED("{:+}", std::complex<unsigned>(1, 2));
}
