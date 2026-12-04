// A spec on std::complex applies to both parts, so a type neither part
// takes is rejected through the formatter ({:d} on a double).
#include "negative.hpp"
#include <complex>
#ifdef NEG_CHECK_FMT
#include <fmt/std.h>
#endif
int main() {
  NEG_EXPECT_REJECTED("{:d}", std::complex<double>(1, 2));
}
