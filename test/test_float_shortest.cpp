#ifndef TEST_INC
#define TEST_NAME float_shortest
#define TEST_INC "test_float_shortest.cpp"
#include "test_body.inc"
#else

// No type and no precision: shortest round-trip digits and {fmt}'s notation
// boundaries, checked on both formatting paths against the pinned {fmt}.
RUN(PRINT("{}\n", 0.00001));
RUN(PRINT("{}\n", 1.4012984643248171e-45f));

// Layout is part of the same atomic specifier-path printf call as notation
// and precision selection; no character staging or auxiliary printf is used.
RUN(PRINT("[{:+}]\n", 1e15));
RUN(PRINT("[{: }]\n", 1e16));
RUN(PRINT("[{:+024}]\n", 0.30000000000000004));
RUN(PRINT("[{:<24}]\n", 1.2676506002282294e30));
RUN(PRINT("[{:>24}]\n", 1e-4));
RUN(PRINT("[{:#}]\n", 1000000.0));
RUN(PRINT("[{:#}]\n", 1e16));
RUN(PRINT("prefix [{:+24}] suffix\n", 0.30000000000000004));
RUN(PRINT("prefix [{:+24}] [{:<12}] suffix\n", 1e16, 1000000.0f));
RUN(PRINT("[{:012}]\n", -2.5e-7f));

// 17 digits at X = 16: {fmt} is scientific where %.17g stays fixed.
RUN(PRINT("{} {}\n", 12345678901234568.0, -1.2345678901234567e16));
// Subnormal doubles with up to 15 digits print as mantissa, then exponent:
// the width goes on the mantissa, except with '<'.
RUN(PRINT("[{:>26}] [{:<26}] [{:+026}]\n", 4.9406564584124654e-324, 1e-310, -2.5e-320));

// Powers of two with 16 digits, scientific: %.16g picks the 16-digit decimal
// nearest x, below x and outside its interval (2^-24 gave ...062): the split
// prints D exactly. 2- and 3-digit exponents, a 15th digit 0 (2^-44).
RUN(PRINT("{} {}\n", 0x1p-24, -0x1p-1017));
RUN(PRINT("{} {}\n", 0x1p-44, 0x1p89));
// A width: one format per exponent length; under '<' (and {:#}), one per sign.
RUN(PRINT("[{:>24}] [{:+026}]\n", 0x1p-24, -0x1p-1017));
RUN(PRINT("[{:#}] [{:#26}]\n", -0x1p-44, 0x1p-1017));
RUN(PRINT("[{:<26}] [{:<+26}]\n", -0x1p-24, 0x1p-1017));
RUN(PRINT("[{:< 26}] [{:<#24}]\n", 0x1p89, 0x1p-24));
// {:#} of a float: printf gets D', as for {} (2^-96 gave ...774).
RUN(PRINT("{:#} {:#}\n", 0x1p-96f, -0x1p87f));
// Every power of two, double and float.
RUN(for (uint64_t e = 1; e < 2047; e++) PRINTLN("{}", __builtin_bit_cast(double, e << 52)));
RUN(for (uint64_t e = 1; e < 2047; e++)
      PRINTLN("[{:<+26}]", __builtin_bit_cast(double, e << 52 | 1ULL << 63)));
RUN(for (uint32_t e = 1; e < 255; e++) PRINTLN("{:#}", __builtin_bit_cast(float, e << 23)));

#endif
