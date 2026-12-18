// One print from many work items at once. Each print must reach the output
// whole, not mixed with the prints of other work items. The line has no
// repeated character, so a line mixed with another changes the output; all
// lines are the same, so their order does not.
#ifndef TEST_INC
#define TEST_NAME interleave
#define TEST_INC "test_interleave.cpp"
#include "test_body.inc"
#else

RUN_PARALLEL(256, PRINTLN("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"));

#endif
