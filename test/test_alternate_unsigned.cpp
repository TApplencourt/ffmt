// Unwidth unsigned alternate hex: an explicit prefix also covers zero, where
// printf's %#x differs from {fmt}. Small types verify promotion to %x.
#ifndef TEST_INC
#define TEST_NAME alternate_unsigned
#define TEST_INC "test_alternate_unsigned.cpp"
#include "test_body.inc"
#else
RUN(PRINT("{:#x}\n", 0u));
RUN(PRINT("{:#X}\n", 0u));
RUN(PRINT("{:#x}\n", 255u));
RUN(PRINT("{:#X}\n", static_cast<uint16_t>(0xabcd)));

// Original alternate buffer-cap case, preserved byte for byte.
#define FILL120 "........................................................................................................................"
RUN(PRINT("{}{:#X}\n", FILL120, ~0ull));                      // prefix + base 16
#undef FILL120
#endif
