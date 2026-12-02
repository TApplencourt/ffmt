// Default floating-point formatting uses shortest round-trip components.
// The specifiers path rejects it to avoid thousands of compile-time printf
// variants per value; keep it separate from the supported explicit formats.
#ifndef TEST_INC
#define TEST_NAME complex_default
#define TEST_INC "test_complex_default.cpp"
#include <complex>
#include <fmt/std.h>
#include "test_body.inc"
#else

RUN(PRINT("{}\n", std::complex<double>(1, 2.2)));
RUN(PRINT("{}\n", std::complex<double>(0, -2.2)));
RUN(PRINT("{}\n", std::complex<float>(1.25f, -2.5f)));
RUN(PRINT("{:+}\n", std::complex<double>(1, -2.2)));
RUN(PRINT("{: }\n", std::complex<double>(1, 2.2)));
RUN(PRINT("{}\n", std::complex<double>(-0.0, -0.0)));
RUN(PRINT("{}\n", std::complex<double>(1, from_bits<double>(0x7ff8000000000000))));
RUN(PRINT("{}\n", std::complex<double>(0, from_bits<double>(0xfff0000000000000))));

#endif
