// Default-precision float sweep. Double and fixed-precision sweeps remain
// separate because printf is not portable for those arbitrary input values.
#ifndef TEST_INC
#define TEST_NAME hexfloat_sweep_float
#define TEST_INC "test_hexfloat_sweep_float.cpp"
#include "test_body.inc"
#else
#include "sweep_values.inc"
SWEEP_FLOATS("{:a}");
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef SWEEP_DOUBLES_EXP
#undef SWEEP_FIXED_FITS
#undef XORSHIFT
#endif
