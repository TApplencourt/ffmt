#ifndef TEST_INC
#define TEST_NAME character_conversions
#define TEST_INC "test_character_conversions.cpp"
#include "test_body.inc"
#else

RUN(PRINT("{:05c}\n", 65));

// Integer character conversions can produce '%', so AdaptiveCpp's emit must
// escape it even when the format literal contains no percent sign.
RUN(PRINT("{:c}\n", 37));
RUN(PRINT("{:c}\n", static_cast<signed char>(37)));
RUN(PRINT("{:c}\n", static_cast<unsigned char>(37)));

#endif
