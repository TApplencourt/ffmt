// Fixed hexadecimal precision shorter than the significand. printf and {fmt}
// can choose different values on an exact rounding tie, so these stay rejected
// on the specifiers path instead of enabling them for non-tie examples only.
#ifndef TEST_INC
#define TEST_NAME hexfloat_rounding
#define TEST_INC "test_hexfloat_rounding.cpp"
#include "test_body.inc"
#else
RUN(PRINT("{:.0a}\n", 1.5));
RUN(PRINT("{:.0a}\n", 1.96875));
RUN(PRINT("{:.1a}\n", 1.03125));
RUN(PRINT("{:.1a}\n", 1.09375));
RUN(PRINT("{:.3a}\n", 1.0 / 3.0));
RUN(PRINT("{:.2a}\n", from_bits<double>(0x0000000000000000)));
RUN(PRINT("{:#.0a}\n", 1.0));
RUN(PRINT("{:.3A}\n", -0.1f));
RUN(PRINT("{:.3a}\n", 4.9406564584124654e-324));
RUN(PRINT("{:.1a}\n", 1.3e-44f));
#endif
