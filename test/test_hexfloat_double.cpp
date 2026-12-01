// Double hexadecimal output stays on the buffer path: libc implementations
// disagree on subnormal formatting, so normal-value matches are not enough.
#ifndef TEST_INC
#define TEST_NAME hexfloat_double
#define TEST_INC "test_hexfloat_double.cpp"
#include "test_body.inc"
#else
// ── Floats ────────────────────────────────────────────────────────────────────
RUN(PRINT("{:a}\n", 3.14159));
RUN(PRINT("{:A}\n", 3.14159));
RUN(PRINT("{:a}\n", from_bits<double>(0x0000000000000000)));
RUN(PRINT("{:a}\n", from_bits<double>(0x8000000000000000)));
RUN(PRINT("{:a}\n", 1.0));
RUN(PRINT("{:#a}\n", 3.14159));

// ── Misc ──────────────────────────────────────────────────────────────────────
RUN(PRINT("{:a}\n", from_bits<double>(0x7ff0000000000000)));
RUN(PRINT("{:A}\n", from_bits<double>(0x7ff8000000000000)));
RUN(PRINT("{:a}\n", 0.125));
RUN(PRINT("{:+a}\n", 3.14));
RUN(PRINT("{:+a}\n", -3.14));
RUN(PRINT("{: a}\n", 3.14));
RUN(PRINT("{: a}\n", -3.14));
RUN(PRINT("{:+A}\n", 1.0));
RUN(PRINT("{:<20a}\n", 3.14));
RUN(PRINT("{:>20a}\n", 3.14));

// ── Writes near the buffer cap ────────────────────────────────────────────────
#define FILL120 "........................................................................................................................"
RUN(PRINT("{}{:a}\n", FILL120, 1e300));                       // hex-float exponent digits
#undef FILL120

// ── Float formatting fixes ────────────────────────────────────────────────────
RUN(PRINT("{:.20a}\n", 1.0 / 3.0));
RUN(PRINT("{:a}\n", 4.9406564584124654e-324));         // DBL_TRUE_MIN
RUN(PRINT("{:a}\n", -2.2250738585072009e-308));        // largest double subnormal
RUN(PRINT("[{:012a}]\n", -1.0));
RUN(PRINT("[{:+012a}]\n", 1.0));

#ifdef FFMT_STD_PATH
#define EXPECT(want, fmt_str, v) printf("%s\n", want)
#else
#define EXPECT(want, fmt_str, v) PRINT(fmt_str "\n", v)
#endif

RUN(EXPECT("0x0.0000000000001p-1022", "{:a}", 4.9406564584124654e-324));
RUN(EXPECT("0x0.fffffffffffffp-1022", "{:a}", 2.2250738585072009e-308));
#undef EXPECT
#endif
