#ifndef TEST_INC
#define TEST_NAME buffer_cap_float
#define TEST_INC "test_buffer_cap_float.cpp"
#include "test_body.inc"
#else

// ── {} of a float near the buffer cap ─────────────────────────────────────────
// The sign, then the digits that fit. Not in buffer_cap: like every write
// near the cap these crash on the Intel ids, and like floats they do not
// build on chipStar -O2 (SPV_ALTERA_arbitrary_precision_integers), which
// would take buffer_cap's other cases down there.
#define FILL120 "........................................................................................................................"
RUN(PRINT("{}{}\n", FILL120, -1.2345678901234567e-300));     // 8 left: sign + 7
RUN(PRINT("{}.......{}\n", FILL120, -1.5));                    // 1 left: the sign only
RUN(PRINT("{}........{}\n", FILL120, -1.5));                   // full
#undef FILL120

#endif
