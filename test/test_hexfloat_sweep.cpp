// Default-precision hexadecimal sweeps against {fmt}. These are exact for
// float/double; fixed-precision sweeps are separate because of rounding ties.
#ifndef TEST_INC
#define TEST_NAME hexfloat_sweep
#define TEST_INC "test_hexfloat_sweep.cpp"
#include "test_body.inc"
#else
#include "sweep_values.inc"
SWEEP_DOUBLES("{:a}");
SWEEP_FLOATS("{:a}");
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef XORSHIFT
#endif
