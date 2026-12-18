// A user's kernel that takes all the __constant__ memory and all the static
// shared memory a kernel may have still prints: ffmt adds to neither. On
// CUDA and HIP each case reads both arrays, so its kernel holds them, and a
// byte more fails the build ("File uses too much global constant data", or
// shared data). Elsewhere use_user_memory() is 0 and these are plain cases.
// The tables ffmt indexes at run time: dragonbox's, float and double, and
// the wide-character one, read by a string with a width.
#ifndef TEST_INC
#define TEST_NAME user_memory
#define TEST_INC "test_user_memory.cpp"

#include "capture.hpp"

#if defined(__CUDACC__) || defined(__HIPCC__)
#if defined(FFMT_TEST_KOKKOS) && defined(__CUDACC__)
// Kokkos keeps 32 KiB and 16 B of it: kokkos_impl_cuda_constant_memory_buffer
// and desul's two lock pointers.
__constant__ unsigned char user_constant[65536 - 32768 - 16];
#else
__constant__ unsigned char user_constant[65536]; // CUDA's and HIP's limit
#endif
#if defined(__HIPCC__)
__shared__ unsigned char user_shared[65536]; // LDS per work-group
#else
__shared__ unsigned char user_shared[49152]; // static shared memory per block
#endif
#endif

#if (defined(__CUDACC__) || defined(__HIPCC__)) \
    && (defined(__CUDA_ARCH__) || defined(__HIP_DEVICE_COMPILE__))
#define USER_DEVICE_PASS
#endif

// 0, read through both arrays at a run-time index; volatile, so that the
// compiler keeps them. One thread runs each case.
FMT_HD inline int use_user_memory() {
#ifdef USER_DEVICE_PASS
  unsigned i = opaque(0u);
  volatile unsigned char *shared = user_shared;
  volatile const unsigned char *constant = user_constant;
  shared[i] = constant[i];
  return shared[i] - constant[i];
#else
  return 0;
#endif
}

// Two wide characters. On CUDA and HIP through opaque, or the compiler
// measures the literal and drops the table; elsewhere the literal, as
// Intel's %s needs (#132). Width 4 is their width: no padding, so the
// specifiers path, which counts bytes, prints the same.
#ifdef USER_DEVICE_PASS
#define WIDE_STRING opaque("日本")
#else
#define WIDE_STRING "日本"
#endif

#include "test_body.inc"
#else

RUN(PRINT("{}\n", 0.1 + use_user_memory()));
RUN(PRINT("{}\n", 0.1f + use_user_memory()));
RUN(PRINT("{:12.3e} {}\n", 2.5, use_user_memory()));
// Last: on the specifiers-path ids a string argument crashes the binary
// (as strings:1).
RUN(PRINT("[{:>4}] {}\n", WIDE_STRING, use_user_memory()));

#endif
