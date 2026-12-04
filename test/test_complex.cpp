// std::complex where both paths print {fmt}'s output: a non-zero real part,
// a finite imaginary part, at most 6 significant digits (the specifiers
// path's "(%g%+gi)"). What only the buffer path prints like {fmt} is in
// test_complex_layouts.cpp; specs, in test_formatter_specs.cpp.
#ifndef TEST_INC
#define TEST_NAME complex
#define TEST_INC "test_complex.cpp"
#include <complex>
#include <fmt/std.h>
#include "test_body.inc"
#else

RUN(PRINT("{}\n", std::complex<double>(1, 2.5)));
RUN(PRINT("{}\n", std::complex<double>(-1.5, -2)));
RUN(PRINT("{}\n", std::complex<double>(1, -0.0)));
RUN(PRINT("{}\n", std::complex<double>(1e-05, 3e+20)));
RUN(PRINT("{}\n", std::complex<float>(1.25f, -2.5f)));
RUN(PRINT("{}\n", std::complex<double>(from_bits<double>(0x7ff8000000000000), 2)));
RUN(PRINT("{0} {0}\n", std::complex<double>(4, 5)));
RUN(PRINT("{1} {0}\n", std::complex<double>(1, 2), std::complex<float>(3, -4)));
RUN(PRINT("{} and {}\n", 7, std::complex<double>(1, 2)));

#endif
