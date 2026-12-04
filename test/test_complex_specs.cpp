// A spec on std::complex, as {fmt}'s <fmt/std.h>: all but its layout
// applies to each part, and the layout (fill, align, width, '0') pads the
// whole value. Buffer path only: the specifiers path rejects a spec on
// std::complex (test/configs.json lists these cases under
// failed_to_compile there).
#ifndef TEST_INC
#define TEST_NAME complex_specs
#define TEST_INC "test_complex_specs.cpp"
#include <complex>
#include <fmt/std.h>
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
RUN(PRINT("{: }\n", std::complex<double>(0, 2.2)));
RUN(PRINT("{:+}\n", std::complex<double>(-0.0, 2)));

#endif
