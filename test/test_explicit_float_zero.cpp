#ifndef TEST_INC
#define TEST_NAME explicit_float_zero
#define TEST_INC "test_explicit_float_zero.cpp"
#include "test_body.inc"
#else

// Positive zero with explicit float type specifiers.
RUN(PRINT("{:g}\n", from_bits<double>(0x0000000000000000)));
RUN(PRINT("{:f}\n", from_bits<double>(0x0000000000000000)));
RUN(PRINT("{:e}\n", from_bits<double>(0x0000000000000000)));

#endif
