// No type and no precision ({}): {fmt}'s shortest round-trip form, its
// Dragonbox paths and its fixed/scientific boundary.
#ifndef TEST_INC
#define TEST_NAME float_default
#define TEST_INC "test_float_default.cpp"
#include "test_body.inc"
#else

// Default format for zero (exercises dragonbox format_shortest zero path)
RUN(PRINT("{}\n", from_bits<double>(0x0000000000000000)));
RUN(PRINT("{}\n", from_bits<double>(0x8000000000000000)));
RUN(PRINT("{}\n", from_bits<float>(0x00000000)));
RUN(PRINT("{}\n", from_bits<float>(0x80000000)));

// Default format for small values (format_shortest leading zeros path)
RUN(PRINT("{}\n", 0.001));
RUN(PRINT("{}\n", 0.001f));

// Dragonbox paths that round numbers don't hit. These default `{}`
// outputs use the shortest round-trip representation, which {fmt} matches.
//   - round-up fallback in shorter_interval_case<double> (large powers of 2)
//   - small_divisor path → check_divisibility_and_divide_by_pow10
//   - remove_trailing_zeros(uint64_t&): its loop (1234567.89); short
//     decimals (1.234, 7.89, like 3.14) only take its hand-off to uint32_t
RUN(PRINT("{}\n", 1.2676506002282294e+30));  // 2^100 (shorter_interval round-up)
RUN(PRINT("{}\n", 7.888609052210118e-31));   // 2^-100 (shorter_interval round-up)
RUN(PRINT("{}\n", 0.30000000000000004));     // small_divisor, full precision
RUN(PRINT("{}\n", 1234567.89));              // remove_trailing_zeros(uint64_t&) loop
RUN(PRINT("{}\n", 1.234));                   // hand-off to uint32_t, like 3.14
RUN(PRINT("{}\n", 7.89));                    // hand-off to uint32_t, like 3.14

// Dragonbox small_divisor coverage in dragonbox::to_decimal<double>. Of its
// three ways into small_divisor (right-endpoint tie, r == 0; r > deltai;
// parity check, r == deltai), only r > deltai is reached here, and no case
// reaches compute_mul_parity.
RUN(PRINT("{}\n", 9007199254740994.0));      // 2^53 + 2, exact (r > deltai)
RUN(PRINT("{}\n", 1.4012984643248171e-44));  // no small_divisor
RUN(PRINT("{}\n", 0.2));                     // no small_divisor
RUN(PRINT("{}\n", 9.999999999999998));       // r > deltai branch
RUN(PRINT("{}\n", 4.9406564584124654e-324)); // smallest subnormal double
RUN(PRINT("{}\n", 2.2250738585072009e-308)); // largest subnormal double

// Float-precision dragonbox (to_decimal<float>): 2^24 + 2 and the subnormal
// reach small_divisor (r > deltai); no case reaches compute_mul_parity.
RUN(PRINT("{}\n", 0.2f));
RUN(PRINT("{}\n", 16777218.0f));             // 2^24 + 2 — fixed/sci boundary
RUN(PRINT("{}\n", 1.4013e-45f));             // float denorm range

// Fixed/scientific boundary of the shortest form. {fmt} prints fixed while
// the decimal exponent is in [-4, 16) for a double; std::format instead
// picks the shorter form (1e+06). Both ffmt paths follow {fmt}.
RUN(PRINT("{}\n", 1000000.0));         // exp=6, sig=1 → fixed (std::format: 1e+06)
RUN(PRINT("{}\n", 100000.0));          // exp=5, sig=1 → fixed (std::format: 1e+05)
RUN(PRINT("{}\n", 10000.0));           // exp=4, sig=1 → fixed
RUN(PRINT("{}\n", 1234567890.0));      // exp=9, sig=10 → fixed
RUN(PRINT("{}\n", 1234567890123456.0));// exp=15, sig=16 → fixed
RUN(PRINT("{}\n", 1.0e15));            // exp=15, sig=1 → fixed (std::format: 1e+15)
RUN(PRINT("{}\n", 0.0001));            // exp=-4, sig=1 → fixed (std::format: 1e-04)

// A float with no type and no precision gets {fmt}'s shortest form on both
// paths. No type with a precision remains general (`g`) formatting.
RUN(PRINT("{}\n", 1152921504606846976.0));
RUN(PRINT("{}\n", 123456789012345678.0));
RUN(PRINT("{}\n", 9.223372036854775807e18));
RUN(PRINT("{}\n", 4.722366482869645e21));
RUN(PRINT("{}\n", -1074311135232.0f));
RUN(PRINT("{}\n", 1234567.0));
RUN(PRINT("{}\n", 1e16));
RUN(PRINT("{}\n", 12345678.0f));
RUN(PRINT("[{:12}]\n", 3.14159265));
RUN(PRINT("[{:<12}]\n", 0.1));
RUN(PRINT("[{:+}]\n", 1e100));
RUN(PRINT("[{:012}]\n", -2.5e-7));
RUN(PRINT("[{:10}]\n", 0.1f));
RUN(PRINT("[{:#}]\n", 1.0));
RUN(PRINT("[{:#}]\n", 1e20));
RUN(PRINT("[{:#}]\n", 0.5));
RUN(PRINT("[{:>12}]\n", from_bits<double>(0x8000000000000000)));
RUN(PRINT("[{:<+10}]\n", 1.5e-300));
RUN(PRINT("[{:#}]\n", 1e-7f));
RUN(PRINT("[{:012}]\n", from_bits<double>(0x7ff0000000000000)));
RUN(PRINT("[{:.3}]\n", 3.14159265));                    // no type + precision = g

// ── Floats ────────────────────────────────────────────────────────────────────
RUN(PRINT("{}\n", 1.0e10f));
RUN(PRINT("{}\n", 1.0e-10f));
RUN(PRINT("{}\n", 1.0e100));
RUN(PRINT("{}\n", 1.0e-100));
// Float extremes — default format
RUN(PRINT("{}\n", std::numeric_limits<float>::max()));
RUN(PRINT("{}\n", -std::numeric_limits<float>::max()));
RUN(PRINT("{}\n", std::numeric_limits<float>::min()));
RUN(PRINT("{}\n", std::numeric_limits<float>::denorm_min()));
RUN(PRINT("{}\n", std::numeric_limits<double>::max()));
RUN(PRINT("{}\n", std::numeric_limits<double>::min()));

// r = 0 is a no-op, not a shift by the width of the integer (latent UBSan).
RUN(PRINT("{}\n", ffmt::detail::dragonbox::rotr(opaque(0x12345678u), opaque(0u))));

// Dragonbox tie branches omitted by the earlier coverage cases.
RUN(PRINT("{}\n", 0x1p-25)); // shorter_interval_tie: round to even
RUN(PRINT("{}\n", from_bits<double>(0x43578479000a8c8d))); // right-endpoint tie

#endif
