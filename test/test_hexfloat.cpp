// Hexadecimal floating point that printf represents exactly: default precision
// for float/double, or at least 13 fractional hex digits for double. Shorter
// fixed precision and unsupported layout stay in their own translation units.
#ifndef TEST_INC
#define TEST_NAME hexfloat
#define TEST_INC "test_hexfloat.cpp"
#include "test_body.inc"
#else
// ── Floats ────────────────────────────────────────────────────────────────────
RUN(PRINT("{:a}\n", 3.14159));
RUN(PRINT("{:A}\n", 3.14159));
RUN(PRINT("{:a}\n", 0.0));
RUN(PRINT("{:a}\n", -0.0));
RUN(PRINT("{:a}\n", 1.0));
RUN(PRINT("{:#a}\n", 3.14159));

// ── Misc ──────────────────────────────────────────────────────────────────────
RUN(PRINT("{:a}\n", 1.0 / 0.0));
RUN(PRINT("{:A}\n", 0.0 / 0.0));
RUN(PRINT("{:a}\n", 0.125));
RUN(PRINT("{:+a}\n", 3.14));
RUN(PRINT("{:+a}\n", -3.14));
RUN(PRINT("{: a}\n", 3.14));
RUN(PRINT("{: a}\n", -3.14));
RUN(PRINT("{:+A}\n", 1.0));
RUN(PRINT("{:a}\n", 0.0));
RUN(PRINT("{:<20a}\n", 3.14));
RUN(PRINT("{:>20a}\n", 3.14));
// ── Type-instantiation coverage ───────────────────────────────────────────────
// {:a} on float (tests above only use double). The specifiers path promotes
// float exactly to double for printf's default hexadecimal conversion.
RUN(PRINT("{:a}\n", 3.14f));
RUN(PRINT("{:A}\n", 3.14f));
RUN(PRINT("{:a}\n", 0.0f));
RUN(PRINT("{:a}\n", -0.0f));
RUN(PRINT("{:a}\n", std::numeric_limits<float>::infinity())); // UB under fast-math
RUN(PRINT("{:#a}\n", 1.5f));

// ── Writes near the buffer cap ────────────────────────────────────────────────
#define FILL120 "........................................................................................................................"
RUN(PRINT("{}{:a}\n", FILL120, 1e300));                       // hex-float exponent digits
#undef FILL120

// ── Float formatting fixes ────────────────────────────────────────────────────
// Thirteen fractional hex digits are exact for a double significand.
RUN(PRINT("{:.20a}\n", 1.0 / 3.0));
// Default precision covers subnormals without rounding.
RUN(PRINT("{:a}\n", 1e-45f));                           // FLT_TRUE_MIN
RUN(PRINT("{:a}\n", 4.9406564584124654e-324));         // DBL_TRUE_MIN
RUN(PRINT("{:a}\n", 1.1754942e-38f));                   // largest float subnormal
RUN(PRINT("{:a}\n", -2.2250738585072009e-308));        // largest double subnormal
RUN(PRINT("[{:012a}]\n", -1.0));
RUN(PRINT("[{:+012a}]\n", 1.0));

#ifdef FFMT_STD_PATH
#define EXPECT(want, fmt_str, v) printf("%s\n", want)
#else
#define EXPECT(want, fmt_str, v) PRINT(fmt_str "\n", opaque(v))
#endif

RUN(EXPECT("0x0.0000000000001p-1022", "{:a}", 4.9406564584124654e-324));
RUN(EXPECT("0x0.fffffffffffffp-1022", "{:a}", 2.2250738585072009e-308));
RUN(EXPECT("0x1p-149", "{:a}", 1e-45f));
#undef EXPECT

#endif
