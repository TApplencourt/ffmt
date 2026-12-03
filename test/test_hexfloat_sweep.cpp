// Arbitrary double values include subnormals, whose default %a representation
// differs between libc implementations and {fmt}. Keep this as the first
// sweep in its original file so resource comparison pairs the same kernel.
#ifndef TEST_INC
#define TEST_NAME hexfloat_sweep
#define TEST_INC "test_hexfloat_sweep.cpp"
#include "test_body.inc"
#else
#include "sweep_values.inc"
SWEEP_DOUBLES("{:a}");
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef SWEEP_DOUBLES_EXP
#undef SWEEP_FIXED_FITS
#undef XORSHIFT
#endif
