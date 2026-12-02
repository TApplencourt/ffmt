// Component precision is floating-point only, including through complex<T>.
#include "negative.hpp"
#include <complex>
#ifdef NEG_CHECK_FMT
#include <fmt/std.h>
#endif
int main() {
  NEG_EXPECT_REJECTED("{:.2}", std::complex<int>(1, 2));
}
