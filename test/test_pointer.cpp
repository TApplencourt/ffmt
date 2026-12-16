#ifndef TEST_INC
#define TEST_NAME pointer
#define TEST_INC "test_pointer.cpp"
#include "test_body.inc"
#else

// A file of its own: a fault here (nvc++ -O2,
// toolchain_bugs/nvcxx_omp_O2_lambda_param_through_identity.cpp) stops only
// these tests, not the rest of misc.

// Fixed-value casts so host and device produce identical addresses (no real
// &x: device address would diverge from the host {fmt} reference).
RUN(PRINT("{}\n",         reinterpret_cast<void*>(0xdeadbeef)));
RUN(PRINT("{:p}\n",       reinterpret_cast<void*>(0xcafef00d)));
RUN(PRINT("[{:>20p}]\n",  reinterpret_cast<void*>(0xdeadbeef)));
RUN(PRINT("[{:<20p}]\n",  reinterpret_cast<void*>(0xdeadbeef)));
// {:p} on a char pointer prints the address, as {fmt} does (std::format
// rejects it; this used to be a negative test).
RUN(PRINT("{:p}\n",       reinterpret_cast<const char*>(0xdeadbeef)));
RUN(PRINT("[{:>20p}]\n",  reinterpret_cast<const char*>(0xcafef00d)));
// Pointers are right-aligned by default (the buffer path left-aligned them).
RUN(PRINT("[{:20}]\n",    reinterpret_cast<void*>(0xdeadbeef)));
RUN(PRINT("[{:20p}]\n",   reinterpret_cast<void*>(0xdeadbeef)));
RUN(PRINT("[{:20p}]\n",   reinterpret_cast<const char*>(0xdeadbeef)));

// Null-pointer formatting — {fmt} prints "0x0" on both paths.
RUN(PRINT("{}\n",         static_cast<void*>(nullptr)));
RUN(PRINT("{:p}\n",       static_cast<void*>(nullptr)));

// nullptr, as a null void*: "0x0".
RUN(PRINT("{}\n", nullptr));
RUN(PRINT("{:p}\n", nullptr));

#endif
