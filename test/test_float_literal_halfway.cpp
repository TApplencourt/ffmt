#ifndef TEST_INC
#define TEST_NAME float_literal_halfway
#define TEST_INC "test_float_literal_halfway.cpp"
#include "test_body.inc"
#else

// 16777217 is halfway between the floats 16777216 and 16777218: the literal
// is 16777216 (ties to even). nvcc reads it as 16777218, so this case fails
// on the nvcc ids that use an x86-64 host compiler
// (toolchain_bugs/nvcc_float_literal_halfway.cpp). In a file of its own so
// that this failure does not stand for a case of another file.
RUN(PRINT("{}\n", 16777217.0f * 64));

#endif
