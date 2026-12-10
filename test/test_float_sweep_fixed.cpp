// Differential sweep against {fmt}: deterministic pseudo-random floats,
// {:f}. The sweeps are split by presentation type
// (test_float_sweep_{shortest,general,fixed,exp}.cpp; hexadecimal is
// test_hexfloat_sweep*.cpp) so that they compile in parallel: in one file,
// an AMDGPU -O2 build took as long as all the other tests of the id. A file
// of its own also means that an id that cannot compile it loses only these
// tests (test/configs.json lists them under failed_to_compile).
#ifndef TEST_INC
#define TEST_NAME float_sweep_fixed
#define TEST_INC "test_float_sweep_fixed.cpp"
#include "test_body.inc"
#else
#include "sweep_values.inc"
SWEEP_DOUBLES_EXP("{:f}", 0, SWEEP_FIXED_FITS);
SWEEP_DOUBLES_EXP("{:.0f}", 0, SWEEP_FIXED_FITS);
SWEEP_DOUBLES_EXP("{:.3f}", 0, SWEEP_FIXED_FITS);
SWEEP_DOUBLES_EXP("{:.17f}", 0, SWEEP_FIXED_FITS);
SWEEP_FLOATS("{:.10f}");
// The {:f} sweeps stop below 2^300 (SWEEP_FIXED_FITS) so that every line fits
// in the buffer path's FFMT_BUFFER_SIZE; test_buffer_cap.cpp sweeps the rest.
// Here, after the sweeps: the resource check (test/resource_usage.py) matches
// their OpenMP kernels with the base branch's by line.
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef SWEEP_DOUBLES_EXP
#undef SWEEP_FIXED_FITS
#undef XORSHIFT
#endif
