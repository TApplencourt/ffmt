// Differential sweep against {fmt}: deterministic pseudo-random floats,
// no type and no precision: shortest round-trip digits. The sweeps are split by presentation type
// (test_float_sweep_{shortest,general,fixed,exp}.cpp; hexadecimal is
// test_hexfloat_sweep*.cpp) so that they compile in parallel: in one file,
// an AMDGPU -O2 build took as long as all the other tests of the id. A file
// of its own also means that an id that cannot compile it loses only these
// tests (test/configs.json lists them under failed_to_compile).
#ifndef TEST_INC
#define TEST_NAME float_sweep_shortest
#define TEST_INC "test_float_sweep_shortest.cpp"
#include "test_body.inc"
#else
#include "sweep_values.inc"
SWEEP_DOUBLES("{}");
SWEEP_DOUBLES("{:+15}");
SWEEP_DOUBLES("{:#}");
SWEEP_FLOATS("{}");
SWEEP_FLOATS("{:12}");
SWEEP_FLOATS("{:#}");
// Here, after the sweeps: the resource check (test/resource_usage.py) matches
// their OpenMP kernels with the base branch's by line.
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef SWEEP_DOUBLES_EXP
#undef SWEEP_FIXED_FITS
#undef XORSHIFT
#endif
