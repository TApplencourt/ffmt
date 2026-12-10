// Differential sweep against {fmt}: deterministic pseudo-random floats,
// {:g}, and no type with a precision. The sweeps are split by presentation type
// (test_float_sweep_{shortest,general,fixed,exp}.cpp; hexadecimal is
// test_hexfloat_sweep*.cpp) so that they compile in parallel: in one file,
// an AMDGPU -O2 build took as long as all the other tests of the id. A file
// of its own also means that an id that cannot compile it loses only these
// tests (test/configs.json lists them under failed_to_compile).
#ifndef TEST_INC
#define TEST_NAME float_sweep_general
#define TEST_INC "test_float_sweep_general.cpp"
#include "test_body.inc"
#else
#include "sweep_values.inc"
SWEEP_DOUBLES("{:g}");
SWEEP_DOUBLES("{:.1g}");
SWEEP_DOUBLES("{:.17g}");
SWEEP_DOUBLES("{:#g}");
SWEEP_DOUBLES("{:.5}");
SWEEP_FLOATS("{:g}");
// Here, after the sweeps: the resource check (test/resource_usage.py) matches
// their OpenMP kernels with the base branch's by line.
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef SWEEP_DOUBLES_EXP
#undef SWEEP_FIXED_FITS
#undef XORSHIFT
#endif
