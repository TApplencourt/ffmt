// Width, fill, alignment, and zero padding apply to the whole complex value;
// precision and presentation types apply to both components.
#ifndef TEST_INC
#define TEST_NAME complex_layout
#define TEST_INC "test_complex_layout.cpp"
#include <complex>
#include <fmt/std.h>
#include "test_body.inc"
#else

RUN(PRINT("[{:8}]\n", std::complex<int>(1, 2)));
RUN(PRINT("[{:>8}]\n", std::complex<int>(1, 2)));
RUN(PRINT("[{:*^9}]\n", std::complex<int>(1, 2)));
RUN(PRINT("[{:08}]\n", std::complex<int>(1, 2)));
RUN(PRINT("[{:>20.2f}]\n", std::complex<double>(1, 2.2)));
RUN(PRINT("[{:<20.2f}]\n", std::complex<double>(1, -2.2)));
RUN(PRINT("[{:<{}.{}f}]\n", std::complex<double>(1, -2.2), 20, 2));
RUN(PRINT("[{:.{}f}]\n", std::complex<double>(1, 2.2), 3));
RUN(PRINT("[{:{}}]\n", std::complex<int>(1, 2), 8));
RUN(PRINT("[{1:{0}}]\n", 8, std::complex<int>(1, 2)));

#endif
