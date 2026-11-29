// Arbitrary double values include subnormals, whose default %a representation
// differs between libc implementations and {fmt}.
#ifndef TEST_INC
#define TEST_NAME hexfloat_sweep_double
#define TEST_INC "test_hexfloat_sweep_double.cpp"
#include "test_body.inc"
#else
#include "sweep_values.inc"
SWEEP_DOUBLES("{:a}");
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef XORSHIFT
#endif
