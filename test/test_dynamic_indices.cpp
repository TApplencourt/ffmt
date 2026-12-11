// Dynamic argument indices and their accepted argument types. Kept apart from
// ordinary dynamic values to avoid changing their device-code generation.
#ifndef TEST_INC
#define TEST_NAME dynamic_indices
#define TEST_INC "test_dynamic_indices.cpp"
#include "test_body.inc"
#else

RUN(PRINT("{0:{10}d}\n", 42, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8));

// These are runtime format_error in {fmt}; rejecting them at compile time
// avoids silently treating a character or boolean as an integer width.
static_assert(!ffmt::detail::dynamic_integer<bool>);
static_assert(!ffmt::detail::dynamic_integer<char>);
static_assert(ffmt::detail::dynamic_integer<int8_t>);
static_assert(ffmt::detail::dynamic_integer<uint64_t>);

#endif
