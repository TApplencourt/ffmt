// Fixed-precision sweeps cover rounding ties as well as ordinary values.
// printf follows the active FP rounding direction while {fmt} rounds ties
// away from zero, so the specifiers path rejects these even where cases agree.
#ifndef TEST_INC
#define TEST_NAME hexfloat_sweep_rounding
#define TEST_INC "test_hexfloat_sweep_rounding.cpp"
#include "test_body.inc"
#else
#include "sweep_values.inc"
SWEEP_DOUBLES("{:.0a}");
SWEEP_DOUBLES("{:.5a}");
SWEEP_DOUBLES("{:#.3a}");
SWEEP_FLOATS("{:.2a}");
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef SWEEP_DOUBLES_EXP
#undef SWEEP_FIXED_FITS
#undef XORSHIFT
#endif
