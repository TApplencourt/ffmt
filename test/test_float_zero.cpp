#ifndef TEST_INC
#define TEST_NAME float_zero
#define TEST_INC "test_float_zero.cpp"
#include "test_body.inc"
#else

// Positive and negative zero through the explicit-type formatting paths.
RUN(PRINT("{:f}\n", from_bits<double>(0x8000000000000000)));
RUN(PRINT("{:f}\n", from_bits<float>(0x80000000)));
RUN(PRINT("{:e}\n", from_bits<float>(0x80000000)));
RUN(PRINT("{:g}\n", from_bits<float>(0x80000000)));
RUN(PRINT("{:g}\n", from_bits<double>(0x8000000000000000)));
RUN(PRINT("{:e}\n", from_bits<double>(0x8000000000000000)));
RUN(PRINT("{:e}\n", from_bits<float>(0x00000000)));
RUN(PRINT("{:f}\n", from_bits<float>(0x00000000)));
RUN(PRINT("{:g}\n", from_bits<float>(0x00000000)));

#endif
