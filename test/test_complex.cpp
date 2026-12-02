// Integral values and explicit floating-point presentations work on both
// formatting paths. Default shortest floats and outer layout are separate.
#ifndef TEST_INC
#define TEST_NAME complex
#define TEST_INC "test_complex.cpp"
#include <complex>
#include <fmt/std.h>
#include "test_body.inc"
#else

RUN(PRINT("{}\n", std::complex<int>(1, 2)));
RUN(PRINT("{}\n", std::complex<int>(-2, -3)));
RUN(PRINT("{}\n", std::complex<int>(0, 0)));
RUN(PRINT("{}\n", std::complex<int>(0, -42)));
RUN(PRINT("{0} {0}\n", std::complex<int>(4, 5)));
RUN(PRINT("{1} {0}\n", std::complex<int>(1, 2), std::complex<int>(3, 4)));
RUN(PRINT("{}\n", std::complex<int32_t>(std::numeric_limits<int32_t>::min(), 7)));
RUN(PRINT("{}\n", std::complex<int64_t>(9, std::numeric_limits<int64_t>::min())));
RUN(PRINT("{:#x}\n", std::complex<unsigned>(15, 10)));
RUN(PRINT("{:c}\n", std::complex<int>(65, 66)));

RUN(PRINT("{:g}\n", std::complex<double>(1, 2.2)));
RUN(PRINT("{:g}\n", std::complex<double>(0, -2.2)));
RUN(PRINT("{:+g}\n", std::complex<double>(1, -2.2)));
RUN(PRINT("{: g}\n", std::complex<double>(1, 2.2)));
RUN(PRINT("{:.2f}\n", std::complex<double>(1, 2.2)));
RUN(PRINT("{:.3e}\n", std::complex<double>(0.25, -0.5)));
RUN(PRINT("{:#.0f}\n", std::complex<double>(3, 2)));
RUN(PRINT("{:.2f}\n", std::complex<float>(1.25f, -2.5f)));
RUN(PRINT("{:+g}\n", std::complex<double>(0, 2.2)));
RUN(PRINT("{:g}\n", std::complex<double>(-0.0, 1)));
RUN(PRINT("{:g}\n", std::complex<double>(0, -0.0)));
RUN(PRINT("{:g}\n", std::complex<double>(1, from_bits<double>(0x7ff8000000000000))));
RUN(PRINT("{:g}\n", std::complex<double>(1, from_bits<double>(0xfff0000000000000))));
RUN(PRINT("{:g}\n", std::complex<double>(0, from_bits<double>(0x7ff8000000000000))));
RUN(PRINT("{:G}\n", std::complex<double>(1, from_bits<double>(0x7ff0000000000000))));
RUN(PRINT("{:g}\n", std::complex<double>(from_bits<double>(0x7ff8000000000000), 2)));

#endif
