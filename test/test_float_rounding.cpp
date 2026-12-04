// Rounding: {:g}'s fixed/scientific boundary, midpoint ties, and exact
// digits where val·10^prec passes 2^53.
#ifndef TEST_INC
#define TEST_NAME float_rounding
#define TEST_INC "test_float_rounding.cpp"
#include "test_body.inc"
#else

// {:g} rounding at fixed/scientific boundary
RUN(PRINT("{:g}\n", 9.999995e+5));
RUN(PRINT("{:g}\n", 9.9999950000001e+5));
RUN(PRINT("{:g}\n", 9.9e+5));

// fmt_fixed rounding: midpoint ties with IEEE double-rounding
RUN(PRINT("{:.2g}\n", 9.95));
RUN(PRINT("{:.1g}\n", 0.95));
RUN(PRINT("{:.4g}\n", 9999.5));
RUN(PRINT("{:.0f}\n", 0.5));
RUN(PRINT("{:.0f}\n", 1.5));
RUN(PRINT("{:.0f}\n", 2.5));
RUN(PRINT("{:.1f}\n", 9.95));

// ── Exact digits beyond 2^53 ────────────────────────────────────────────────
// The buffer path used to compute round(val·10^prec) in a double/uint64,
// which is exact only while that product stays below 2^53: {:f} of 1e15
// printed "0.000000" and {:.20f} of 0.1 lost its trailing "555". Every case
// here has val·10^prec >= 2^53 (or a hard rounding tie) and compares against
// {fmt}'s exact digits.
RUN(PRINT("{:f}\n", 1e15));
RUN(PRINT("{:f}\n", 123456789012345678.0));
RUN(PRINT("{:.3f}\n", 9007199254740993.0));             // 2^53 + 1 → rounds to even
RUN(PRINT("{:.20f}\n", 0.1));
RUN(PRINT("{:.17f}\n", 0.30000000000000004));
RUN(PRINT("{:.10f}\n", 1e-5));
RUN(PRINT("{:.60f}\n", 5e-60));
RUN(PRINT("{:.17e}\n", 0.1));
RUN(PRINT("{:.17g}\n", 0.1));
RUN(PRINT("{:g}\n", 1.7976931348623157e308));
// Round half to even on exact binary ties, and carries that change the
// exponent or add an integer digit.
RUN(PRINT("{:.1f}\n", 0.25));
RUN(PRINT("{:.1f}\n", 0.35));                           // 0.35 is just below the tie
RUN(PRINT("{:.2f}\n", 1.125));
RUN(PRINT("{:.0f}\n", 3.5));
RUN(PRINT("{:.0f}\n", 1e16 + 2));
RUN(PRINT("{:.2f}\n", 999.996));
RUN(PRINT("{:.0e}\n", 9.5));
RUN(PRINT("{:.3e}\n", 9.9995));
RUN(PRINT("{:.2e}\n", 1.125e10));
RUN(PRINT("{:g}\n", 9.9999995));
RUN(PRINT("{:g}\n", 999999.5));
RUN(PRINT("{:g}\n", 0.000099999995));
RUN(PRINT("{:.3g}\n", 0.00009995));
// Precision on float args: digits come from the float's exact value.
RUN(PRINT("{:.10f}\n", 0.1f));
RUN(PRINT("{:.12e}\n", 3.14159f));

#endif
