// Center alignment and custom fill are independent specifiers-path limits.
// The particular value needs no padding, but the format must remain correct
// for arbitrary runtime values, so do not admit it based on that coincidence.
#ifndef TEST_INC
#define TEST_NAME hexfloat_layout
#define TEST_INC "test_hexfloat_layout.cpp"
#include "test_body.inc"
#else
RUN(PRINT("{:^20a}\n", 3.14));
RUN(PRINT("{:*>20a}\n", 3.14));
#endif
