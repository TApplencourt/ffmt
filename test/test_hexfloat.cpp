// Default-precision float hexadecimal output. Exact promotion to double makes
// every finite float a normal double, avoiding libc's subnormal-double divide.
#ifndef TEST_INC
#define TEST_NAME hexfloat
#define TEST_INC "test_hexfloat.cpp"
#include "test_body.inc"
#else
RUN(PRINT("{:a}\n", 3.14f));
RUN(PRINT("{:A}\n", 3.14f));
RUN(PRINT("{:a}\n", from_bits<float>(0x00000000)));
RUN(PRINT("{:a}\n", from_bits<float>(0x80000000)));
RUN(PRINT("{:a}\n", from_bits<float>(0x7f800000)));
RUN(PRINT("{:#a}\n", 1.5f));
RUN(PRINT("{:a}\n", 1e-45f));                           // FLT_TRUE_MIN
RUN(PRINT("{:a}\n", 1.1754942e-38f));                   // largest float subnormal

#ifdef FFMT_STD_PATH
#define EXPECT(want, fmt_str, v) printf("%s\n", want)
#else
#define EXPECT(want, fmt_str, v) PRINT(fmt_str "\n", v)
#endif

RUN(EXPECT("0x1p-149", "{:a}", 1e-45f));
#undef EXPECT
#endif
