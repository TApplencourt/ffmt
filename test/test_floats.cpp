#ifndef TEST_INC
#define TEST_NAME floats
#define TEST_INC "test_floats.cpp"
#include "test_body.inc"
#else

// Floats — default format ({}) for float and double
RUN(PRINT("{}\n", 3.14f));
RUN(PRINT("{}\n", 0.1f));
RUN(PRINT("{}\n", 1.0f));
RUN(PRINT("{}\n", -2.5f));
RUN(PRINT("{}\n", 3.14));
RUN(PRINT("{}\n", 0.1));
RUN(PRINT("{}\n", 1.0));
RUN(PRINT("{}\n", -2.5));

// Floats — explicit specs
RUN(PRINT("{:g}\n", 3.14));
RUN(PRINT("{:g}\n", 2.718281828459045));
RUN(PRINT("{:g}\n", -0.001));
RUN(PRINT("{:g}\n", 1.0e+300));

// Float type specifiers
RUN(PRINT("{:f}\n", 3.14159));
RUN(PRINT("{:e}\n", 3.14159));
RUN(PRINT("{:E}\n", 3.14159));
RUN(PRINT("{:g}\n", 3.14159));
RUN(PRINT("{:G}\n", 3.14159));

// Precision
RUN(PRINT("{:.2f}\n", 3.14159265));
RUN(PRINT("{:.10f}\n", 3.14159265));
RUN(PRINT("{:.0f}\n", 3.14159265));
RUN(PRINT("{:.3e}\n", 0.000123456));

// Float specials (inf, nan, -0)
RUN(PRINT("{:g}\n", from_bits<double>(0x7ff0000000000000)));
RUN(PRINT("{:g}\n", from_bits<double>(0xfff0000000000000)));
RUN(PRINT("{:f}\n", from_bits<double>(0x7ff0000000000000)));
RUN(PRINT("{:e}\n", from_bits<double>(0x7ff0000000000000)));
RUN(PRINT("{:+f}\n", 3.14));

// {:F} — uppercase INF/NAN
RUN(PRINT("{:F}\n", 7.14));
RUN(PRINT("{:F}\n", from_bits<double>(0x7ff0000000000000)));
RUN(PRINT("{:F}\n", from_bits<double>(0xfff0000000000000)));

// {:#} — alternate form on floats
RUN(PRINT("{:#g}\n", 1.0));
RUN(PRINT("{:#g}\n", 100.0));
RUN(PRINT("{:#.0f}\n", 3.0));
RUN(PRINT("{:#e}\n", 1.0));

// Precision on g
RUN(PRINT("{:.1g}\n", 3.14159));
RUN(PRINT("{:.2g}\n", 3.14159));
RUN(PRINT("{:.4g}\n", 3.14159));
RUN(PRINT("{:.1g}\n", 0.00123));
RUN(PRINT("{:.6g}\n", 1234567.0));

// Alt form forces decimal point with precision 0
RUN(PRINT("{:#.0f}\n", 100.0));
RUN(PRINT("{:#.0f}\n", from_bits<double>(0x0000000000000000)));
RUN(PRINT("{:#.0e}\n", 1.0));

// Float edge values
RUN(PRINT("{:e}\n", 1.7976931348623157e+308));
RUN(PRINT("{:g}\n", 1.7976931348623157e+308));

// Float with explicit spec on float (not double)
RUN(PRINT("{:f}\n", 3.14f));
RUN(PRINT("{:e}\n", 3.14f));
RUN(PRINT("{:g}\n", 3.14f));
RUN(PRINT("{:.2f}\n", 3.14f));
RUN(PRINT("{:+.4e}\n", 0.001f));
RUN(PRINT("{:012.3f}\n", 42.0f));

// Float extremes with explicit specs (float 32-bit)
RUN(PRINT("{:g}\n", std::numeric_limits<float>::max()));
RUN(PRINT("{:e}\n", std::numeric_limits<float>::max()));
RUN(PRINT("{:g}\n", -std::numeric_limits<float>::max()));
RUN(PRINT("{:g}\n", std::numeric_limits<float>::min()));   // smallest normal
RUN(PRINT("{:e}\n", std::numeric_limits<float>::min()));
RUN(PRINT("{:g}\n", std::numeric_limits<float>::denorm_min()));

// NaN (quiet), built from bits (from_bits, capture.hpp).
RUN(PRINT("{:f}\n", from_bits<float>(0x7fc00000)));
RUN(PRINT("{:g}\n", from_bits<float>(0x7fc00000)));
RUN(PRINT("{:F}\n", from_bits<float>(0x7fc00000)));
RUN(PRINT("{:f}\n", from_bits<double>(0x7ff8000000000000)));

// Negative inf (float), built from bits.
RUN(PRINT("{:f}\n", from_bits<float>(0xff800000)));
RUN(PRINT("{:g}\n", from_bits<float>(0xff800000)));
RUN(PRINT("{:F}\n", from_bits<float>(0xff800000)));

// Default format for float/double specials (covers ACPP dragonbox inf/nan path),
// built from bits.
RUN(PRINT("{}\n", from_bits<double>(0x7ff0000000000000)));
RUN(PRINT("{}\n", from_bits<double>(0xfff0000000000000)));
RUN(PRINT("{}\n", from_bits<double>(0x7ff8000000000000)));
RUN(PRINT("{}\n", from_bits<float>(0x7f800000)));
RUN(PRINT("{}\n", from_bits<float>(0xff800000)));
RUN(PRINT("{}\n", from_bits<float>(0x7fc00000)));

// {:g} with precision that triggers prec=1 fallback
RUN(PRINT("{:.0g}\n", 3.14));
RUN(PRINT("{:.0g}\n", 0.5));

// More float values with explicit spec (exercises format_float paths)
RUN(PRINT("{:g}\n", 1.0e-7));
RUN(PRINT("{:g}\n", 9.99e+4));

// ── Float formatting fixes ────────────────────────────────────────────────────
// The NaN and inf cases below are built from bits.
// '+' on NaN. Buffer path only: on the specifiers path the sign of a NaN is
// up to the printf implementation (glibc: "+nan", macOS libc: "nan").
RUN(PRINT("[{:+}]\n", from_bits<float>(0x7fc00000)));
// '0' is ignored for inf/nan.
RUN(PRINT("[{:010}]\n", from_bits<double>(0x7ff0000000000000)));
RUN(PRINT("[{:010f}]\n", from_bits<double>(0xfff0000000000000)));
RUN(PRINT("[{:010e}]\n", from_bits<double>(0x7ff8000000000000)));
// The same argument with and without a spec, and default floats beside
// spec'd ones (the buffer path picks its walker per print).
RUN(PRINT("{0} {0:.3f}\n", 3.14159));
RUN(PRINT("{} {:.2f} {}\n", 1.5, 2.25, from_bits<double>(0x8000000000000000)));

#endif
