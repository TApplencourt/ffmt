#ifndef TEST_INC
#define TEST_NAME fast_math
#define TEST_INC "test_fast_math.cpp"
#include "test_body.inc"
#else

// Meaningful on the fast-math ids (-ffast-math). On x86 that enables DAZ
// (denormals-are-zero), and icpx does so by default: a subnormal then
// compares equal to 0.0, so value tests such as `val == 0.0` would print
// 5e-324 as "0"; ffmt tests the bits. The values reach the device at run time
// (test_arg, capture.hpp), where DAZ applies. The reference stays exact:
// {fmt} is built without fast-math (Makefile.id) and runs with IEEE
// subnormals (ieee_subnormals, test_body.inc).
RUN(PRINT("{:.3e}\n", 4.9406564584124654e-324));
RUN(PRINT("{:g}\n", 4.9406564584124654e-324));
RUN(PRINT("{:e}\n", 2.2250738585072009e-308));
RUN(PRINT("{:e}\n", 1e-45f));
RUN(PRINT("{:.20g}\n", 1e-310));
RUN(PRINT("{}\n", -4.9406564584124654e-324));
RUN(PRINT("{}\n", 1e-45f));

// NaN and infinity that appear at run time. -ffinite-math-only (part of
// -ffast-math) lets the compiler assume there are none, so they are built
// from their bits (from_bits, capture.hpp), and ffmt tests the bits, not
// x != x.
RUN(PRINT("{}\n", from_bits<float>(0xffc00000))); // negative quiet NaN
RUN(PRINT("{}\n", from_bits<float>(0x7f800001))); // signaling NaN
RUN(PRINT("{}\n", from_bits<float>(0x7fc12345))); // NaN with a payload
RUN(PRINT("{:e}\n", from_bits<float>(0x7fc00000)));
RUN(PRINT("{:g}\n", from_bits<float>(0x7f800000)));
RUN(PRINT("{:>6}\n", from_bits<float>(0x7f800000)));
RUN(PRINT("{:010}\n", from_bits<float>(0xff800000))); // '0' is ignored for inf/nan
RUN(PRINT("{}\n", from_bits<double>(0xfff8000000000000))); // negative quiet NaN
RUN(PRINT("{:e}\n", from_bits<double>(0x7ff8000000000000)));
RUN(PRINT("{:.3f}\n", from_bits<double>(0xfff0000000000000)));

#endif
