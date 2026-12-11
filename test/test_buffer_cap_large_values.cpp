// Buffer-only large values whose reference output needs bounded construction.
#ifndef TEST_INC
#define TEST_NAME buffer_cap_large_values
#define TEST_INC "test_buffer_cap_large_values.cpp"
#include "test_body.inc"
#else

// Huge dynamic values must not overflow padding arithmetic or write beyond
// the buffer. {fmt} would allocate gigabytes for its full output, so generate
// just the bounded prefix expected from the documented truncation.
#ifdef FFMT_REFERENCE_PASS
RUN({
  for (int i = 0; i < 42; i++) std::printf("─");
  std::printf("\n");
});
RUN(std::printf("a%127c\n", ' '));
RUN(std::cout << ::fmt::format("{:.130g}\n", 1.5e-5));
RUN(PRINT("{:.500g}\n", 0x1.e0b87a794779p+983));
RUN(std::cout << ffmt_reference(::fmt::format("{:.1000g}\n", 1e-4)));
#else
RUN(PRINTLN("{:─>{}}", 42, 1000000000));
RUN(PRINTLN("a{:>{}}", 42, std::numeric_limits<int>::max()));
RUN(PRINT("{:.{}g}\n", 1.5e-5, 1000000000));
RUN(PRINT("{:.{}g}\n", 0x1.e0b87a794779p+983, 500));
RUN(PRINT("{:.{}g}\n", 1e-4, std::numeric_limits<int>::max()));
#endif

RUN(PRINT("{:.124g}\n", 1e-100));

#endif
