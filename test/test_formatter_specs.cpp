// A spec on an argument whose formatter takes one (parses_spec, as a parse()
// in {fmt}): its fill, align, width and '0' pad the whole output, and each
// placeholder of the formatter's string inherits the rest. Buffer path only (the specifiers path rejects a spec on
// such an argument: test/configs.json lists these cases under
// failed_to_compile there). std::complex is {fmt}'s own formatter of that
// kind; padded is one with layout only, as a string.
#ifndef TEST_INC
#define TEST_NAME formatter_specs
#define TEST_INC "test_formatter_specs.cpp"
#include <complex>
#include <string_view>
#include <fmt/std.h>
#include "capture.hpp"

namespace test_fmt {
struct padded { int x; int y; };
}
template <> struct fmt::formatter<test_fmt::padded> : fmt::formatter<std::string_view> {
  auto format(const test_fmt::padded &p, fmt::format_context &ctx) const {
    return fmt::formatter<std::string_view>::format(fmt::format("({}, {})", p.x, p.y), ctx);
  }
};
template <> struct ffmt::formatter<test_fmt::padded> {
  static constexpr bool parses_spec = true; // {fmt}'s takes a string's spec
  static constexpr auto format(test_fmt::padded p) {
    return formatted<"({}, {})", int, int>{{p.x, p.y}};
  }
};

#include "test_body.inc"
#else

// The spec applies to both parts.
RUN(PRINT("{:+}\n", std::complex<double>(1, -2.2)));
RUN(PRINT("{: }\n", std::complex<double>(1, 2.2)));
RUN(PRINT("{:.2f}\n", std::complex<double>(1, 2.2)));
RUN(PRINT("{:.2f}\n", std::complex<float>(1.25f, -2.5f)));
RUN(PRINT("{:.3e}\n", std::complex<double>(0.25, -0.5)));
RUN(PRINT("{:#.0f}\n", std::complex<double>(3, 2)));
RUN(PRINT("{:g}\n", std::complex<double>(0, -2.2)));
RUN(PRINT("{:G}\n", std::complex<double>(1, from_bits<double>(0x7ff0000000000000))));
RUN(PRINT("{:.{}f}\n", std::complex<double>(1, 2.2), 3));

// The layout pads the whole value.
RUN(PRINT("[{:12}]\n", std::complex<double>(1, 2)));
RUN(PRINT("[{:>12}]\n", std::complex<double>(1, 2)));
RUN(PRINT("[{:*^13}]\n", std::complex<double>(1, 2)));
RUN(PRINT("[{:012}]\n", std::complex<double>(1, 2)));
RUN(PRINT("[{:>20.2f}]\n", std::complex<double>(1, 2.2)));
RUN(PRINT("[{:<{}.{}f}]\n", std::complex<double>(1, -2.2), 20, 2));
RUN(PRINT("[{1:{0}}]\n", 12, std::complex<double>(1, 2)));
RUN(PRINT("[{:>8}] {:.1f}\n", std::complex<double>(0, 1), 2.25));
RUN(PRINT("[{:>12}]\n", test_fmt::padded{1, 2}));
RUN(PRINT("[{:*^12}]\n", test_fmt::padded{1, 2}));

#endif
