// std::complex without a spec where {fmt}'s output depends on the value: no
// real part ("2.2i"), " i" after inf and nan, shortest digits. The buffer
// path prints it; the specifiers path's one printf, "(%g%+gi)", does not
// ("(0+2.2i)", "(1+nani)", "(0.3+1i)"): test/configs.json lists these cases
// as failing there.
#ifndef TEST_INC
#define TEST_NAME complex_layouts
#define TEST_INC "test_complex_layouts.cpp"
#include <complex>
#include <fmt/std.h>
#include "test_body.inc"
#else

RUN(PRINT("{}\n", std::complex<double>(0, 2.2)));
RUN(PRINT("{}\n", std::complex<double>(0, -42)));
RUN(PRINT("{}\n", std::complex<double>(0, 0)));
RUN(PRINT("{}\n", std::complex<double>(-0.0, -0.0)));
RUN(PRINT("{}\n", std::complex<double>(0.1 + 0.2, 1)));
RUN(PRINT("{}\n", std::complex<double>(1, 1.0 / 3)));
RUN(PRINT("{}\n", std::complex<double>(1, from_bits<double>(0x7ff8000000000000))));
RUN(PRINT("{}\n", std::complex<double>(1, from_bits<double>(0xfff0000000000000))));
RUN(PRINT("{}\n", std::complex<double>(0, from_bits<double>(0x7ff0000000000000))));

#endif
