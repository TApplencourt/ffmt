#ifndef TEST_INC
#define TEST_NAME float_shortest
#define TEST_INC "test_float_shortest.cpp"
#include "test_body.inc"
#else

// No type and no precision: shortest round-trip digits and {fmt}'s notation
// boundaries, checked on both formatting paths against the pinned {fmt}.
RUN(PRINT("{}\n", 1000000.0));
RUN(PRINT("{}\n", 1e16));
RUN(PRINT("{}\n", 0.0001));
RUN(PRINT("{}\n", 0.00001));
RUN(PRINT("{}\n", 0.30000000000000004));
RUN(PRINT("{}\n", 9.999999999999998));
RUN(PRINT("{}\n", 4.9406564584124654e-324));
RUN(PRINT("{}\n", 2.2250738585072009e-308));
RUN(PRINT("{}\n", 1.4012984643248171e-45f));
RUN(PRINT("{}\n", 16777218.0f));
RUN(PRINT("{}\n", -0.0));

// Layout is part of the same atomic specifier-path printf call as notation
// and precision selection; no character staging or auxiliary printf is used.
RUN(PRINT("[{:+}]\n", 1e15));
RUN(PRINT("[{: }]\n", 1e16));
RUN(PRINT("[{:+024}]\n", 0.30000000000000004));
RUN(PRINT("[{:<24}]\n", 1.2676506002282294e30));
RUN(PRINT("[{:>24}]\n", 1e-4));
RUN(PRINT("[{:#}]\n", 1000000.0));
RUN(PRINT("[{:#}]\n", 1e16));
RUN(PRINT("prefix [{:+24}] suffix\n", 0.30000000000000004));
RUN(PRINT("prefix [{:+24}] [{:<12}] suffix\n", 1e16, 1000000.0f));
RUN(PRINT("[{:012}]\n", -2.5e-7f));

RUN(PRINT("{}\n", std::numeric_limits<double>::max()));
RUN(PRINT("{}\n", std::numeric_limits<float>::max()));

#endif
