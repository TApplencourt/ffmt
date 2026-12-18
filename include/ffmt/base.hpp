// ffmt/base.hpp — print what fmt::format prints, from device code (SYCL,
// OpenMP target, CUDA, HIP, ...).
//
// Two paths, picked from the compiler (FFMT_BUFFER_PATH): the specifiers
// path (DPC++, icpx OpenMP) converts the format string to a printf format
// at compile time and lets the device printf format the arguments; the
// buffer path (everything else) formats into a buffer and prints it once.
//
// Usage:
//   FFMT_PRINT("{} + {} = {}", a, b, c);   // the spelling for both paths
//   FFMT_PRINTLN("{} + {} = {}", a, b, c);

#pragma once

// ── Toolchain family (auto, not user-overridable) ───────────────────────
// Exactly one is defined, the first that matches: AdaptiveCpp defines
// SYCL_LANGUAGE_VERSION and __clang__, icpx defines __clang__, and clang's
// CUDA host pass defines __NVPTX__ (and _OPENMP with -fopenmp).
#if defined(__ADAPTIVECPP__) || defined(__HIPSYCL__) || defined(__ACPP__)
  #define FFMT_ACPP 1       // AdaptiveCpp
#elif defined(SYCL_LANGUAGE_VERSION)
  #define FFMT_DPCPP 1      // icpx or intel/llvm clang++ -fsycl
#elif defined(__CUDACC__) || defined(__HIPCC__)
  #define FFMT_CUDA_HIP 1   // nvcc, clang CUDA, hipcc: host and device passes
#elif defined(__INTEL_LLVM_COMPILER) && defined(_OPENMP)
  #define FFMT_ICPX_OMP 1   // icpx OpenMP
#elif defined(__clang__) && defined(_OPENMP)
  #define FFMT_CLANG_OMP 1  // clang OpenMP: host and device passes
#elif defined(__NVCOMPILER) && defined(_OPENMP)
  #define FFMT_NVHPC_OMP 1  // nvc++ -mp (-mp=gpu: host and device)
#else
  #define FFMT_HOST 1       // g++ (even with -fopenmp), clang without OpenMP, ...
#endif

// ── Formatting path ─────────────────────────────────────────────────────
// 1 = buffer path      (build a char[] in fmt_buf, emit once via
//                       FFMT_EMIT_BUFFER).
// 0 = specifiers path  (compile-time printf format string, emit via
//                       FFMT_EMIT_PRINTF with live args). It only handles
//                       printf-compatible specs; the buffer path handles the
//                       full feature set.
// Default: specifiers path on SPIR-V, whose printf needs the format as a
// literal in constant memory; buffer path everywhere else. Not chipStar
// (HIP over SPIR-V): its printf takes a run-time %s.
// User may #define before include to override (the host tests do this to
// exercise both paths).
#if !defined(FFMT_BUFFER_PATH)
  #if (defined(__SPIR__) || defined(__SPIRV__)) && !defined(__HIP_PLATFORM_SPIRV__)
    #define FFMT_BUFFER_PATH 0
  #else
    #define FFMT_BUFFER_PATH 1
  #endif
#endif

// FMT_HD: function attribute that makes a declaration callable from both
// host and device code under CUDA and HIP. They have no namespace/region-
// level "everything below is device code" pragma (unlike OpenMP's
// `#pragma omp declare target`), so we tag every transitively-reachable
// function from the public entry points. Expands to nothing for other
// builds so the same header compiles unchanged for SYCL/OpenMP/host.
#if defined(__CUDACC__) || defined(__HIPCC__)
  #define FMT_HD __host__ __device__
#else
  #define FMT_HD
#endif

// ── SYCL headers ─────────────────────────────────────────────────────────
// Include SYCL only when we know SYCL types are in scope; otherwise pull in
// <cstdio> for the host/OpenMP backends (and the host test rig). The same
// derived condition gates the built-in formatter<sycl::range/id/item/nd_item>
// specializations at the bottom of the header.
#if defined(FFMT_ACPP) || defined(FFMT_DPCPP)
  #include <sycl/sycl.hpp>
  #if defined(FFMT_DPCPP)
    #include <sycl/ext/oneapi/experimental/builtins.hpp>
  #endif
#else
  #include <cstdio>
  #if defined(__HIPCC__)
    #include <hip/hip_runtime.h>  // the device printf (CUDA's comes implicitly)
  #endif
#endif

// ── Address-space attribute for SPIRV-path format strings ───────────────
// The SPIR backend's printf requires the format string to live in
// address-space 2 (opencl_constant). SYCL has a clang pass
// (SYCLMutatePrintfAddrspacePass) that promotes strings automatically;
// other SPIR producers (OpenMP-target-SPIR64, plain SPIR-V emission) don't.
// Marking our `static constexpr char[]` with the attribute satisfies both:
// SYCL's pass treats it as a no-op, OpenMP-target avoids the
// `RequiresExtension: SPV_EXT_relaxed_printf_string_address_space` link
// error without needing -Xspirv-translator flags.
#if !defined(FFMT_CONST_AS)
  #if defined(__SPIR__) || defined(__SPIRV__)
    #define FFMT_CONST_AS __attribute__((opencl_constant))
  #else
    #define FFMT_CONST_AS
  #endif
#endif

// ── Memory space of the lookup tables ───────────────────────────────────
// clang CUDA puts const device data in the __constant__ bank, 64 KiB per
// module shared with the user's __constant__ variables: a kernel that uses
// all of it no longer builds once it prints ("File uses too much global
// constant data"). __device__ keeps the tables in global memory, as nvcc
// does by itself; nvcc rejects a static __device__ local.
#if defined(__clang__) && defined(__CUDA__)
  #define FFMT_TABLE_AS __device__
#else
  #define FFMT_TABLE_AS
#endif

// ── Emit hooks ──────────────────────────────────────────────────────────
// Either may be user-defined before include (custom streams, instrumented
// emit, ...).
// FFMT_EMIT_PRINTF(fmt, ...) — specifiers path: a printf-like sink.
#if !defined(FFMT_EMIT_PRINTF)
  #if defined(FFMT_ACPP) || defined(FFMT_DPCPP)
    #define FFMT_EMIT_PRINTF(...) ::sycl::ext::oneapi::experimental::printf(__VA_ARGS__)
  #elif (defined(__SPIR__) || defined(__SPIRV__)) && !defined(__HIP_PLATFORM_SPIRV__)
    // OpenMP offload to SPIR-V, icpx or clang (host passes take ::printf
    // below): the OpenCL printf. Of its two overloads, the format's address
    // space picks one (always 2, see FFMT_CONST_AS). clang's OpenMP device
    // printf is a stub that prints nothing.
    template <typename... Args>
    extern int __spirv_ocl_printf(
        const __attribute__((opencl_constant)) char* Format, Args... args);
    template <typename... Args>
    extern int __spirv_ocl_printf(const char* Format, Args... args);
    // A macro, not a wrapper function: at -O0 icpx keeps a wrapper's format
    // parameter in a private alloca, even when inlined, and the SPIR-V printf
    // no longer sees the constant literal: every print crashes
    // (toolchain_bugs/icpx_omp_O0_printf_wrapper.cpp).
    #define FFMT_EMIT_PRINTF(...) __spirv_ocl_printf(__VA_ARGS__)
  #else
    #define FFMT_EMIT_PRINTF(...) ::printf(__VA_ARGS__)
  #endif
#endif

// FFMT_EMIT_BUFFER(out, escape_pct) — buffer path: emit out.data, a
// null-terminated char[]. `escape_pct` is a hint that the output may hold
// a '%', which matters only to a sink that takes it as a printf format
// (AdaptiveCpp's device print); verbatim writers ignore it.
#if !defined(FFMT_EMIT_BUFFER)
  #if defined(FFMT_ACPP)
    // ACPP SSCP: JIT-branch on the actual backend.
    //   host SSCP: fputs (verbatim, no % escaping needed)
    //   device SSCP (PTX/CUDA): __acpp_sscp_print → vprintf, needs % escaping
    #define FFMT_EMIT_BUFFER(out, escape_pct)                                  \
      __acpp_if_target_sscp(                                                   \
        ::sycl::AdaptiveCpp_jit::compile_if_else(                              \
          ::sycl::AdaptiveCpp_jit::reflect<                                    \
            ::sycl::AdaptiveCpp_jit::reflection_query::compiler_backend>() ==  \
            ::sycl::AdaptiveCpp_jit::compiler_backend::host,                   \
          [&](){ ::fputs((out).data, stdout); },                               \
          [&](){                                                               \
            if (escape_pct)                                                    \
              ::ffmt::detail::buffer_path::escape_percent_inplace(out);        \
            (out).data[(out).len] = '\0';                                      \
            __acpp_sscp_print((out).data);                                     \
          });                                                                  \
      )
  #elif defined(FFMT_CLANG_OMP) && defined(__NVPTX__) && __clang_major__ >= 20
    // clang >= 20 OpenMP, NVPTX device pass: fwrite, not printf. clang turns
    // a device printf into a call to vprintf, which ptxas compiles as the
    // CUDA system call, but with the LLVM GPU libc installed the call links
    // to libc's vprintf, an ordinary function that overwrites registers the
    // caller keeps across it (toolchain_bugs/clang_omp_libc_vprintf.c).
    // Needs that GPU libc: without it fwrite does not link; define
    // FFMT_EMIT_BUFFER as the printf("%s") below to use the CUDA vprintf.
    #define FFMT_EMIT_BUFFER(out, escape_pct) \
      do { \
        (void)(escape_pct); \
        (void)::fwrite((out).data, 1, static_cast<size_t>((out).len), stdout); \
      } while (0)
  #elif defined(FFMT_CUDA_HIP) || defined(FFMT_CLANG_OMP) || defined(FFMT_NVHPC_OMP)
    // CUDA, HIP, clang and nvc++ OpenMP, host included: printf("%s", buf). The
    // device printf takes any char pointer as a %s argument and prints it
    // verbatim.
    #define FFMT_EMIT_BUFFER(out, escape_pct) \
      do { (void)(escape_pct); ::printf("%s", (out).data); } while (0)
  #else
    // Everything else (the host tests, g++ even with -fopenmp, clang without
    // it; DPC++ and icpx OpenMP too, unused on their specifiers path):
    // verbatim fputs.
    #define FFMT_EMIT_BUFFER(out, escape_pct) \
      do { (void)(escape_pct); ::fputs((out).data, stdout); } while (0)
  #endif
#endif

#include <array>
#include <complex>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <tuple>
#include <type_traits>
#include <utility> // std::index_sequence


namespace ffmt {

namespace detail {

// ============================================================
// Dragonbox — shortest-decimal float formatting for device code
// ============================================================
// Ported from fmtlib (https://github.com/fmtlib/fmt) v12.0.1
// Original algorithm: https://github.com/jk-jeon/dragonbox
// License: MIT (same as fmt)
//
// Produces the shortest decimal representation of float/double.
// Uses compressed cache tables (216 bytes) — GPU-friendly.

// OpenMP target-offload backends (clang/CUDA) need the dragonbox lookup
// tables (and the functions that index into them) visible on the device
// side, otherwise nvlink fails with "Undefined reference to
// double_pow10_significands". `inline constexpr` makes the host emit the
// symbol but doesn't propagate it to NVPTX. The `#pragma omp declare
// target` wrap fixes that for any OpenMP-aware compiler; ignored when
// _OPENMP is undefined (icpx -fsycl, acpp, plain CPU coverage).
#ifdef _OPENMP
#pragma omp declare target
#endif
namespace dragonbox {

struct uint128 {
  uint64_t hi, lo;
  constexpr uint128(uint64_t h, uint64_t l) : hi(h), lo(l) {}
  constexpr uint64_t high() const { return hi; }
  constexpr uint64_t low() const { return lo; }
  constexpr uint128 &operator+=(uint64_t rhs) {
    uint64_t new_lo = lo + rhs;
    hi += (new_lo < lo) ? 1 : 0;
    lo = new_lo;
    return *this;
  }
};

FMT_HD inline auto umul128(uint64_t x, uint64_t y) noexcept -> uint128 {
  const uint64_t mask = 0xFFFFFFFFu;
  uint64_t a = x >> 32, b = x & mask;
  uint64_t c = y >> 32, d = y & mask;
  uint64_t ac = a * c, bc = b * c, ad = a * d, bd = b * d;
  uint64_t mid = (bd >> 32) + (ad & mask) + (bc & mask);
  return {ac + (mid >> 32) + (ad >> 32) + (bc >> 32), (mid << 32) + (bd & mask)};
}

FMT_HD inline auto umul128_upper64(uint64_t x, uint64_t y) noexcept -> uint64_t {
#if ((defined(__SPIR__) || defined(__SPIRV__)) && defined(__SYCL_COMPILER_VERSION) && \
    __SYCL_COMPILER_VERSION == 20261014 && !defined(__INTEL_LLVM_COMPILER)) || \
  defined(__HIP_PLATFORM_SPIRV__)
  auto full_product = [](uint64_t left, uint64_t right) __attribute__((noinline)) {
    return umul128(left, right);
  };
  return full_product(x, y).high();
#else
  return umul128(x, y).high();
#endif
}

FMT_HD inline auto umul192_upper128(uint64_t x, uint128 y) noexcept -> uint128 {
  uint128 r = umul128(x, y.high());
  r += umul128_upper64(x, y.low());
  return r;
}

FMT_HD inline auto umul192_lower128(uint64_t x, uint128 y) noexcept -> uint128 {
  uint64_t high = x * y.high();
  uint128 high_low = umul128(x, y.low());
  return {high + high_low.high(), high_low.low()};
}

// Precondition: r != 0, else the left shift is by the full width (UB).
// The callers pass 1 or 2.
FMT_HD inline auto rotr(uint32_t n, uint32_t r) noexcept -> uint32_t {
  r &= 31;
  return (n >> r) | (n << (32 - r));
}

FMT_HD inline auto rotr(uint64_t n, uint32_t r) noexcept -> uint64_t {
  r &= 63;
  return (n >> r) | (n << (64 - r));
}

FMT_HD inline auto floor_log10_pow2(int e) noexcept -> int { return (e * 315653) >> 20; }

FMT_HD inline auto floor_log2_pow10(int e) noexcept -> int { return (e * 1741647) >> 19; }

FMT_HD inline auto floor_log10_pow2_minus_log10_4_over_3(int e) noexcept -> int {
  return (e * 631305 - 261663) >> 21;
}

template <typename T> struct float_info;

template <> struct float_info<float> {
  using carrier_uint = uint32_t;
  static constexpr int kappa = 1;
  static constexpr int big_divisor = 100;
  static constexpr int small_divisor = 10;
  static constexpr int min_k = -31;
  static constexpr int shorter_interval_tie = -35;
};

template <> struct float_info<double> {
  using carrier_uint = uint64_t;
  static constexpr int kappa = 2;
  static constexpr int big_divisor = 1000;
  static constexpr int small_divisor = 100;
  static constexpr int min_k = -292;
  static constexpr int shorter_interval_tie = -77;
};

template <typename T> struct decimal_fp {
  typename float_info<T>::carrier_uint significand;
  int exponent;
};

template <typename Float> constexpr auto num_significand_bits() -> int {
  return std::numeric_limits<Float>::digits - 1;
}

template <typename Float>
constexpr auto exponent_mask() -> typename float_info<Float>::carrier_uint {
  using uint = typename float_info<Float>::carrier_uint;
  return (~uint(0) >> 1) & ~((uint(1) << num_significand_bits<Float>()) - 1);
}

struct div_info {
  uint32_t divisor;
  int shift;
};
static constexpr div_info div_infos[] = {{10, 16}, {100, 16}};

template <int N> FMT_HD auto check_divisibility_and_divide_by_pow10(uint32_t &n) noexcept -> bool {
  constexpr auto info = div_infos[N - 1];
  constexpr uint32_t magic = (1u << info.shift) / info.divisor + 1;
  n *= magic;
  const uint32_t mask = (1u << info.shift) - 1;
  bool result = (n & mask) < magic;
  n >>= info.shift;
  return result;
}

FMT_HD inline auto divide_by_10_to_kappa_plus_1(uint32_t n) noexcept -> uint32_t {
  return static_cast<uint32_t>((static_cast<uint64_t>(n) * 1374389535) >> 37);
}

FMT_HD inline auto divide_by_10_to_kappa_plus_1(uint64_t n) noexcept -> uint64_t {
  return umul128_upper64(n, 2361183241434822607ull) >> 7;
}

template <typename U> struct mul_result {
  U result;
  bool is_integer;
};
struct mul_parity_result {
  bool parity;
  bool is_integer;
};

// The upper 64 bits of a cache entry: all that the delta and the shorter-
// interval bounds read.
FMT_HD inline auto high64(uint64_t cache) noexcept -> uint64_t { return cache; }
FMT_HD inline auto high64(const uint128 &cache) noexcept -> uint64_t { return cache.high(); }

template <typename T> struct cache_accessor;

template <> struct cache_accessor<float> {
  static FMT_HD auto get_cached_power(int k) noexcept -> uint64_t {
    // Function-local, not at namespace scope: nvcc lets device code index a
    // namespace-scope constexpr array only in a constant expression (#64).
    static FFMT_TABLE_AS constexpr uint64_t float_pow10_table[] = {
        0x81ceb32c4b43fcf5, 0xa2425ff75e14fc32, 0xcad2f7f5359a3b3f, 0xfd87b5f28300ca0e,
        0x9e74d1b791e07e49, 0xc612062576589ddb, 0xf79687aed3eec552, 0x9abe14cd44753b53,
        0xc16d9a0095928a28, 0xf1c90080baf72cb2, 0x971da05074da7bef, 0xbce5086492111aeb,
        0xec1e4a7db69561a6, 0x9392ee8e921d5d08, 0xb877aa3236a4b44a, 0xe69594bec44de15c,
        0x901d7cf73ab0acda, 0xb424dc35095cd810, 0xe12e13424bb40e14, 0x8cbccc096f5088cc,
        0xafebff0bcb24aaff, 0xdbe6fecebdedd5bf, 0x89705f4136b4a598, 0xabcc77118461cefd,
        0xd6bf94d5e57a42bd, 0x8637bd05af6c69b6, 0xa7c5ac471b478424, 0xd1b71758e219652c,
        0x83126e978d4fdf3c, 0xa3d70a3d70a3d70b, 0xcccccccccccccccd, 0x8000000000000000,
        0xa000000000000000, 0xc800000000000000, 0xfa00000000000000, 0x9c40000000000000,
        0xc350000000000000, 0xf424000000000000, 0x9896800000000000, 0xbebc200000000000,
        0xee6b280000000000, 0x9502f90000000000, 0xba43b74000000000, 0xe8d4a51000000000,
        0x9184e72a00000000, 0xb5e620f480000000, 0xe35fa931a0000000, 0x8e1bc9bf04000000,
        0xb1a2bc2ec5000000, 0xde0b6b3a76400000, 0x8ac7230489e80000, 0xad78ebc5ac620000,
        0xd8d726b7177a8000, 0x878678326eac9000, 0xa968163f0a57b400, 0xd3c21bcecceda100,
        0x84595161401484a0, 0xa56fa5b99019a5c8, 0xcecb8f27f4200f3a, 0x813f3978f8940985,
        0xa18f07d736b90be6, 0xc9f2c9cd04674edf, 0xfc6f7c4045812297, 0x9dc5ada82b70b59e,
        0xc5371912364ce306, 0xf684df56c3e01bc7, 0x9a130b963a6c115d, 0xc097ce7bc90715b4,
        0xf0bdc21abb48db21, 0x96769950b50d88f5, 0xbc143fa4e250eb32, 0xeb194f8e1ae525fe,
        0x92efd1b8d0cf37bf, 0xb7abc627050305ae, 0xe596b7b0c643c71a, 0x8f7e32ce7bea5c70,
        0xb35dbf821ae4f38c, 0xe0352f62a19e306f};
    return float_pow10_table[k - float_info<float>::min_k];
  }

  static FMT_HD auto compute_mul(uint32_t u, const uint64_t &cache) noexcept
      -> mul_result<uint32_t> {
    auto r = umul128_upper64(static_cast<uint64_t>(u) << 32, cache);
    return {static_cast<uint32_t>(r >> 32), static_cast<uint32_t>(r) == 0};
  }

  static FMT_HD auto compute_mul_parity(uint32_t two_f, const uint64_t &cache,
                                        int beta) noexcept -> mul_parity_result {
    uint64_t r = two_f * cache;
    return {((r >> (64 - beta)) & 1) != 0, static_cast<uint32_t>(r >> (32 - beta)) == 0};
  }
};

template <> struct cache_accessor<double> {
  static FMT_HD auto get_cached_power(int k) noexcept -> uint128 {
    constexpr int compression_ratio = 27;
    // Function-local, not at namespace scope: nvcc lets device code index a
    // namespace-scope constexpr array only in a constant expression (#64).
    static FFMT_TABLE_AS constexpr uint128 double_pow10_significands[] = {
        {0xff77b1fcbebcdc4f, 0x25e8e89c13bb0f7b}, {0xce5d73ff402d98e3, 0xfb0a3d212dc81290},
        {0xa6b34ad8c9dfc06f, 0xf42faa48c0ea481f}, {0x86a8d39ef77164bc, 0xae5dff9c02033198},
        {0xd98ddaee19068c76, 0x3badd624dd9b0958}, {0xafbd2350644eeacf, 0xe5d1929ef90898fb},
        {0x8df5efabc5979c8f, 0xca8d3ffa1ef463c2}, {0xe55990879ddcaabd, 0xcc420a6a101d0516},
        {0xb94470938fa89bce, 0xf808e40e8d5b3e6a}, {0x95a8637627989aad, 0xdde7001379a44aa9},
        {0xf1c90080baf72cb1, 0x5324c68b12dd6339}, {0xc350000000000000, 0x0000000000000000},
        {0x9dc5ada82b70b59d, 0xf020000000000000}, {0xfee50b7025c36a08, 0x02f236d04753d5b5},
        {0xcde6fd5e09abcf26, 0xed4c0226b55e6f87}, {0xa6539930bf6bff45, 0x84db8346b786151d},
        {0x865b86925b9bc5c2, 0x0b8a2392ba45a9b3}, {0xd910f7ff28069da4, 0x1b2ba1518094da05},
        {0xaf58416654a6babb, 0x387ac8d1970027b3}, {0x8da471a9de737e24, 0x5ceaecfed289e5d3},
        {0xe4d5e82392a40515, 0x0fabaf3feaa5334b}, {0xb8da1662e7b00a17, 0x3d6a751f3b936244},
        {0x95527a5202df0ccb, 0x0f37801e0c43ebc9}, {0xf13e34aabb430a15, 0x647726b9e7c68ff0},
    };
    static FFMT_TABLE_AS constexpr uint64_t double_powers_of_5_64[] = {
        0x0000000000000001, 0x0000000000000005, 0x0000000000000019, 0x000000000000007d,
        0x0000000000000271, 0x0000000000000c35, 0x0000000000003d09, 0x000000000001312d,
        0x000000000005f5e1, 0x00000000001dcd65, 0x00000000009502f9, 0x0000000002e90edd,
        0x000000000e8d4a51, 0x0000000048c27395, 0x000000016bcc41e9, 0x000000071afd498d,
        0x0000002386f26fc1, 0x000000b1a2bc2ec5, 0x000003782dace9d9, 0x00001158e460913d,
        0x000056bc75e2d631, 0x0001b1ae4d6e2ef5, 0x000878678326eac9, 0x002a5a058fc295ed,
        0x00d3c21bcecceda1, 0x0422ca8b0a00a425, 0x14adf4b7320334b9};

    int cache_index = (k - float_info<double>::min_k) / compression_ratio;
    int kb = cache_index * compression_ratio + float_info<double>::min_k;
    int offset = k - kb;

    uint128 base_cache = double_pow10_significands[cache_index];
    if (offset == 0)
      return base_cache;

    int alpha = floor_log2_pow10(kb + offset) - floor_log2_pow10(kb) - offset;

    uint64_t pow5 = double_powers_of_5_64[offset];
    uint128 recovered_cache = umul128(base_cache.high(), pow5);
    uint128 middle_low = umul128(base_cache.low(), pow5);

    recovered_cache += middle_low.high();

    uint64_t high_to_middle = recovered_cache.high() << (64 - alpha);
    uint64_t middle_to_low = recovered_cache.low() << (64 - alpha);

    recovered_cache = uint128{(recovered_cache.low() >> alpha) | high_to_middle,
                              ((middle_low.low() >> alpha) | middle_to_low)};
    return {recovered_cache.high(), recovered_cache.low() + 1};
  }

  static FMT_HD auto compute_mul(uint64_t u, const uint128 &cache) noexcept
      -> mul_result<uint64_t> {
    auto r = umul192_upper128(u, cache);
    return {r.high(), r.low() == 0};
  }

  static FMT_HD auto compute_mul_parity(uint64_t two_f, const uint128 &cache,
                                        int beta) noexcept -> mul_parity_result {
    auto r = umul192_lower128(two_f, cache);
    return {((r.high() >> (64 - beta)) & 1) != 0,
            ((r.high() << beta) | (r.low() >> (64 - beta))) == 0};
  }
};

// Strips the trailing decimal zeros of n; returns s plus their count.
template <typename U> FMT_HD inline auto remove_trailing_zeros(U &n, int s = 0) noexcept -> int {
  if constexpr (sizeof(U) == 8) {
    if (n % 100000000u == 0) { // the rest fits 32 bits
      auto n32 = static_cast<uint32_t>(n / 100000000u);
      s = remove_trailing_zeros(n32, 8);
      n = n32;
      return s;
    }
  }
  // Inverses of 5 and 25 mod 2^64; their low halves are those mod 2^32.
  constexpr U mod_inv_5 = static_cast<U>(0xcccccccccccccccdull);
  constexpr U mod_inv_25 = static_cast<U>(0x8f5c28f5c28f5c29ull);
  constexpr U max = ~U(0);
  while (true) {
    auto q = rotr(n * mod_inv_25, 2);
    if (q > max / 100)
      break;
    n = q;
    s += 2;
  }
  auto q = rotr(n * mod_inv_5, 1);
  if (q <= max / 10) {
    n = q;
    s |= 1;
  }
  return s;
}

template <typename T> FMT_HD inline auto shorter_interval_case(int exponent) noexcept -> decimal_fp<T> {
  using carrier_uint = typename float_info<T>::carrier_uint;
  constexpr int sb = num_significand_bits<T>();
  decimal_fp<T> ret;
  const int minus_k = floor_log10_pow2_minus_log10_4_over_3(exponent);
  const int beta = exponent + floor_log2_pow10(-minus_k);
  const uint64_t cache = high64(cache_accessor<T>::get_cached_power(-minus_k));

  auto xi = static_cast<carrier_uint>((cache - (cache >> (sb + 2))) >> (64 - sb - 1 - beta));
  auto zi = static_cast<carrier_uint>((cache + (cache >> (sb + 1))) >> (64 - sb - 1 - beta));
  if (exponent < 2 || exponent > 3) // the left endpoint is not an integer
    ++xi;

  ret.significand = zi / 10;
  if (ret.significand * 10 >= xi) {
    ret.exponent = minus_k + 1 + remove_trailing_zeros(ret.significand);
    return ret;
  }

  ret.significand = (static_cast<carrier_uint>(cache >> (64 - sb - 2 - beta)) + 1) / 2;
  ret.exponent = minus_k;
  if (exponent == float_info<T>::shorter_interval_tie)
    ret.significand -= ret.significand % 2;
  else if (ret.significand < xi)
    ++ret.significand;
  return ret;
}

template <typename T> FMT_HD auto to_decimal(T x) noexcept -> decimal_fp<T> {
  using carrier_uint = typename float_info<T>::carrier_uint;
  constexpr int sb = num_significand_bits<T>();
  auto br = __builtin_bit_cast(carrier_uint, x);
  carrier_uint significand = br & ((static_cast<carrier_uint>(1) << sb) - 1);
  int exponent = static_cast<int>((br & exponent_mask<T>()) >> sb);

  if (exponent != 0) {
    exponent -= std::numeric_limits<T>::max_exponent - 1 + sb;
    if (significand == 0)
      return shorter_interval_case<T>(exponent);
    significand |= static_cast<carrier_uint>(1) << sb;
  } else {
    if (significand == 0)
      return {0, 0};
    exponent = std::numeric_limits<T>::min_exponent - sb - 1;
  }

  const bool include_endpoints = significand % 2 == 0;
  const int minus_k = floor_log10_pow2(exponent) - float_info<T>::kappa;
  const auto cache = cache_accessor<T>::get_cached_power(-minus_k);
  const int beta = exponent + floor_log2_pow10(-minus_k);
  const uint32_t deltai = static_cast<uint32_t>(high64(cache) >> (64 - 1 - beta));
  const carrier_uint two_fc = significand << 1;
  const auto z_mul = cache_accessor<T>::compute_mul((two_fc | 1) << beta, cache);

  decimal_fp<T> ret;
  ret.significand = divide_by_10_to_kappa_plus_1(z_mul.result);
  uint32_t r = static_cast<uint32_t>(z_mul.result - float_info<T>::big_divisor * ret.significand);

  if (r < deltai) {
    if (r == 0 && (z_mul.is_integer & !include_endpoints)) {
      --ret.significand;
      r = float_info<T>::big_divisor;
      goto small_divisor;
    }
  } else if (r > deltai) {
    goto small_divisor;
  } else {
    const auto x_mul = cache_accessor<T>::compute_mul_parity(two_fc - 1, cache, beta);
    if (!(x_mul.parity | (x_mul.is_integer & include_endpoints)))
      goto small_divisor;
  }

  ret.exponent = minus_k + float_info<T>::kappa + 1 + remove_trailing_zeros(ret.significand);
  return ret;

small_divisor:
  ret.significand *= 10;
  ret.exponent = minus_k + float_info<T>::kappa;

  uint32_t dist = r - (deltai / 2) + (float_info<T>::small_divisor / 2);
  const bool approx_y_parity = ((dist ^ (float_info<T>::small_divisor / 2)) & 1) != 0;

  const bool divisible = check_divisibility_and_divide_by_pow10<float_info<T>::kappa>(dist);
  ret.significand += dist;
  if (!divisible)
    return ret;

  const auto y_mul = cache_accessor<T>::compute_mul_parity(two_fc, cache, beta);
  if (y_mul.parity != approx_y_parity)
    --ret.significand;
  else if (y_mul.is_integer & (ret.significand % 2 != 0))
    --ret.significand;
  return ret;
}

FMT_HD inline uint64_t pow10_u64(int n) {
  uint64_t p = 1;
  for (int i = 0; i < n; i++) p *= 10;
  return p;
}

FMT_HD inline auto count_digits(uint64_t n) -> int {
  int count = 1;
  while (n >= 10) {
    n /= 10;
    ++count;
  }
  return count;
}

FMT_HD inline auto write_digits(char *buf, uint64_t n, int num_digits) -> char * {
  char *end = buf + num_digits;
  char *p = end;
  while (n >= 10) {
    *--p = '0' + static_cast<char>(n % 10);
    n /= 10;
  }
  *--p = '0' + static_cast<char>(n);
  return end;
}

// {fmt}'s rule for the shortest ("{}") form: fixed notation when the decimal
// exponent is in [-4, exp_upper), where exp_upper is 16 for double and 7 for
// float (min(16, digits10 + 1)); scientific otherwise. (std::format instead
// picks whichever is shorter: 1e+06 where {fmt} prints 1000000.)
template <typename T> constexpr auto exp_upper() -> int {
  return std::numeric_limits<T>::digits10 + 1 < 16 ? std::numeric_limits<T>::digits10 + 1 : 16;
}

// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
template <typename T> FMT_HD inline auto format_shortest(char *buf, T value) -> int {
  // No zero test here: to_decimal returns {0, 0} for a zero, which prints
  // "0" below. A test such as (bit_cast(value) << 1) == 0 is folded by clang
  // into value == 0.0, which under DAZ (-ffast-math) is true for a subnormal
  // too, so {} printed 5e-324 as "0" (#33).
  auto dec = to_decimal(value);
  auto significand = static_cast<uint64_t>(dec.significand);
  int sig_size = count_digits(significand);
  int exponent = dec.exponent + sig_size - 1;

  char *p = buf;

  if (exponent >= -4 && exponent < exp_upper<T>()) {
    if (exponent >= 0) {
      int int_digits = exponent + 1;
      if (int_digits >= sig_size) {
        write_digits(p, significand, sig_size);
        p += sig_size;
        for (int i = 0; i < int_digits - sig_size; i++)
          *p++ = '0';
      } else {
        write_digits(p, significand, sig_size);
        for (int i = sig_size - 1; i >= int_digits; i--)
          p[i + 1] = p[i];
        p[int_digits] = '.';
        p += sig_size + 1;
      }
    } else {
      *p++ = '0';
      *p++ = '.';
      int leading_zeros = -(exponent + 1);
      for (int i = 0; i < leading_zeros; i++)
        *p++ = '0';
      write_digits(p, significand, sig_size);
      p += sig_size;
    }
  } else {
    write_digits(p, significand, sig_size);
    if (sig_size > 1) {
      for (int i = sig_size; i >= 2; i--)
        p[i] = p[i - 1];
      p[1] = '.';
      p += sig_size + 1;
    } else {
      p += 1;
    }
    *p++ = 'e';
    int abs_exp = exponent < 0 ? -exponent : exponent;
    *p++ = exponent < 0 ? '-' : '+';
    if (abs_exp >= 100) {
      *p++ = '0' + static_cast<char>(abs_exp / 100);
      abs_exp %= 100;
    }
    *p++ = '0' + static_cast<char>(abs_exp / 10);
    *p++ = '0' + static_cast<char>(abs_exp % 10);
  }
  return static_cast<int>(p - buf);
}
// ── end: written this way for GPU register pressure ───────────────────────

} // namespace dragonbox
#ifdef _OPENMP
#pragma omp end declare target
#endif
// ============================================================
// fixed_string — compile-time string usable as NTTP
// ============================================================

template <size_t N> struct fixed_string {
  char data[N]{};

  constexpr fixed_string() = default;
  constexpr fixed_string(const char (&s)[N]) {
    for (size_t i = 0; i < N; i++) data[i] = s[i];
  }

  constexpr char operator[](size_t i) const { return data[i]; }
};

template <size_t N> fixed_string(const char (&)[N]) -> fixed_string<N>;

// Length without the terminator.
template <size_t N> consteval size_t flen(const fixed_string<N> &) { return N - 1; }

// ============================================================
// placeholder_info — describes the first placeholder found
// ============================================================

struct placeholder_info {
  size_t open = 0;     // index of '{'
  size_t close = 0;    // index of '}'
  size_t spec_beg = 0; // index after ':' (or close if no spec)
  bool has_spec = false;
  int index = -1; // -1 = auto ({}), >=0 = positional ({N})
};

// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
// find_placeholder's result, used like std::optional (if (ph), ph->...).
// Not std::optional itself: libstdc++'s accessors assert through a
// host-only function (__glibcxx_assert_fail), which clang-CUDA rejects in
// device code.
struct found_placeholder {
  placeholder_info info; // default when !found
  bool found = false;
  constexpr explicit operator bool() const { return found; }
  constexpr const placeholder_info *operator->() const { return &info; }
};
// ── end: written this way for GPU register pressure ───────────────────────

// ============================================================
// Literal segment: unescape {{ → {, }} → } (and optionally % → %%)
// ============================================================

// Literal text of Fmt[Begin, End): "{{" → "{", "}}" → "}", and for a printf
// format string "%" → "%%". out == nullptr only measures it.
template <fixed_string Fmt, size_t Begin, size_t End, bool EscapePercent = true>
consteval size_t walk_literal(char *out, size_t pos = 0) {
  auto put = [&](char c) { if (out) out[pos] = c; pos++; };
  for (size_t i = Begin; i < End; i++) {
    char c = Fmt[i];
    if ((c == '{' || c == '}') && i + 1 < End && Fmt[i + 1] == c) i++;
    else if (EscapePercent && c == '%') put('%');
    put(c);
  }
  return pos;
}

// std::complex the buffer path prints itself, as {fmt}'s <fmt/std.h>. The
// specifiers path prints it through a formatter (end of this header).
template <typename T> inline constexpr bool is_complex = false;
#if FFMT_BUFFER_PATH
template <typename T>
  requires std::same_as<T, float> || std::same_as<T, double>
inline constexpr bool is_complex<std::complex<T>> = true;
#endif

// char* and const char* (printed as a string, unless {:p}).
template <typename T>
concept c_string = std::same_as<T, char *> || std::same_as<T, const char *>;

// Types ffmt prints itself, as {fmt}: not the wide characters nor a pointer
// to data. No long double either: the specifiers path would narrow it and
// the buffer path has no code for it.
template <typename T>
concept sycl_printable =
    (std::integral<T> && !std::same_as<T, wchar_t> && !std::same_as<T, char8_t> &&
     !std::same_as<T, char16_t> && !std::same_as<T, char32_t>) ||
    std::same_as<T, float> || std::same_as<T, double> || c_string<T> ||
    (std::is_pointer_v<T> && std::is_void_v<std::remove_pointer_t<T>>) ||
    std::is_null_pointer_v<T> || is_complex<T>;

} // namespace detail

// ============================================================
// Customization point: formatter<T>
// Users specialize ffmt::formatter<T> to teach the
// library how to print a custom type. The specialization must
// expose a static `format(T)` returning a `formatted<Fmt, ...>`
// where Fmt is a compile-time format string and the values
// reduce, after recursive expansion, to sycl_printable types.
// ============================================================

template <detail::fixed_string Fmt, typename... Args>
struct formatted {
  static constexpr auto format_string = Fmt;
  std::tuple<Args...> values;
};

template <typename T> struct formatter; // primary, intentionally undefined

template <typename T>
concept has_formatter = requires(T v) {
  { formatter<std::decay_t<T>>::format(v) };
};

template <typename T>
concept sycl_formattable = detail::sycl_printable<T> || has_formatter<T>;

namespace detail {

// ============================================================
// Format spec parsing and printf format string generation
// ============================================================

constexpr bool is_type_char(char c) {
  return c == 'd' || c == 'x' || c == 'X' || c == 'o' || c == 'b' || c == 'B' || c == 'f' ||
         c == 'F' || c == 'e' || c == 'E' || c == 'g' || c == 'G' || c == 'a' || c == 'A' ||
         c == 'c' || c == 's' || c == 'p';
}

constexpr bool is_align_char(char c) { return c == '<' || c == '>' || c == '^'; }

// ── UTF-8 display width, as {fmt} computes it ───────────────────────────
// Code points of display width 2: Unicode East_Asian_Width W/F plus emoji,
// copied from {fmt}'s wide_cp_data so padding and string precision match.
struct wide_cp_range { uint32_t first, last; };

// Not constexpr: C++20 forbids static variables in constexpr functions.
FMT_HD inline int display_width_of(uint32_t cp) {
  // Function-local, not at namespace scope: nvcc lets device code index a
  // namespace-scope constexpr array only in a constant expression (#64).
  static FFMT_TABLE_AS constexpr wide_cp_range wide_cp_ranges[] = {
      {0x1100, 0x115f}, {0x231a, 0x231b}, {0x2329, 0x232a}, {0x23e9, 0x23ec}, {0x23f0, 0x23f0},
      {0x23f3, 0x23f3}, {0x25fd, 0x25fe}, {0x2614, 0x2615}, {0x2630, 0x2637}, {0x2648, 0x2653},
      {0x267f, 0x267f}, {0x268a, 0x268f}, {0x2693, 0x2693}, {0x26a1, 0x26a1}, {0x26aa, 0x26ab},
      {0x26bd, 0x26be}, {0x26c4, 0x26c5}, {0x26ce, 0x26ce}, {0x26d4, 0x26d4}, {0x26ea, 0x26ea},
      {0x26f2, 0x26f3}, {0x26f5, 0x26f5}, {0x26fa, 0x26fa}, {0x26fd, 0x26fd}, {0x2705, 0x2705},
      {0x270a, 0x270b}, {0x2728, 0x2728}, {0x274c, 0x274c}, {0x274e, 0x274e}, {0x2753, 0x2755},
      {0x2757, 0x2757}, {0x2795, 0x2797}, {0x27b0, 0x27b0}, {0x27bf, 0x27bf}, {0x2b1b, 0x2b1c},
      {0x2b50, 0x2b50}, {0x2b55, 0x2b55}, {0x2e80, 0x2e99}, {0x2e9b, 0x2ef3}, {0x2f00, 0x2fd5},
      {0x2ff0, 0x303e}, {0x3041, 0x3096}, {0x3099, 0x30ff}, {0x3105, 0x312f}, {0x3131, 0x318e},
      {0x3190, 0x31e5}, {0x31ef, 0x321e}, {0x3220, 0x3247}, {0x3250, 0xa48c}, {0xa490, 0xa4c6},
      {0xa960, 0xa97c}, {0xac00, 0xd7a3}, {0xf900, 0xfaff}, {0xfe10, 0xfe19}, {0xfe30, 0xfe52},
      {0xfe54, 0xfe66}, {0xfe68, 0xfe6b}, {0xff01, 0xff60}, {0xffe0, 0xffe6}, {0x16fe0, 0x16fe4},
      {0x16ff0, 0x16ff1}, {0x17000, 0x187f7}, {0x18800, 0x18cd5}, {0x18cff, 0x18d08},
      {0x1aff0, 0x1aff3}, {0x1aff5, 0x1affb}, {0x1affd, 0x1affe}, {0x1b000, 0x1b122},
      {0x1b132, 0x1b132}, {0x1b150, 0x1b152}, {0x1b155, 0x1b155}, {0x1b164, 0x1b167},
      {0x1b170, 0x1b2fb}, {0x1d300, 0x1d356}, {0x1d360, 0x1d376}, {0x1f004, 0x1f004},
      {0x1f0cf, 0x1f0cf}, {0x1f18e, 0x1f18e}, {0x1f191, 0x1f19a}, {0x1f200, 0x1f202},
      {0x1f210, 0x1f23b}, {0x1f240, 0x1f248}, {0x1f250, 0x1f251}, {0x1f260, 0x1f265},
      {0x1f300, 0x1f64f}, {0x1f680, 0x1f6c5}, {0x1f6cc, 0x1f6cc}, {0x1f6d0, 0x1f6d2},
      {0x1f6d5, 0x1f6d7}, {0x1f6dc, 0x1f6df}, {0x1f6eb, 0x1f6ec}, {0x1f6f4, 0x1f6fc},
      {0x1f7e0, 0x1f7eb}, {0x1f7f0, 0x1f7f0}, {0x1f900, 0x1f9ff}, {0x1fa70, 0x1fa7c},
      {0x1fa80, 0x1fa89}, {0x1fa8f, 0x1fac6}, {0x1face, 0x1fadc}, {0x1fadf, 0x1fae9},
      {0x1faf0, 0x1faf8}, {0x20000, 0x2fffd}, {0x30000, 0x3fffd},
  };
  if (cp < 0x1100) return 1;
  int lo = 0, hi = static_cast<int>(sizeof(wide_cp_ranges) / sizeof(wide_cp_ranges[0]));
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (cp < wide_cp_ranges[mid].first) hi = mid;
    else if (cp > wide_cp_ranges[mid].last) lo = mid + 1;
    else return 2;
  }
  return 1;
}

inline constexpr uint32_t invalid_code_point = ~uint32_t(0);

// Decode the multi-byte UTF-8 sequence at s (lead byte >= 0x80; callers
// handle ASCII) into cp and return its byte length. Never reads past a NUL.
// An invalid sequence (bad lead or tail byte, overlong, surrogate,
// > U+10FFFF) is one byte with cp = invalid_code_point, which {fmt} also
// counts as width 1. No lookup tables: on GPUs a runtime-indexed local
// array can land in local memory.
FMT_HD constexpr int utf8_decode(const char *s, uint32_t &cp) {
  auto b = [s](int k) { return static_cast<unsigned char>(s[k]); };
  unsigned char c = b(0);
  int n = (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
  cp = invalid_code_point;
  if (n == 0) return 1;
  uint32_t v = c & (0x7f >> n);
  for (int k = 1; k < n; k++) {
    if ((b(k) & 0xC0) != 0x80) return 1;
    v = (v << 6) | (b(k) & 0x3f);
  }
  uint32_t min = n == 2 ? 0x80 : n == 3 ? 0x800 : 0x10000; // shortest form
  if (v < min || (v >> 11) == 0x1b || v > 0x10FFFF) return 1;
  cp = v;
  return n;
}

// Consteval-only abort. Calling a non-constexpr function inside a consteval
// context makes the evaluation fail with a diagnostic citing the function
// name — which we use as the error message. Equivalent in info content to
// the old `throw "literal"` pattern (all our messages were static strings
// anyway) but doesn't require -fcxx-exceptions — matters under e.g.
// -fopenmp-targets=spir64 which disables exceptions on the device side.
// Defined (empty) because parse_spec also runs on the device, where the calls
// are reached only on validated strings, i.e. never; FMT_HD for clang-CUDA,
// which rejects references to host functions from device code.
namespace consteval_error {
FMT_HD inline void format_argument_index_out_of_range() {}
FMT_HD inline void dynamic_width_argument_index_out_of_range() {}
FMT_HD inline void dynamic_precision_argument_index_out_of_range() {}
FMT_HD inline void format_spec_type_incompatible_with_argument_type() {}
FMT_HD inline void invalid_format_spec() {}
FMT_HD inline void invalid_placeholder() {}
FMT_HD inline void unmatched_closing_brace() {}
FMT_HD inline void cannot_mix_automatic_and_manual_indexing() {}
FMT_HD inline void width_or_precision_above_32767() {}
FMT_HD inline void dynamic_width_or_precision_must_be_an_integer() {}
}

// Fill: one UTF-8 code point (1-4 bytes), as in {fmt}'s "{:─^9}".
struct fill_char {
  char data[4] = {' '};
  uint8_t size = 1;
  // Constant indices only: a byte read or written at a run-time index keeps
  // the whole spec in memory, which AMDGPU then moves to local memory
  // (18 KiB per work-group).
  constexpr char at(int k) const { return k == 0 ? data[0] : k == 1 ? data[1] : k == 2 ? data[2] : data[3]; }
};

// Parsed format spec: [[fill]align][sign][#][0][width][.precision][type]
struct format_spec {
  fill_char fill{}; // only set together with align
  char align = '\0';
  char sign = '\0';
  char type = '\0';
  bool alt = false;
  bool zero_pad = false;
  uint16_t width = 0;
  int16_t precision = -1;
  int8_t width_arg = -1; // >=0: dynamic width from arg N, -1: static
  int8_t prec_arg = -1;  // >=0: dynamic precision from arg N, -1: static
  uint8_t dyn_count = 0; // number of auto-indexed dynamic args consumed

  constexpr char align_or(char def = '>') const { return align ? align : def; }
};

// Parse a dynamic width/precision reference ({} or {N}) at data[i] == '{' and
// advance i past its '}'. auto_idx >= 0 inside an automatically indexed
// placeholder ({} consumes it) and -1 inside a manual one; mixing the two is
// an error, as is anything else between the braces. Like parse_spec, also
// runs on the device for already-validated strings, where errors cannot fire.
constexpr int parse_dynamic_arg(const char *data, size_t len, size_t &i, int &auto_idx) {
  int idx = -1;
  for (i++; i < len && data[i] >= '0' && data[i] <= '9'; i++)
    idx = (idx < 0 ? 0 : idx * 10) + (data[i] - '0');
  if (i >= len || data[i] != '}') consteval_error::invalid_format_spec();
  i++;
  if ((idx < 0) != (auto_idx >= 0)) consteval_error::cannot_mix_automatic_and_manual_indexing();
  return idx < 0 ? auto_idx++ : idx;
}

// ============================================================
// Placeholder + spec parsing
// ============================================================
// Used at compile time by both paths (validate_format, print_string, the
// specifiers walkers). The buffer path also runs find_placeholder and
// parse_spec on the device: format_rt parses the format string at run time.

// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
// Find the first {} or {:spec} or {N} or {N:spec} placeholder in s[from..len).
constexpr found_placeholder find_placeholder(const char *s, int len, int from) {
  int i = from;
  while (i < len) {
    if (s[i] == '{') {
      if (i + 1 < len && s[i + 1] == '{') { i += 2; continue; }
      int j = i + 1;
      int index = -1;
      if (j < len && s[j] >= '0' && s[j] <= '9') {
        index = 0;
        while (j < len && s[j] >= '0' && s[j] <= '9') {
          index = index * 10 + (s[j] - '0');
          j++;
        }
      }
      bool has_spec = false;
      int spec_beg = j;
      if (j < len && s[j] == ':') {
        has_spec = true;
        spec_beg = j + 1;
        j++;
        int depth = 0;
        while (j < len) {
          if (s[j] == '{') depth++;
          else if (s[j] == '}') { if (depth == 0) break; depth--; }
          j++;
        }
      }
      int close = j;
      if (!has_spec) spec_beg = close;
      return {placeholder_info{static_cast<size_t>(i), static_cast<size_t>(close),
                               static_cast<size_t>(spec_beg), has_spec, index},
              true};
    } else if (s[i] == '}') {
      if (i + 1 < len && s[i + 1] == '}') { i += 2; continue; }
      i++;
    } else {
      i++;
    }
  }
  return {};
}
// ── end: written this way for GPU register pressure ───────────────────────

// Parse data[begin, end). Validation runs it at compile time, so a malformed
// spec fails the build like it does with {fmt}; the buffer path runs it again
// on the device, on validated strings, where no error can fire.
constexpr format_spec parse_spec(const char *data, int begin, int end,
                                    int dyn_auto_start = -1) {
  format_spec s{};
  size_t i = static_cast<size_t>(begin);
  size_t e = static_cast<size_t>(end);
  int dyn_auto = dyn_auto_start;
  auto number = [&] { // width or precision digits
    int n = 0;
    for (; i < e && data[i] >= '0' && data[i] <= '9'; i++) {
      n = n * 10 + (data[i] - '0');
      if (n > 0x7fff) consteval_error::width_or_precision_above_32767();
    }
    return n;
  };

  // Nothing else in a spec is non-ASCII, so a non-ASCII byte here must start
  // a valid UTF-8 fill.
  size_t n = i < e ? 1 : 0;
  if (n && static_cast<unsigned char>(data[i]) >= 0x80) {
    uint32_t cp = 0;
    n = static_cast<size_t>(utf8_decode(data + i, cp));
    if (cp == invalid_code_point) consteval_error::invalid_format_spec();
  }
  if (n && i + n < e && is_align_char(data[i + n])) {
    if (data[i] == '{' || data[i] == '}')
      consteval_error::invalid_format_spec();
    for (size_t k = 0; k < 4; k++) s.fill.data[k] = k < n ? data[i + k] : '\0'; // see fill_char
    s.fill.size = static_cast<uint8_t>(n);
    s.align = data[i + n]; i += n + 1;
  } else if (i < e && is_align_char(data[i])) {
    s.align = data[i]; i++;
  }
  if (i < e && (data[i] == '+' || data[i] == '-' || data[i] == ' ')) {
    s.sign = data[i]; i++;
  }
  if (i < e && data[i] == '#') { s.alt = true; i++; }
  if (i < e && data[i] == '0') { s.zero_pad = true; i++; }
  if (i < e && data[i] == '{') s.width_arg = static_cast<int8_t>(parse_dynamic_arg(data, e, i, dyn_auto));
  else s.width = static_cast<uint16_t>(number());
  if (i < e && data[i] == '.') {
    i++;
    if (i < e && data[i] == '{') s.prec_arg = static_cast<int8_t>(parse_dynamic_arg(data, e, i, dyn_auto));
    else s.precision = static_cast<int16_t>(number());
  }
  if (i < e && is_type_char(data[i])) s.type = data[i++];
  if (i != e) consteval_error::invalid_format_spec();
  s.dyn_count = static_cast<uint8_t>(dyn_auto_start >= 0 ? dyn_auto - dyn_auto_start : 0);
  return s;
}

// The printf conversion for a spec without a type ('\0'), from the argument
// type: 'u' for unsigned, 'g' for floats (write_float_rt prints the shortest
// form itself when there is neither a type nor a precision).
template <typename U> constexpr char effective_type(char spec_type) {
  if (spec_type != '\0') return spec_type;
  if constexpr (std::same_as<U, bool> || c_string<U>) return 's';
  else if constexpr (std::same_as<U, char>) return 'c';
  else if constexpr (std::floating_point<U>) return 'g';
  else if constexpr (std::signed_integral<U>) return 'd';
  else if constexpr (std::unsigned_integral<U>) return 'u';
  else return 'p';
}

// Can the output hold a '%'? (A custom formatter's string may.)
template <typename T> consteval bool type_can_produce_pct() {
  using U = std::decay_t<T>;
  return std::same_as<U, char> || c_string<U> || !sycl_printable<U>;
}

constexpr bool one_of(char c, const char *set) {
  for (; *set; set++)
    if (*set == c) return true;
  return false;
}

// Spec/argument compatibility, following {fmt}'s compile-time checks.
// Presentation types:
//   integer: d b B o x X c    bool: d b B o x X s    char: d b B o x X c
//   float:   a A e E f F g G  char*: s p             other pointer: p
// A sign only on signed integers (not char) and floats — std::format also
// allows unsigned; '#' and '0' only on arithmetic types (a char needs an
// integer presentation); a precision only on floats and strings.
template <typename T>
consteval bool spec_compatible_with_arg(const format_spec &spec) {
  using U = std::decay_t<T>;
  if constexpr (is_complex<U>) return spec_compatible_with_arg<typename U::value_type>(spec);
  constexpr bool is_char = std::same_as<U, char>;
  char t = spec.type;
  bool numeric = std::is_arithmetic_v<U> && !(is_char && (t == '\0' || t == 'c'));
  if (spec.sign && !(std::floating_point<U> || (std::signed_integral<U> && !is_char)))
    return false;
  if ((spec.alt || spec.zero_pad) && !numeric) return false;
  if ((spec.precision >= 0 || spec.prec_arg >= 0) && !(std::floating_point<U> || c_string<U>))
    return false;
  if constexpr (!sycl_printable<U>) // custom formatter: only "{}" / "{:}"
    return !spec.align && !spec.width && spec.width_arg < 0 && !t;
  return !t || one_of(t, c_string<U>              ? "sp"
                         : std::is_pointer_v<U> || std::is_null_pointer_v<U> ? "p"
                         : std::same_as<U, bool>    ? "dbBoxXs"
                         : std::integral<U>         ? "dbBoxXc"
                                                    : "aAeEfFgG");
}

// {fmt}'s compile-time checks over a whole format string, for both paths:
// brace structure, argument ids, no mixing of automatic and manual indexing,
// spec syntax (parse_spec) and spec/argument compatibility.
template <typename... Args>
consteval void validate_format(const char *s, int len) {
  constexpr int n_args = static_cast<int>(sizeof...(Args));
  int auto_idx = 0;
  bool automatic = false, manual = false;
  for (int i = 0; i < len; i++) {
    if (s[i] != '{' && s[i] != '}') continue;
    if (i + 1 < len && s[i + 1] == s[i]) { i++; continue; } // "{{" or "}}"
    if (s[i] == '}') consteval_error::unmatched_closing_brace();
    auto ph = find_placeholder(s, len, i).info; // s[i] is an unescaped '{'
    int close = static_cast<int>(ph.close);
    if (close >= len || s[close] != '}') consteval_error::invalid_placeholder();
    (ph.index < 0 ? automatic : manual) = true;
    int arg = ph.index < 0 ? auto_idx++ : ph.index;
    format_spec spec = parse_spec(s, static_cast<int>(ph.spec_beg), close,
                                     ph.index < 0 ? auto_idx : -1);
    if (ph.index < 0) auto_idx += spec.dyn_count;
    if (automatic && manual) consteval_error::cannot_mix_automatic_and_manual_indexing();
    if (arg >= n_args) consteval_error::format_argument_index_out_of_range();
    if (spec.width_arg >= n_args) consteval_error::dynamic_width_argument_index_out_of_range();
    if (spec.prec_arg >= n_args) consteval_error::dynamic_precision_argument_index_out_of_range();
    int j = 0;
    bool ok = true, dyn_ok = true;
    ((ok = ok && (j != arg || spec_compatible_with_arg<Args>(spec)),
      dyn_ok = dyn_ok && ((j != spec.width_arg && j != spec.prec_arg) ||
                          std::integral<std::decay_t<Args>>),
      j++), ...);
    if (!ok) consteval_error::format_spec_type_incompatible_with_argument_type();
    if (!dyn_ok) consteval_error::dynamic_width_or_precision_must_be_an_integer();
    i = close;
  }
}

#if FFMT_BUFFER_PATH
// ============================================================
// print_string — consteval-validated format string for the buffer path
// ============================================================

// print_string — consteval-validated format string for print("...", args...)
// syntax. Only a pointer to the literal: format_rt parses it again at run
// time, as {fmt} does. A pre-parsed copy would sit in local memory (stack)
// on every call, ~600 bytes on NVPTX.
// Whether any placeholder of a format string has a spec.
consteval bool any_spec(const char *fmt, int fmt_len) {
  int pos = 0;
  while (auto ph = find_placeholder(fmt, fmt_len, pos)) {
    if (ph->has_spec && ph->close > ph->spec_beg) return true;
    pos = static_cast<int>(ph->close) + 1;
  }
  return false;
}

// What format_rt needs for a format string: 0 no spec, 1 specs, 2 specs and
// a float argument with a precision or an f, e or g type. Only 2 brings
// exact_decimal along, the largest array in private memory: run-time spec
// parsing cannot tell {:+} from {:.3f}, so this is decided here.
template <typename... Args> consteval int spec_level(const char *s, int len) {
  if (!any_spec(s, len)) return 0;
  int pos = 0, auto_idx = 0;
  bool exact = false;
  while (auto ph = find_placeholder(s, len, pos)) {
    int arg = ph->index >= 0 ? ph->index : auto_idx++;
    format_spec spec = parse_spec(s, static_cast<int>(ph->spec_beg), static_cast<int>(ph->close),
                                  ph->index < 0 ? auto_idx : -1);
    if (ph->index < 0) auto_idx += spec.dyn_count;
    bool digits = spec.precision >= 0 || spec.prec_arg >= 0 || one_of(spec.type, "fFeEgG");
    int j = 0;
    ((exact = exact || (digits && j == arg && (std::floating_point<Args> || is_complex<Args>)),
      j++), ...);
    pos = static_cast<int>(ph->close) + 1;
  }
  return exact ? 2 : 1;
}

template <sycl_formattable... Args>
struct print_string {
  const char *str;
  int len;
  bool needs_pct_escape = false;
  signed char specs = 0; // spec_level, see the buffer path's print/println; a byte keeps
                         // this struct, which can sit in private memory, at 16 B

  template <size_t N>
  consteval print_string(const char (&s)[N]) : str(s), len(static_cast<int>(N - 1)) {
    validate_format<Args...>(s, len);
    specs = spec_level<Args...>(s, len);
    needs_pct_escape = (type_can_produce_pct<Args>() || ...);
    for (int i = 0; i < len && !needs_pct_escape; i++)
      needs_pct_escape = s[i] == '%';
  }
};
#endif // FFMT_BUFFER_PATH

// ============================================================
// Output buffer of the buffer path
// ============================================================

#ifndef FFMT_BUFFER_SIZE
#define FFMT_BUFFER_SIZE 128
#endif

// 1: string width/precision count display columns like {fmt} (UTF-8 decode
// plus an ~800 B wide-character table, emitted whenever a string arg has a
// spec). 0: count bytes, like printf; no decoder or table in the binary.
// Mirrors {fmt}'s FMT_UNICODE. Fills are UTF-8-aware either way.
#ifndef FFMT_UNICODE
#define FFMT_UNICODE 1
#endif

// Output of one print on the buffer path. A print uses cap bytes, its '\0'
// included, as snprintf: the writers stop at cap, and end_line cuts the
// line to cap - 1 bytes. The 32 bytes past cap only let dragonbox write
// directly into data[len] (len is clamped to cap afterwards).
struct fmt_buf {
  static constexpr int cap = FFMT_BUFFER_SIZE;
  static_assert(cap >= 3, "FFMT_BUFFER_SIZE: a cut println needs '~', '\\n' and '\\0'");
  char data[cap + 32]{};
  int len = 0;
  FMT_HD void push(char c) {
    if (len < cap)
      data[len++] = c;
  }
  FMT_HD void push_n(char c, int n) {
    for (int i = 0; i < n && len < cap; i++)
      data[len++] = c;
  }
  // Up to the cap byte, as the other writers: reaching it is how end_line
  // tells a cut, and it drops a split code point.
  FMT_HD void push_n(const fill_char &f, int n) {
    for (int i = 0; i < n && len < cap; i++)
      for (int k = 0; k < f.size && len < cap; k++) data[len++] = f.at(k);
  }
  FMT_HD void push_data(const char *s, int n) {
    for (int i = 0; i < n && len < cap; i++)
      data[len++] = s[i];
  }
  FMT_HD void push_str(const char *s) {
    while (*s)
      push(*s++);
  }
};

// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
// Write an unsigned integer in any base into raw (data, len, cap) right-to-left.
// Digits that would land at or past `cap` are dropped (the low-order ones,
// matching push()'s silent truncation) — never written out of bounds.
template <int Base, bool Upper = false, typename U>
  requires (Base == 2 || Base == 8 || Base == 10 || Base == 16)
FMT_HD inline void write_uint_raw(char *data, int &len, int cap, U val) {
  if (val == 0) { if (len < cap) data[len++] = '0'; return; }
  int n = 0;
  for (U t = val; t > 0; t /= U(Base)) n++;
  int pos = len + n - 1;
  while (val > 0) {
    int d = static_cast<int>(val % U(Base));
    if (pos < cap) data[pos] = Upper ? "0123456789ABCDEF"[d] : "0123456789abcdef"[d];
    pos--;
    val /= U(Base);
  }
  len += n;
  if (len > cap) len = cap;
}

template <int Base, bool Upper = false, typename U>
FMT_HD inline void write_uint_direct(fmt_buf &buf, U val) {
  write_uint_raw<Base, Upper>(buf.data, buf.len, fmt_buf::cap, val);
}
// ── end: written this way for GPU register pressure ───────────────────────

// Hex digit helper
FMT_HD inline char hex_digit(int d, bool upper) {
  if (d < 10)
    return static_cast<char>('0' + d);
  return static_cast<char>((upper ? 'A' : 'a') + d - 10);
}

// float → double through the bits. A real conversion is an FP operation, and
// under DAZ (-ffast-math on x86, icpx's default) it flushes subnormals to 0.
FMT_HD inline double widen_exact(double d) { return d; }
FMT_HD inline double widen_exact(float f) {
  uint32_t b = __builtin_bit_cast(uint32_t, f);
  if ((b & 0x7F800000u) != 0 || (b & 0x7FFFFFu) == 0) return static_cast<double>(f);
  double d = static_cast<double>(b & 0x7FFFFFu) * 0x1p-149; // subnormal: m·2^-149
  return (b >> 31) ? -d : d;
}

// Cast an arg to the type its printf conversion expects.
template <char Type, bool Wide, typename T> FMT_HD inline auto printf_cast(T arg) {
  if constexpr (std::same_as<T, bool> && Type == 's')
    return arg ? "true" : "false";
  else if constexpr (std::is_null_pointer_v<T>) // printf takes a pointer
    return static_cast<const void *>(arg);
  else if constexpr (std::is_pointer_v<T> && Type == 's') // a C string
    return arg ? arg : "(null)"; // as the buffer path: printf never sees a null %s
  else if constexpr (Type == 'c')
    return static_cast<char>(arg);
  else if constexpr (Type == 'd')
    return static_cast<std::conditional_t<Wide, long long, int>>(arg);
  else if constexpr (Type == 'u' || Type == 'x' || Type == 'X' || Type == 'o')
    return static_cast<std::conditional_t<Wide, unsigned long long, unsigned>>(arg);
  else if constexpr (one_of(Type, "fFeEgGaA"))
    return widen_exact(arg); // not static_cast: DAZ would flush float subnormals
  else
    return arg;
}

#if !FFMT_BUFFER_PATH
namespace specifiers_path {

// A printf conversion built at compile time.
struct printf_fmt_buf {
  char data[32]{};
  size_t len = 0;

  constexpr void push(char c) { data[len++] = c; }
  constexpr void push_int(int val) {
    char tmp[10]{};
    int n = 0;
    do { tmp[n++] = static_cast<char>('0' + val % 10); val /= 10; } while (val > 0);
    while (n > 0) push(tmp[--n]);
  }
};

// %[flags][width][.precision][ll]type
template <format_spec Spec, char Type, bool Wide, typename U>
consteval printf_fmt_buf build_printf_fmt() {
  printf_fmt_buf buf;
  constexpr bool pointer_as_hex = Type == 'p' && Spec.width == 0 && !Spec.align;
  // Unlike %#x, {fmt} keeps the prefix for zero. Restrict this to unsigned
  // unwidth output: signed values need a sign, and field widths include it.
  constexpr bool explicit_hex_prefix =
      Spec.alt && (Type == 'x' || Type == 'X') && !std::signed_integral<U>;
  if (pointer_as_hex || explicit_hex_prefix) { buf.push('0'); buf.push(pointer_as_hex ? 'x' : Type); }
  buf.push('%');
  if (Spec.align == '<' || (!Spec.align && (Type == 'c' || Type == 's'))) buf.push('-');
  if (Spec.sign == '+' || Spec.sign == ' ') buf.push(Spec.sign);
  if (Spec.alt && !explicit_hex_prefix) buf.push('#');
  if (Spec.zero_pad && !Spec.align) buf.push('0'); // ignored once an alignment is given
  if (Spec.width > 0) buf.push_int(Spec.width);
  if (Spec.precision >= 0) { buf.push('.'); buf.push_int(Spec.precision); }
  if (Wide && (Type == 'd' || Type == 'u' || Type == 'x' || Type == 'X' || Type == 'o' || pointer_as_hex))
    { buf.push('l'); buf.push('l'); }
  buf.push(pointer_as_hex ? 'x' : Type);
  return buf;
}

// Default floats ("{}"): printf prints the shortest digits D (P digits,
// decimal exponent X) through one of a few formats of constant precision,
// picked at run time; a computed string or a runtime precision (%.*g) does
// not work on Intel GPUs. Each scheme lists its formats; args() runs
// Dragonbox once, sets choice to the index of the format that prints D, and
// returns the printf arguments, of the same types for every choice.
struct shortest_format {
  char type;
  int precision;
  const char *suffix = ""; // printed after the conversion
  int suffix_width = 0;    // what the suffix prints, taken off the field width
  bool alt = false;        // '#' on the conversion
  // Split: the conversion prints a mantissa, the suffix a digit, then
  // "%+.2d" prints X ({fmt}'s exponent). lead: under '<' and a width, what
  // prints before X, whose conversion then takes the padding.
  bool split = false;
  int lead = 0;
};

FMT_HD inline double pow10_double(int n) { // exact up to 10^22
  double r = 1, b = 10;
  for (; n; n >>= 1, b *= b)
    if (n & 1) r *= b;
  return r;
}

// What Dragonbox finds for a float: P and X of its shortest digits D.
// Infinity and NaN get p = 1, x = 0, which each scheme prints through %g.
template <typename T> struct shortest_digits {
  bool finite, negative, subnormal;
  bool pow2; // normal, significand bits 0: the rounding interval is narrower below
  int p, x;
  uint64_t significand; // D = significand * 10^(x - p + 1)

  FMT_HD static shortest_digits of(T value) {
    using bits_type = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
    constexpr bits_type sign_bit = bits_type(1) << (sizeof(T) * 8 - 1);
    constexpr bits_type exponent_mask = dragonbox::exponent_mask<T>();
    bits_type bits = __builtin_bit_cast(bits_type, value);
    bits_type magnitude = bits & ~sign_bit;
    if ((bits & exponent_mask) == exponent_mask) return {false, false, false, false, 1, 0, 0};
    auto dec = dragonbox::to_decimal(__builtin_bit_cast(T, magnitude));
    int p = dragonbox::count_digits(dec.significand);
    bool normal = (bits & exponent_mask) != 0;
    return {true, bits != magnitude, !normal && magnitude != 0,
            normal && (magnitude & ~exponent_mask) == 0, p, dec.exponent + p - 1,
            dec.significand};
  }
  // D' = S * 10^k: a double far closer to D than a float is, so %.9g of it
  // prints D for any P <= 9, wherever the float lies in its interval.
  FMT_HD double rebuilt() const {
    int k = x - p + 1;
    double m = static_cast<double>(significand);
    m = k < 0 ? m / pow10_double(-k) : m * pow10_double(k);
    return negative ? -m : m;
  }
};

// A double power of two with P = 16, scientific in {fmt}: %.16g picks the
// 16-digit decimal nearest x, which can lie below x, outside the narrower
// half of the interval (2^-1017: ...044 for ...045); 46 doubles do. No
// double prints D through %.16g, so the split prints the first 15 digits
// D / 10^(X+1) through %#.15g (exact operands; %# keeps a 15th digit 0),
// the 16th through %.0d, then X. A subnormal with P <= 15 takes the same
// suffix, a 0 digit, and %.15g (fewer bits: %.15g of it is not D). The
// other formats take those ints through "%.0d" of 0, which prints nothing.
// A width needs the exponent's length: 2 or 3 digits are two formats, or,
// under '<', where X takes the padding, the sign.
template <format_spec Spec> struct double_split {
  static constexpr bool left = Spec.align == '<' && Spec.width > 0;
  static constexpr int sign = Spec.sign == '+' || Spec.sign == ' ';
  // m, digit, 'e'; X "+dd" or "+ddd"; under '<', the sign instead
  static constexpr shortest_format pow2[] = {
      {'g', 15, "%.0de", 5, true, true, sign + 18}, {'g', 15, "%.0de", 6, true, true, 19}};
  static constexpr int count = Spec.width > 0 ? 2 : 1;
  FMT_HD static int pick(const shortest_digits<double> &d) {
    return count == 1 ? 0 : left ? d.negative : d.x <= -100 || d.x >= 100;
  }
  FMT_HD static bool applies(const shortest_digits<double> &d) {
    return d.pow2 && d.p == 16 && (d.x < -4 || d.x >= 16);
  }
  FMT_HD static auto args(const shortest_digits<double> &d) {
    double m = static_cast<double>(d.significand / 10) / pow10_double(14);
    return std::tuple(d.negative ? -m : m, static_cast<int>(d.significand % 10), d.x);
  }
};

// {:#}, where %#g would keep every padding zero: %.Pg, %.{P-1}e for X in
// [exp_upper, P), which %.Pg prints fixed, and %.0f for integers below
// exp_upper, which %.Pg prints scientific. 19 formats for double, 12 for
// float, plus the split for double. Also double with '<' and a width, which
// shortest_double's subnormal split cannot pad. A float goes as D'.
template <typename T, format_spec Spec> struct shortest_exact {
  static constexpr int max_p = std::numeric_limits<T>::max_digits10;
  static constexpr int exp_up = dragonbox::exp_upper<T>();
  static constexpr bool dbl = sizeof(T) == 8;
  using split = double_split<Spec>;
  static constexpr int base = 2 * max_p - exp_up + 1;
  static constexpr auto formats = [] {
    std::array<shortest_format, base + (dbl ? split::count : 0)> f{};
    const char *eat = dbl ? "%.0d%.0d" : "";
    for (int p = 1; p <= max_p; p++) f[p - 1] = {'g', p, eat};
    for (int p = exp_up + 1; p <= max_p; p++) f[max_p + p - 1 - exp_up] = {'e', p - 1, eat};
    f[base - 1] = {'f', 0, eat};
    if constexpr (dbl)
      for (int i = 0; i < split::count; i++) f[base + i] = split::pow2[i];
    return f;
  }();
  FMT_HD static auto args(T value, int &choice) {
    auto d = shortest_digits<T>::of(value);
    choice = d.x >= exp_up && d.x < d.p ? max_p + d.p - 1 - exp_up
             : d.finite && d.x >= -4 && d.x < exp_up && d.x >= d.p ? base - 1
                                                                   : d.p - 1;
    if constexpr (dbl) {
      if (split::applies(d)) {
        choice = base + split::pick(d);
        return split::args(d);
      }
      return std::tuple(value, 0, 0);
    } else {
      return std::tuple(d.finite ? d.rebuilt() : widen_exact(value));
    }
  }
};

// A double is within half a unit of D's 15th digit (digits10), so %.15g
// prints any P <= 15: %g strips the padding zeros. Then %.16g, %.17g, and
// %.16e for X = 16, where {fmt} is scientific and %.17g fixed. The 17-digit
// decimal nearest x is in its interval, even for a power of two; the
// 16-digit one is, except for the powers of two of double_split.
template <format_spec Spec> struct shortest_double {
  static_assert(std::numeric_limits<double>::digits10 == 15 && dragonbox::exp_upper<double>() == 16);
  using split = double_split<Spec>;
  enum : int { g15, g16, g17, e16, sub, pow2 };
  static constexpr auto formats = [] {
    std::array<shortest_format, pow2 + split::count> f{
        {{'g', 15, "%.0d%.0d"}, {'g', 16, "%.0d%.0d"}, {'g', 17, "%.0d%.0d"},
         {'e', 16, "%.0d%.0d"}, {'g', 15, "%.0de", 5, false, true}}}; // "e-3xx"
    for (int i = 0; i < split::count; i++) f[pow2 + i] = split::pow2[i];
    return f;
  }();
  FMT_HD static auto args(double value, int &choice) {
    auto d = shortest_digits<double>::of(value);
    if (d.subnormal && d.p <= 15) {
      choice = sub;
      double m = static_cast<double>(d.significand) / pow10_double(d.p - 1); // exact operands
      return std::tuple(d.negative ? -m : m, 0, d.x);
    }
    if (split::applies(d)) {
      choice = pow2 + split::pick(d);
      return split::args(d);
    }
    choice = d.p == 17 ? (d.x == 16 ? e16 : g17) : d.p == 16 || d.x == 15 ? g16 : g15;
    return std::tuple(value, 0, 0);
  }
};

// A float goes to printf as D' (shortest_digits::rebuilt), so %.9g prints
// any P <= 9. Then, for X >= 7, where {fmt} is scientific and %.9g fixed up
// to X = 8: %.7g, %.7e, %.8e.
struct shortest_float {
  static_assert(std::numeric_limits<float>::max_digits10 == 9 && dragonbox::exp_upper<float>() == 7);
  enum : int { g9, g7, e7, e8 };
  static constexpr shortest_format formats[] = {{'g', 9}, {'g', 7}, {'e', 7}, {'e', 8}};
  FMT_HD static auto args(float value, int &choice) {
    auto d = shortest_digits<float>::of(value);
    choice = d.x < 7 ? g9 : d.p <= 7 ? g7 : d.p == 8 ? e7 : e8;
    return std::tuple(d.finite ? d.rebuilt() : widen_exact(value));
  }
};

template <typename T, format_spec Spec>
using shortest_scheme = std::conditional_t<
    Spec.alt || (sizeof(T) == 8 && Spec.width > 0 && Spec.align == '<'), shortest_exact<T, Spec>,
    std::conditional_t<sizeof(T) == 4, shortest_float, shortest_double<Spec>>>;

// How one placeholder is printed: its printf conversion and arguments.
template <typename U, format_spec Spec> struct conversion {
  static constexpr bool shortest =
      std::floating_point<U> && Spec.type == '\0' && Spec.precision < 0;
  static constexpr char type = [] {
    char t = effective_type<U>(Spec.type);
    return std::unsigned_integral<U> && t == 'd' ? 'u' : t;
  }();
  static constexpr bool wide = sizeof(U) > 4;
  using scheme = std::conditional_t<shortest, shortest_scheme<U, Spec>, void>;
  template <int Choice> static consteval auto format() {
    if constexpr (shortest) {
      constexpr shortest_format f = scheme::formats[Choice];
      constexpr bool left = f.split && Spec.align == '<' && Spec.width > 0;
      constexpr format_spec selected = [] {
        format_spec result = Spec;
        result.type = f.type;
        result.precision = f.precision;
        result.alt = Spec.alt || f.alt;
        if (left) result.align = '\0';
        result.width = left || Spec.width <= f.suffix_width ? 0 : Spec.width - f.suffix_width;
        return result;
      }();
      constexpr format_spec exponent = [] {
        format_spec result{};
        result.sign = '+';
        result.precision = 2;
        if (left) result.align = '<';
        if (left && Spec.width > f.lead) result.width = Spec.width - f.lead;
        return result;
      }();
      auto buf = build_printf_fmt<selected, selected.type, wide, U>();
      for (const char *c = f.suffix; *c; ++c) buf.push(*c);
      if constexpr (f.split) {
        constexpr auto e = build_printf_fmt<exponent, 'd', false, int>();
        for (size_t i = 0; i < e.len; i++) buf.push(e.data[i]);
      }
      return buf;
    } else {
      static_assert(Choice == -1);
      return build_printf_fmt<Spec, type, wide, U>();
    }
  }
  // Float is exactly promoted to a normal double, even for subnormal inputs.
  // Some libc implementations normalize subnormal doubles for %a, unlike
  // {fmt}; fixed precision can also round halfway cases differently.
  static constexpr bool supported_hex_float =
      std::same_as<U, float> && Spec.precision < 0;
  // What printf cannot express (these need the buffer path).
  static constexpr bool supported =
      type != 'b' && type != 'B' && Spec.align != '^' &&
      ((type != 'a' && type != 'A') || supported_hex_float) &&
      Spec.fill.size == 1 && Spec.fill.data[0] == ' ' && Spec.width_arg < 0 && Spec.prec_arg < 0 &&
      !(std::signed_integral<U> && (type == 'x' || type == 'X' || type == 'o')) &&
      !(Spec.alt && (type == 'x' || type == 'X') &&
        (std::signed_integral<U> || Spec.width != 0 || Spec.align));
  // choice: where a default float's format index goes.
  static auto args(U v, [[maybe_unused]] int *choice) {
    if constexpr (shortest)
      return scheme::args(v, *choice);
    else if constexpr (type == 'p' && Spec.width == 0 && !Spec.align)
      return std::tuple(static_cast<std::conditional_t<wide, unsigned long long, unsigned>>(
          reinterpret_cast<std::uintptr_t>(v)));
    else
      return std::tuple(printf_cast<type, wide>(v));
  }
};

// The placeholder at or after Pos, resolved once for the walkers below.
template <fixed_string Fmt, size_t Pos, size_t AutoIdx> struct placeholder {
  static constexpr auto ph =
      find_placeholder(Fmt.data, static_cast<int>(flen(Fmt)), static_cast<int>(Pos));
  static constexpr bool found = ph.found;
  // A default info when !found keeps the members below well formed; the
  // walkers never use them then.
  static constexpr placeholder_info info = ph.info;
  static constexpr size_t index = info.index < 0 ? AutoIdx : static_cast<size_t>(info.index);
  static constexpr format_spec spec =
      parse_spec(Fmt.data, static_cast<int>(info.spec_beg), static_cast<int>(info.close),
                 info.index < 0 ? static_cast<int>(AutoIdx) + 1 : -1);
  static constexpr size_t next_auto = info.index < 0 ? AutoIdx + 1 + spec.dyn_count : AutoIdx;
};

template <typename P, typename... Args>
using arg_t = std::decay_t<std::tuple_element_t<P::index, std::tuple<Args...>>>;

// Can printf express every placeholder? (validate_format has already checked
// that the format string is well formed.)
template <fixed_string Fmt, size_t Pos, size_t AutoIdx, typename... Args>
consteval bool supported() {
  using P = placeholder<Fmt, Pos, AutoIdx>;
  if constexpr (!P::found)
    return true;
  else
    return conversion<arg_t<P, Args...>, P::spec>::supported &&
           supported<Fmt, P::info.close + 1, P::next_auto, Args...>();
}

// The whole printf format string; out == nullptr only measures it.
template <fixed_string Fmt, auto Choices, size_t Pos, size_t AutoIdx, size_t ShortestIdx,
          typename... Args>
consteval size_t write_printf_fmt(char *out, size_t pos = 0) {
  using P = placeholder<Fmt, Pos, AutoIdx>;
  if constexpr (!P::found) {
    return walk_literal<Fmt, Pos, flen(Fmt)>(out, pos);
  } else {
    pos = walk_literal<Fmt, Pos, P::info.open>(out, pos);
    using C = conversion<arg_t<P, Args...>, P::spec>;
    constexpr int choice = C::shortest ? Choices[ShortestIdx] : -1;
    constexpr auto f = C::template format<choice>();
    for (size_t i = 0; i < f.len; i++, pos++)
      if (out) out[pos] = f.data[i];
    return write_printf_fmt<Fmt, Choices, P::info.close + 1, P::next_auto,
                            ShortestIdx + (C::shortest ? 1 : 0), Args...>(out, pos);
  }
}

// The printf arguments, in placeholder order ("{0} {1} {0}" → a, b, a), and
// in choices the format index of each default float, in the same order.
template <fixed_string Fmt, size_t Pos, size_t AutoIdx, size_t ShortestIdx, size_t N,
          typename... Args>
inline auto printf_args(const std::tuple<Args...> &args, std::array<int, N> &choices) {
  using P = placeholder<Fmt, Pos, AutoIdx>;
  if constexpr (!P::found) {
    return std::tuple<>();
  } else {
    using C = conversion<arg_t<P, Args...>, P::spec>;
    return std::tuple_cat(
        C::args(std::get<P::index>(args), choices.data() + ShortestIdx),
        printf_args<Fmt, P::info.close + 1, P::next_auto, ShortestIdx + C::shortest>(args, choices));
  }
}

template <fixed_string Fmt, auto Choices, typename... Args> consteval auto printf_fmt() {
  fixed_string<write_printf_fmt<Fmt, Choices, 0, 0, 0, Args...>(nullptr) + 1> r{};
  write_printf_fmt<Fmt, Choices, 0, 0, 0, Args...>(r.data);
  return r;
}

// No arguments: the literal text ('%' kept as is) goes through "%s", since
// printf(fmt) alone trips -Wformat-security. Passed directly rather than via
// a tuple: Intel's SPIR-V printf at -O0 faults on a string pointer loaded
// from memory.
template <fixed_string Fmt> consteval auto literal_text() {
  fixed_string<walk_literal<Fmt, 0, flen(Fmt), false>(nullptr) + 1> r{};
  walk_literal<Fmt, 0, flen(Fmt), false>(r.data);
  return r;
}

template <fixed_string Lit, size_t... Is> inline void emit_literal(std::index_sequence<Is...>) {
  static constexpr FFMT_CONST_AS char s[] = {Lit.data[Is]..., '\0'};
  static constexpr FFMT_CONST_AS char fmt_s[] = "%s";
  FFMT_EMIT_PRINTF(fmt_s, s);
}

// One printf call; the format string lands in constant address space.
template <fixed_string PrintfFmt, size_t... Is, typename Tuple, size_t... Js>
inline void emit_printf(std::index_sequence<Is...>, const Tuple &args, std::index_sequence<Js...>) {
  static constexpr FFMT_CONST_AS char s[] = {PrintfFmt.data[Is]..., '\0'};
  FFMT_EMIT_PRINTF(s, std::get<Js>(args)...);
}

template <fixed_string PrintfFmt, size_t... Is>
inline const FFMT_CONST_AS char *printf_fmt_ptr(std::index_sequence<Is...>) {
  static constexpr FFMT_CONST_AS char s[] = {PrintfFmt.data[Is]..., '\0'};
  return s;
}

template <auto Choices, int Choice> consteval auto append_choice() {
  std::array<int, Choices.size() + 1> result{};
  for (size_t index = 0; index < Choices.size(); ++index) result[index] = Choices[index];
  result[Choices.size()] = Choice;
  return result;
}

template <fixed_string Fmt, size_t Pos, size_t AutoIdx, typename... Args>
consteval size_t count_shortest() {
  using P = placeholder<Fmt, Pos, AutoIdx>;
  if constexpr (!P::found) return 0;
  else return (conversion<arg_t<P, Args...>, P::spec>::shortest ? 1 : 0) +
              count_shortest<Fmt, P::info.close + 1, P::next_auto, Args...>();
}

// A print with default floats has one printf format per combination of
// their choices. Optimized, the format is picked at run time by a ?: chain
// (not a table: Intel's SPIR-V printf rejects a format loaded from a table
// of pointers) and the print has one printf call. At -O0 the picked pointer
// goes through memory, where that printf faults on it: each combination
// keeps its own call with its literal format.
#ifdef __OPTIMIZE__
inline constexpr bool format_at_run_time = true;
#else
inline constexpr bool format_at_run_time = false;
#endif

// picked: the format index of each default float (printf_args), in
// placeholder order; Choices holds those already dispatched.
template <fixed_string Fmt, size_t Pos, size_t AutoIdx, auto Choices, bool AtRunTime,
          typename... Args, typename Tuple, size_t N>
inline auto dispatch(const std::array<int, N> &picked, const Tuple &converted);

template <fixed_string Fmt, typename P, auto Choices, int Choice, bool AtRunTime,
          typename... Args, typename Tuple, size_t N>
inline auto select_shortest(const std::array<int, N> &picked, const Tuple &converted) {
  constexpr auto choices = append_choice<Choices, Choice>();
  if constexpr (Choice + 1 == std::size(conversion<arg_t<P, Args...>, P::spec>::scheme::formats))
    return dispatch<Fmt, P::info.close + 1, P::next_auto, choices, AtRunTime, Args...>(picked,
                                                                                      converted);
  else if constexpr (AtRunTime)
    return picked[Choices.size()] == Choice
               ? dispatch<Fmt, P::info.close + 1, P::next_auto, choices, true, Args...>(
                     picked, converted)
               : select_shortest<Fmt, P, Choices, Choice + 1, true, Args...>(picked, converted);
  else if (picked[Choices.size()] == Choice)
    dispatch<Fmt, P::info.close + 1, P::next_auto, choices, false, Args...>(picked, converted);
  else
    select_shortest<Fmt, P, Choices, Choice + 1, false, Args...>(picked, converted);
}

// AtRunTime: returns the printf format of the choices; otherwise prints.
template <fixed_string Fmt, size_t Pos, size_t AutoIdx, auto Choices, bool AtRunTime,
          typename... Args, typename Tuple, size_t N>
inline auto dispatch(const std::array<int, N> &picked, const Tuple &converted) {
  using P = placeholder<Fmt, Pos, AutoIdx>;
  if constexpr (!P::found) {
    constexpr auto pf = printf_fmt<Fmt, Choices, Args...>();
    if constexpr (AtRunTime)
      return printf_fmt_ptr<pf>(std::make_index_sequence<flen(pf)>{});
    else
      emit_printf<pf>(std::make_index_sequence<flen(pf)>{}, converted,
                      std::make_index_sequence<std::tuple_size_v<Tuple>>{});
  } else if constexpr (!conversion<arg_t<P, Args...>, P::spec>::shortest) {
    return dispatch<Fmt, P::info.close + 1, P::next_auto, Choices, AtRunTime, Args...>(picked,
                                                                                      converted);
  } else {
    return select_shortest<Fmt, P, Choices, 0, AtRunTime, Args...>(picked, converted);
  }
}

// The picked format goes straight into the call, not through a variable.
template <fixed_string Fmt, typename... Args, typename Tuple, size_t N, size_t... Js>
inline void emit_selected(const std::array<int, N> &picked, const Tuple &converted,
                          std::index_sequence<Js...>) {
  FFMT_EMIT_PRINTF((dispatch<Fmt, 0, 0, std::array<int, 0>{}, true, Args...>(picked, converted)),
                   std::get<Js>(converted)...);
}

template <fixed_string Fmt, typename... Args> inline void print(Args... args) {
  static_assert(supported<Fmt, 0, 0, Args...>(),
                "This format string uses features the specifiers path (DPC++, "
                "icpx OpenMP) cannot express with printf: {:b}, {:a} except default float, {:^}, custom "
                "fill, {:x}/{:o}/{:#x} with signed int, {:#x} with width/alignment, "
                "dynamic width/precision.");
  if constexpr (sizeof...(Args) == 0) {
    constexpr auto lit = literal_text<Fmt>();
    if constexpr (flen(lit) > 0) emit_literal<lit>(std::make_index_sequence<flen(lit)>{});
  } else {
    constexpr size_t shortest_count = count_shortest<Fmt, 0, 0, Args...>();
    std::array<int, shortest_count> picked{};
    auto converted = printf_args<Fmt, 0, 0, 0>(std::tuple<Args...>(args...), picked);
    if constexpr (format_at_run_time && shortest_count > 0)
      emit_selected<Fmt, Args...>(
          picked, converted, std::make_index_sequence<std::tuple_size_v<decltype(converted)>>{});
    else
      dispatch<Fmt, 0, 0, std::array<int, 0>{}, false, Args...>(picked, converted);
  }
}
} // namespace specifiers_path
#endif // !FFMT_BUFFER_PATH

#if FFMT_BUFFER_PATH
// ============================================================
// Buffer path
//
// Collects the entire formatted output into one fmt_buf, then
// emits it with a single FFMT_EMIT_BUFFER call — atomic per
// work-item, no interleaving between format args.
// ============================================================

namespace buffer_path {

template <typename T> FMT_HD inline void write_decimal(fmt_buf &out, T val) {
  using U = std::make_unsigned_t<T>;
  U uval;
  if constexpr (std::signed_integral<T>) {
    if (val < 0) {
      out.push('-');
      // Store in a typed variable: subtraction of two uint8_t/uint16_t promotes
      // to int, so passing the expression directly would deduce U=int instead of
      // the actual unsigned type, making t>0 false on a negative int.
      uval = U(0) - static_cast<U>(val);
    } else {
      uval = static_cast<U>(val);
    }
  } else {
    uval = static_cast<U>(val);
  }
  write_uint_direct<10>(out, uval);
}


// Byte length of NUL-terminated s, stopping before its display width would
// exceed max_cols (-1: no limit, else string precision); the width goes to
// cols. ASCII, the common case, costs one compare per byte and never decodes.
// With FFMT_UNICODE=0 every byte is one column.
FMT_HD inline int str_width(const char *s, int max_cols, int &cols) {
  int i = 0, w = 0;
  while (s[i] && (max_cols < 0 || w < max_cols)) {
#if FFMT_UNICODE
    if (static_cast<unsigned char>(s[i]) >= 0x80) {
      uint32_t cp;
      int n = utf8_decode(s + i, cp);
      int cw = display_width_of(cp);
      if (max_cols >= 0 && w + cw > max_cols) break;
      i += n;
      w += cw;
      continue;
    }
#endif
    i++;
    w++;
  }
  cols = w;
  return i;
}

// len is in bytes, cols (data's display width) is what width counts.
FMT_HD inline void apply_padding_data(fmt_buf &out, const char *data, int len, int cols,
                               const fill_char &fill, char align, int width) {
  int pad = width > cols ? width - cols : 0;
  if (pad == 0) { out.push_data(data, len); }
  else if (align == '<') { out.push_data(data, len); out.push_n(fill, pad); }
  else if (align == '^') { out.push_n(fill, pad / 2); out.push_data(data, len); out.push_n(fill, pad - pad / 2); }
  else { out.push_n(fill, pad); out.push_data(data, len); }
}

// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
// Pad/sign/zfill content already at out.data[content_start..out.len) in place.
// Final layout: [lpad fill][sign][prefix][zfill '0'][content][rpad fill].
// Avoids a stack temporary by shifting the already-written content right by
// `prepend` bytes, then filling the gap. Per-write `p < end` checks let the
// loops keep running past the buffer cap (matching push_n's silent-truncate).
FMT_HD inline void pad_in_place(fmt_buf &out, int content_start,
                         char sign_ch, const char *prefix, int prefix_n, int zfill,
                         const fill_char &fill, char align, int width) {
  int content_len = out.len - content_start;
  int sign_n = sign_ch ? 1 : 0;
  int total = sign_n + prefix_n + zfill + content_len;
  int pad = width > total ? width - total : 0;
  int lpad = (align == '>') ? pad : (align == '^') ? pad / 2 : 0;
  int rpad = pad - lpad;
  // A huge dynamic width must not overflow int: the output is cut at the cap.
  if (lpad > fmt_buf::cap) lpad = fmt_buf::cap;
  if (zfill > fmt_buf::cap) zfill = fmt_buf::cap;
  int prepend = lpad * fill.size + sign_n + prefix_n + zfill;

  if (prepend > 0) {
    int end = fmt_buf::cap;
    // Drop digits that wouldn't fit after the shift, then move what survives.
    int kept = content_len;
    if (content_start + prepend + kept > end) kept = end - content_start - prepend;
    if (kept < 0) kept = 0;
    for (int i = kept - 1; i >= 0; i--)
      out.data[content_start + prepend + i] = out.data[content_start + i];
    int p = content_start;
    for (int i = 0; i < lpad && p < end; i++)
      for (int k = 0; k < fill.size && p < end; k++) out.data[p++] = fill.at(k);
    if (sign_ch && p < end) out.data[p++] = sign_ch;
    for (int i = 0; i < prefix_n && p < end; i++) out.data[p++] = prefix[i];
    for (int i = 0; i < zfill && p < end; i++) out.data[p++] = '0';
    out.len = p + kept;
  }
  out.push_n(fill, rpad);
}
// ── end: written this way for GPU register pressure ───────────────────────

// ── Float formatting helpers ──────────────────────────────────────────────────
//
// {:f} / {:e} / {:g} need correctly rounded digits at any precision. Scaling
// by 10^prec in a double/uint64 is only exact while val·10^prec < 2^53, so it
// garbled e.g. {:f} of 1e15 or {:.20f} of 0.1. Instead, every finite double
// is M·2^E (M < 2^53), so its decimal expansion is finite and a small bignum
// yields it digit by digit, exactly:
//   E >= 0: the value is the integer M·2^E (<= 309 digits), kept in base 1e9.
//   E <  0: the integer part M >> k (k = -E) fits a uint64; the fraction
//           r/2^k is kept in binary and each r *= 10 step yields one digit.
// The array lives in local memory on GPUs, so it is sized for the argument
// type (see write_float_rt). Trailing zero bits of M are dropped first:
//   double: 2^1024 < 10^315 = 35 base-1e9 limbs, and r·10 < 2^(k+4) with
//           k <= 1074 fits in 34 binary limbs (140 B).
//   float:  2^128 < 10^39, 5 base-1e9 limbs, and a float is a multiple of
//           2^-149, so k <= 149 and r·10 fits in 5 binary limbs (20 B).

// Exact decimal digits of a positive finite double, most significant first.
// next() walks the integer digits, then the fraction digits (0 forever once
// the expansion ends). int_digits == 0 when the value is below 1.
template <int LIMBS>
struct exact_decimal {
  static constexpr uint32_t BASE = 1000000000u;
  uint32_t a[LIMBS];
  int n = 0;           // limbs in use
  int k = 0;           // fraction width in bits; 0 when the value is an integer
  uint64_t ipart = 0;  // integer part when k > 0
  int int_digits = 0;
  int top_digits = 0;  // decimal digits in a[n-1] when k == 0
  int pos = 0;         // digits consumed by next()

  FMT_HD explicit exact_decimal(double v) { init(v); }

  // Restart on v in place: fmt_g walks the digits twice, and a second
  // exact_decimal would be a second array in local memory.
  FMT_HD void init(double v) {
    n = k = int_digits = top_digits = pos = 0;
    ipart = 0;
    uint64_t bits = __builtin_bit_cast(uint64_t, v);
    int be = static_cast<int>((bits >> 52) & 0x7FF);
    uint64_t m = bits & 0x000FFFFFFFFFFFFFULL;
    int e;
    if (be == 0) e = -1074;
    else { m |= 1ULL << 52; e = be - 1075; }
    if (m == 0) e = -1; // zero: an empty one-limb fraction
    else for (; e < 0 && !(m & 1); m >>= 1) e++;
    if (e >= 0) {
      for (uint64_t t = m; t; t /= BASE) a[n++] = static_cast<uint32_t>(t % BASE);
      while (e > 0) { // multiply by 2^e, at most 2^32 per pass
        int s = e > 32 ? 32 : e;
        e -= s;
        uint64_t carry = 0;
        for (int i = 0; i < n; i++) {
          uint64_t x = (static_cast<uint64_t>(a[i]) << s) + carry;
          a[i] = static_cast<uint32_t>(x % BASE);
          carry = x / BASE;
        }
        while (carry) { a[n++] = static_cast<uint32_t>(carry % BASE); carry /= BASE; }
      }
      top_digits = dragonbox::count_digits(a[n - 1]);
      int_digits = 9 * (n - 1) + top_digits;
    } else {
      k = -e;
      uint64_t r = m;
      if (k < 64) { ipart = m >> k; r = m & ((1ULL << k) - 1); }
      n = (k + 4 + 31) / 32;
      for (int i = 0; i < n; i++) a[i] = 0;
      a[0] = static_cast<uint32_t>(r);
      if (n > 1) a[1] = static_cast<uint32_t>(r >> 32);
      int_digits = ipart ? dragonbox::count_digits(ipart) : 0;
    }
  }

  // j-th integer digit from the top (k == 0 only).
  FMT_HD int int_digit(int j) const {
    if (j < top_digits)
      return static_cast<int>(a[n - 1] / dragonbox::pow10_u64(top_digits - 1 - j) % 10);
    j -= top_digits;
    return static_cast<int>(a[n - 2 - j / 9] / dragonbox::pow10_u64(8 - j % 9) % 10);
  }

  FMT_HD int next() {
    int j = pos++;
    if (j < int_digits) {
      if (k == 0) return int_digit(j);
      return static_cast<int>(ipart / dragonbox::pow10_u64(int_digits - 1 - j) % 10);
    }
    if (k == 0) return 0;
    uint64_t carry = 0;
    for (int i = 0; i < n; i++) {
      uint64_t x = static_cast<uint64_t>(a[i]) * 10 + carry;
      a[i] = static_cast<uint32_t>(x);
      carry = x >> 32;
    }
    // The digit is bits [k, k+4); clear them to keep r < 2^k.
    int li = k / 32, sh = k % 32;
    uint64_t w = a[li];
    if (li + 1 < n) w |= static_cast<uint64_t>(a[li + 1]) << 32;
    a[li] &= (1u << sh) - 1;
    if (li + 1 < n) a[li + 1] = 0;
    return static_cast<int>((w >> sh) & 0xF);
  }

  // Is any digit at or after the current position nonzero?
  FMT_HD bool rest_nonzero() const {
    if (k == 0) {
      for (int j = pos; j < int_digits; j++)
        if (int_digit(j)) return true;
      return false;
    }
    if (pos < int_digits && ipart % dragonbox::pow10_u64(int_digits - pos) != 0) return true;
    for (int i = 0; i < n; i++)
      if (a[i]) return true;
    return false;
  }
};

// Writes the digits of one number into out. Digits past the cap are dropped
// like push() does, but remembered: a rounding carry only crosses them into
// the visible digits when they are all '9'.
struct digit_writer {
  fmt_buf &out;
  int first;               // index of the first digit
  int last = 0;            // last digit put (its parity decides ties)
  bool blocked = false;    // a digit past the cap was not '9': no carry gets out

  FMT_HD explicit digit_writer(fmt_buf &o) : out(o), first(o.len) {}

  FMT_HD void put(int d) {
    last = d;
    if (out.len < fmt_buf::cap) out.data[out.len++] = static_cast<char>('0' + d);
    else if (d != 9) blocked = true;
  }

  // Round half to even, given the first dropped digit and whether anything
  // nonzero follows it. Returns true when the carry ran off the front
  // (99.9 → 00.0); the caller then supplies the leading '1'.
  FMT_HD bool round(int next_digit, bool sticky) {
    if (next_digit < 5 || (next_digit == 5 && !sticky && (last & 1) == 0)) return false;
    if (blocked) return false;
    for (int i = out.len - 1; i >= first; i--) {
      char c = out.data[i];
      if (c == '.') continue;
      if (c != '9') { out.data[i] = static_cast<char>(c + 1); return false; }
      out.data[i] = '0';
    }
    return true;
  }
};

// Puts the decimal point (if prec > 0 or alt) and `prec` more digits of x,
// rounded half to even. Returns true when the carry ran off the front.
template <int LIMBS>
FMT_HD inline bool put_fraction(fmt_buf &out, digit_writer &w, exact_decimal<LIMBS> &x,
                                int prec, bool alt, bool pad = true) {
  if (prec > 0 || alt) out.push('.');
  // The expansion is finite: once it runs out the rest is zeros and nothing
  // needs rounding, so even a huge precision costs at most ~1100 steps.
  int i = 0;
  for (; i < prec && x.rest_nonzero(); i++) w.put(x.next());
  if (i < prec) { if (pad) out.push_n('0', prec - i); return false; }
  int next_digit = x.next();
  return w.round(next_digit, x.rest_nonzero());
}

// Fixed notation with `prec` fraction digits, for a non-negative finite val.
template <int LIMBS>
FMT_HD inline void fmt_fixed(fmt_buf &out, exact_decimal<LIMBS> &x, int prec, bool alt = false) {
  digit_writer w(out);
  if (x.int_digits == 0) w.put(0);
  for (int i = 0; i < x.int_digits; i++) w.put(x.next());
  if (put_fraction(out, w, x, prec, alt)) {
    // 99.9 → 100.0: shift right by one and prepend the carry.
    int end = out.len < fmt_buf::cap ? out.len + 1 : fmt_buf::cap;
    for (int j = end - 1; j > w.first; j--) out.data[j] = out.data[j - 1];
    out.data[w.first] = '1';
    out.len = end;
  }
}

// Scientific notation d.ddd…e±XX with `prec` fraction digits, for a
// non-negative finite val. Returns the decimal exponent after rounding.
template <int LIMBS>
FMT_HD inline int fmt_sci(fmt_buf &out, exact_decimal<LIMBS> &x, int prec, bool upper,
                          bool alt = false, bool pad = true) {
  digit_writer w(out);
  int exp = x.int_digits - 1; // exponent of the next digit
  int d = 0;
  if (x.rest_nonzero())
    while ((d = x.next()) == 0) exp--; // skip leading zeros of a value < 1
  else
    exp = 0;                           // zero: 0.000e+00
  w.put(d);
  if (put_fraction(out, w, x, prec, alt, pad)) { // 9.99e+00 → 1.00e+01
    out.data[w.first] = '1';
    exp++;
  }
  out.push(upper ? 'E' : 'e');
  out.push(exp < 0 ? '-' : '+');
  int abs_exp = exp < 0 ? -exp : exp;
  if (abs_exp < 10)
    out.push('0'); // at least 2 exponent digits
  write_decimal(out, static_cast<unsigned>(abs_exp));
  return exp;
}

// Remove trailing zeros (and decimal point) from buf[start..len),
// stopping at 'e'/'E' if present (scientific notation).
FMT_HD inline void trim_trailing_zeros(fmt_buf &buf, int start = 0) {
  int dot_pos = -1;
  int e_pos = buf.len;
  for (int i = start; i < buf.len; i++) {
    if (buf.data[i] == '.')
      dot_pos = i;
    else if (buf.data[i] == 'e' || buf.data[i] == 'E') {
      e_pos = i;
      break;
    }
  }
  if (dot_pos < 0)
    return;
  int trim = e_pos;
  while (trim > dot_pos + 1 && buf.data[trim - 1] == '0')
    trim--;
  if (trim == dot_pos + 1)
    trim = dot_pos; // remove dot itself
  int new_len = trim;
  for (int i = e_pos; i < buf.len; i++)
    buf.data[new_len++] = buf.data[i];
  buf.len = new_len;
}

// g/G per [format.string.std]: with P = prec (0 → 1) and X the exponent the
// 'e' form would have at precision P-1, use fixed with P-1-X digits when
// P > X >= -4, else scientific; trailing zeros are dropped unless alt.
template <int LIMBS>
FMT_HD inline void fmt_g(fmt_buf &out, exact_decimal<LIMBS> &x, double val, int prec,
                         bool upper, bool alt) {
  if (prec == 0)
    prec = 1;
  int start = out.len;
  // Without '#' the trailing zeros go, so do not write them: past the cap
  // they would push the exponent out of the buffer ({:.130g} of 1.5e-5).
  int e = fmt_sci(out, x, prec - 1, upper, alt, alt);
  if (e >= -4 && e < prec) {
    out.len = start;
    x.init(val);
    fmt_fixed(out, x, prec - 1 - e, alt);
  }
  if (!alt)
    trim_trailing_zeros(out, start);
}

// ============================================================
// Runtime-spec formatting (for print("...", args...) syntax)
// ============================================================

// {:a} / {:A} digits for a non-negative finite double, as {fmt} prints them
// after its "0x" prefix (the sign and prefix come from write_float_rt;
// floats are widened exactly first). Leading 1, or 0 for zero and
// subnormals (0x0.0000000000001p-1022); 13 hex digits with trailing zeros
// trimmed. An explicit precision rounds half up on the first dropped hex
// digit, like {fmt} (0x1.08p+0 at .1 → 0x1.1p+0), and may carry into the
// leading digit (0x1.f8p+0 at .0 → 0x2p+0).
FMT_HD inline void hex_float_to_buf_rt(fmt_buf &content, double val, int prec, bool alt, bool upper) {
  constexpr int ndig = 13;
  uint64_t bits = __builtin_bit_cast(uint64_t, val);
  int biased = static_cast<int>((bits >> 52) & 0x7FF);
  uint64_t mant = bits & 0x000FFFFFFFFFFFFFULL;
  int lead = biased == 0 ? 0 : 1;
  int exponent = biased != 0 ? biased - 1023 : (mant == 0 ? 0 : -1022);
  int digits = ndig;
  if (prec >= 0 && prec < ndig) {
    int drop = (ndig - prec) * 4;
    bool round_up = ((mant >> (drop - 4)) & 0xF) >= 8;
    mant >>= drop;
    if (round_up) {
      mant++;
      if (mant >> (prec * 4)) { mant = 0; lead++; }
    }
    digits = prec;
  } else if (prec < 0) {
    while (digits > 0 && (mant & 0xF) == 0) { mant >>= 4; digits--; }
  }
  content.push(hex_digit(lead, upper));
  if (digits > 0 || alt) content.push('.');
  for (int i = digits - 1; i >= 0; i--)
    content.push(hex_digit(static_cast<int>((mant >> (i * 4)) & 0xF), upper));
  if (prec > ndig) content.push_n('0', prec - ndig);
  content.push(upper ? 'P' : 'p');
  if (exponent >= 0) content.push('+');
  else { content.push('-'); exponent = -exponent; }
  write_uint_direct<10>(content, static_cast<unsigned>(exponent));
}

// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
// write_int with runtime spec and etype — writes directly to out (no stack temp).
// Digits are written into out at content_start; pad_in_place then shifts them
// right to make room for sign/prefix/zfill/lpad. Saves the 68 B `dgt[68]`.
template <typename T>
FMT_HD inline void write_int_rt(fmt_buf &out, T arg, const format_spec &spec, char etype, int width) {
  using U = std::decay_t<T>;
  using Uns = std::conditional_t<(sizeof(U) <= 4), unsigned, unsigned long long>;

  bool neg = false;
  Uns uval;
  if constexpr (std::same_as<U, bool>) {
    uval = static_cast<Uns>(arg);
  } else if constexpr (std::signed_integral<U>) {
    if (arg < 0) { neg = true; uval = Uns(0) - static_cast<Uns>(arg); }
    else uval = static_cast<Uns>(arg);
  } else {
    uval = static_cast<Uns>(arg);
  }

  char sc = neg ? '-' : (spec.sign == '+') ? '+' : (spec.sign == ' ') ? ' ' : '\0';

  int base = (etype == 'b' || etype == 'B') ? 2 : (etype == 'o') ? 8
             : (etype == 'x' || etype == 'X') ? 16 : 10;
  bool upper = (etype == 'X' || etype == 'B');

  char pfx[3] = {};
  int pfx_n = 0;
  if (spec.alt) {
    if (base == 2)       { pfx[0] = '0'; pfx[1] = upper ? 'B' : 'b'; pfx_n = 2; }
    else if (base == 16) { pfx[0] = '0'; pfx[1] = upper ? 'X' : 'x'; pfx_n = 2; }
    else if (base == 8 && uval != 0) { pfx[0] = '0'; pfx_n = 1; }
  }

  int content_start = out.len;
  switch (base) {
    case 2:  write_uint_raw<2, false>(out.data, out.len, fmt_buf::cap, uval); break;
    case 8:  write_uint_raw<8, false>(out.data, out.len, fmt_buf::cap, uval); break;
    case 16: if (upper) write_uint_raw<16, true>(out.data, out.len, fmt_buf::cap, uval);
             else       write_uint_raw<16, false>(out.data, out.len, fmt_buf::cap, uval);
             break;
    default: write_uint_raw<10, false>(out.data, out.len, fmt_buf::cap, uval); break;
  }

  int dlen = out.len - content_start;
  int content_w = (sc ? 1 : 0) + pfx_n + dlen;
  bool zpad = spec.zero_pad && !spec.align;
  int zfill = (zpad && width > content_w) ? width - content_w : 0;

  pad_in_place(out, content_start, sc, pfx, pfx_n, zfill,
               spec.fill, spec.align_or(), width);
}

// write_float with runtime spec and etype — writes digits directly into out,
// then pad_in_place handles sign/zfill/alignment. No stack temp.
// Exact: the format string may ask for digits (spec_level 2). Otherwise every
// spec here prints the shortest form or {:a}, and exact_decimal is left out.
template <bool Exact, typename T>
FMT_HD inline void write_float_rt(fmt_buf &out, T arg, const format_spec &spec, char etype,
                           int dyn_w, int dyn_p) {
  using bits_t = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  constexpr int mant_bits = std::numeric_limits<T>::digits - 1;
  constexpr bits_t sign_bit = bits_t(1) << (sizeof(T) * 8 - 1);
  constexpr bits_t mant_mask = (bits_t(1) << mant_bits) - 1;
  constexpr bits_t exp_mask = ~sign_bit & ~mant_mask;
  bool upper = (etype == 'F' || etype == 'E' || etype == 'G' || etype == 'A');

  bits_t bits = __builtin_bit_cast(bits_t, arg);
  bool neg = (bits & sign_bit) != 0;
  bool finite = (bits & exp_mask) != exp_mask;
  T val = __builtin_bit_cast(T, static_cast<bits_t>(bits & ~sign_bit));
  char sign_ch = neg ? '-' : (spec.sign == '+') ? '+' : (spec.sign == ' ') ? ' ' : '\0';

  const char *prefix = nullptr;
  int prefix_n = 0;
  int content_start = out.len;
  if (!finite) {
    bool nan = (bits & mant_mask) != 0;
    out.push_str(nan ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf"));
  } else if (etype == 'a' || etype == 'A') {
    prefix = upper ? "0X" : "0x"; // {fmt} always prints it; '0' pads after it
    prefix_n = 2;
    hex_float_to_buf_rt(out, widen_exact(val), dyn_p, spec.alt, upper);
  } else if (!Exact || (spec.type == '\0' && dyn_p < 0)) {
    // No type, no precision ("{:10}", "{:+}", ...): the same shortest
    // round-trip form as plain "{}", in the argument's own precision.
    out.len += dragonbox::format_shortest(out.data + out.len, val);
    if (out.len > fmt_buf::cap) out.len = fmt_buf::cap;
    if (spec.alt) { // '#' forces a point: "1" → "1.", "1e+20" → "1.e+20"
      int e = content_start;
      while (e < out.len && out.data[e] != '.' && out.data[e] != 'e') e++;
      if (e < fmt_buf::cap && (e == out.len || out.data[e] == 'e')) {
        if (out.len < fmt_buf::cap) out.len++; // at the cap, its last char is cut
        for (int i = out.len - 1; i > e; i--) out.data[i] = out.data[i - 1];
        out.data[e] = '.';
      }
    }
  } else if constexpr (Exact) {
    int prec = dyn_p >= 0 ? dyn_p : 6;
    // No int overflow in fmt_g's prec - 1 - e; the output is cut at the cap
    // anyway. Here, not in fmt_g, where nvc++ -O2 -Kieee fires it on a prec
    // of 6 (toolchain_bugs/nvcxx_omp_O2_Kieee_spurious_clamp.cpp).
    if (prec > (1 << 30)) prec = 1 << 30;
    double dv = widen_exact(val);
    // One exact_decimal for all three: it is the largest local array here.
    exact_decimal<sizeof(T) <= sizeof(float) ? 5 : 35> x(dv); // see exact_decimal
    if (etype == 'f' || etype == 'F') fmt_fixed(out, x, prec, spec.alt);
    else if (etype == 'e' || etype == 'E') fmt_sci(out, x, prec, upper, spec.alt);
    else fmt_g(out, x, dv, prec, upper, spec.alt); // g, G, or none + precision
  }

  int dlen = out.len - content_start;
  int content_w = (sign_ch ? 1 : 0) + prefix_n + dlen;
  // '0' is ignored for inf/nan (and whenever an alignment is given).
  bool zpad = spec.zero_pad && !spec.align && finite;
  int zfill = (zpad && dyn_w > content_w) ? dyn_w - content_w : 0;

  pad_in_place(out, content_start, sign_ch, prefix, prefix_n, zfill,
               spec.fill, spec.align_or(), dyn_w);
}

// Plain {} of a float: sign, then inf/nan or the shortest round-trip form.
// Not write_float_rt with an empty spec: where that is not inlined (NVPTX),
// its precision branch and its exact_decimal array came along. Kept apart
// from write_float_rt's own shortest form: sharing it grew kernels (#103).
template <typename T> FMT_HD inline void write_float_default(fmt_buf &out, T arg) {
  using bits_t = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  constexpr bits_t sign_bit = bits_t(1) << (sizeof(T) * 8 - 1);
  constexpr bits_t mant_mask = (bits_t(1) << (std::numeric_limits<T>::digits - 1)) - 1;
  constexpr bits_t exp_mask = ~sign_bit & ~mant_mask;
  bits_t bits = __builtin_bit_cast(bits_t, arg);
  if (bits & sign_bit) out.push('-');
  if ((bits & exp_mask) == exp_mask) {
    out.push_str((bits & mant_mask) ? "nan" : "inf");
  } else {
    out.len += dragonbox::format_shortest(out.data + out.len,
                                          __builtin_bit_cast(T, static_cast<bits_t>(bits & ~sign_bit)));
    if (out.len > fmt_buf::cap) out.len = fmt_buf::cap;
  }
}

// std::complex as {fmt}'s <fmt/std.h>: "(1+2.2i)", "2.2i" when the real part
// is +0 or -0, " i" after an infinite or NaN imaginary part. Tested on the
// bits of the whole value: with -ffast-math, == 0 and isfinite, even on the
// bits of c.imag(), may fold (#33). part(out, v, after_plus) writes a part;
// after_plus: the '+' before a non-negative imaginary part is written.
template <typename T, typename Part>
FMT_HD inline void write_complex(fmt_buf &out, std::complex<T> c, Part part) {
  using bits_t = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  constexpr bits_t sign_bit = bits_t(1) << (sizeof(T) * 8 - 1);
  constexpr bits_t exp_mask = dragonbox::exponent_mask<T>();
  // std::get, not b[i]: with GCC 15's libstdc++ at -O0, operator[] checks
  // its index and its failure path calls abort, which CUDA device code lacks
  // (toolchain_bugs/clang_cuda_O0_glibcxx_assert_abort.cpp).
  auto b = __builtin_bit_cast(std::array<bits_t, 2>, c);
  bool has_real = (std::get<0>(b) & ~sign_bit) != 0;
  if (has_real) {
    out.push('(');
    part(out, __builtin_bit_cast(T, std::get<0>(b)), false);
  }
  bool plus = has_real && !(std::get<1>(b) & sign_bit);
  if (plus) out.push('+');
  part(out, __builtin_bit_cast(T, std::get<1>(b)), plus);
  if ((std::get<1>(b) & exp_mask) == exp_mask) out.push(' ');
  out.push('i');
  if (has_real) out.push(')');
}

// Specs: the print also has spec'd args, whose floats share write_float_rt.
template <int Specs, typename T> FMT_HD inline void write_arg_default(fmt_buf &out, T arg) {
  using U = std::decay_t<T>;
  if constexpr (std::same_as<U, bool>) {
    out.push_str(arg ? "true" : "false");
  } else if constexpr (std::same_as<U, char>) {
    out.push(arg);
  } else if constexpr (std::integral<U>) {
    write_decimal(out, arg);
  } else if constexpr (std::floating_point<U>) {
    if constexpr (Specs) write_float_rt<Specs == 2>(out, arg, format_spec{}, 'g', 0, -1); // shortest
    else write_float_default(out, arg);
  } else if constexpr (c_string<U>) {
    out.push_str(arg ? arg : "(null)"); // as fmt::printf; fmt::format throws (README)
  } else if constexpr (is_complex<U>) {
    write_complex(out, arg, [](fmt_buf &o, auto v, bool) { write_arg_default<Specs>(o, v); });
  } else {
    out.push_str("0x");
    write_uint_direct<16>(out, reinterpret_cast<std::uintptr_t>(arg));
  }
}
// ── end: written this way for GPU register pressure ───────────────────────


// Workaround for clang-OMP-CUDA -O0 codegen bug: bundle two trailing
// by-value scalar ints into a struct so dispatch_arg / write_arg_rt can
// receive them via reference. Two trailing by-value ints on a function
// called from inside the dispatch_pack lambda triggers alloca aliasing
// at -O0.
struct dyn_args { int w; int p; };

// Format one argument with runtime spec — dispatches based on type + etype.
// No fmt_buf temporaries for bool/char/string; writes directly to out.
template <bool Exact, typename T>
FMT_HD inline void write_arg_rt(fmt_buf &out, T arg, const format_spec &spec, const dyn_args &dyn) {
  int dyn_w = dyn.w;
  int dyn_p = dyn.p;
  using U = std::decay_t<T>;

  if constexpr (std::same_as<U, bool>) {
    if (spec.type == '\0' || spec.type == 's') {
      const char *bs = arg ? "true" : "false";
      int blen = arg ? 4 : 5;
      apply_padding_data(out, bs, blen, blen, spec.fill, spec.align_or('<'), dyn_w);
      return;
    }
  }

  // Per-arg spec/type compatibility is enforced at consteval (see
  // spec_compatible_with_arg), so each `if constexpr` branch below covers
  // every (U, etype) pair that can actually reach this point.
  if constexpr (c_string<U>) {
    if (spec.type != 'p') { // {:p} prints the address: falls through below
      const char *str = arg ? arg : "(null)"; // as fmt::printf; fmt::format throws (README)
      if (dyn_w <= 0 && dyn_p < 0) { out.push_str(str); return; }
      int cols = 0;
      int slen = str_width(str, dyn_p, cols);
      apply_padding_data(out, str, slen, cols, spec.fill, spec.align_or('<'), dyn_w);
      return;
    }
  }
  if constexpr (std::is_pointer_v<U> || std::is_null_pointer_v<U>) {
    int content_start = out.len;
    write_uint_raw<16>(out.data, out.len, fmt_buf::cap,
                       reinterpret_cast<std::uintptr_t>(arg));
    pad_in_place(out, content_start, '\0', "0x", 2, 0,
                 spec.fill, spec.align_or('>'), dyn_w);
  } else if constexpr (std::floating_point<U>) {
    write_float_rt<Exact>(out, arg, spec, effective_type<U>(spec.type), dyn_w, dyn_p);
  } else if constexpr (is_complex<U>) {
    // As {fmt}: the spec but its layout applies to each part, the imaginary
    // one with '+' (instead of its sign); the layout pads the whole value,
    // as a string.
    format_spec part_spec = spec;
    part_spec.fill = fill_char{};
    part_spec.align = 0;
    part_spec.zero_pad = false;
    int content_start = out.len;
    write_complex(out, arg, [&](fmt_buf &o, auto v, bool after_plus) {
      format_spec s = part_spec;
      if (after_plus) s.sign = '\0';
      write_float_rt<Exact>(o, v, s, effective_type<decltype(v)>(s.type), 0, dyn_p);
    });
    fill_char fill = spec.fill;
    char align = spec.align_or('<');
    if (spec.zero_pad && !spec.align) { fill.data[0] = '0'; align = '>'; }
    pad_in_place(out, content_start, '\0', nullptr, 0, 0, fill, align, dyn_w);
  } else if constexpr (std::integral<U>) {
    char etype = effective_type<U>(spec.type);
    if (etype == 'c') {
      char ch = static_cast<char>(arg);
      apply_padding_data(out, &ch, 1, 1, spec.fill, spec.align_or('<'), dyn_w);
    } else {
      write_int_rt(out, arg, spec, etype, dyn_w);
    }
  }
}

// ============================================================
// Runtime pack dispatch + format loop
// ============================================================
// dispatch_pack folds over the args pack directly.
template <typename F, typename... Args>
FMT_HD inline void dispatch_pack(int idx, F &&fn, Args &&... args) {
  int i = 0;
  (((i++ == idx) ? (fn(args), void()) : void()), ...);
}

template <typename... Args>
FMT_HD inline void resolve_int_arg(int idx, int &out, Args&&... args) {
  dispatch_pack(idx,
    [&out](auto val) {
      if constexpr (std::integral<std::decay_t<decltype(val)>>)
        out = static_cast<int>(val);
    }, args...);
}

template <typename... Args>
FMT_HD inline dyn_args resolve_dyn_args(const format_spec &spec, Args&&... args) {
  dyn_args dyn{spec.width, spec.precision};
  if (spec.width_arg >= 0) resolve_int_arg(spec.width_arg, dyn.w, args...);
  if (spec.prec_arg >= 0) resolve_int_arg(spec.prec_arg, dyn.p, args...);
  return dyn;
}

// Copy str[from, to) unescaping "{{" and "}}". Pointer-based: GCC's
// -Warray-bounds misjudged the index form as possibly negative.
FMT_HD inline void write_literal_segment(fmt_buf &out, const char *str, int from, int to) {
  for (const char *p = str + from, *end = str + to; p < end; p++) {
    if ((*p == '{' || *p == '}') && p + 1 < end && p[1] == *p) p++;
    out.push(*p);
  }
}

// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
// Forward decl: the format loop is needed by dispatch_arg (for formatter
// inner sub-strings) but its definition wants dispatch_arg.
template <int Specs, typename... Args>
FMT_HD inline void format_rt(fmt_buf &out, const char *fmt, int fmt_len, Args... args);

// Per-arg dispatch. Primitives use the spec-aware writers; formatter args
// recurse into format_rt on the formatter's inner format string + values.
// if constexpr: each arg instantiates only its branch (formatter<T> is
// undefined for a primitive T).
template <int Specs, typename... Args>
FMT_HD inline void dispatch_arg(fmt_buf &out, int idx, bool has_spec,
                         const format_spec &spec, const dyn_args &dyn,
                         Args&&... args) {
  dispatch_pack(idx,
    [&]<typename T>(T arg) {
      if constexpr (sycl_printable<std::decay_t<T>>) {
        if constexpr (Specs) {
          if (has_spec) write_arg_rt<Specs == 2>(out, arg, spec, dyn);
          else write_arg_default<Specs>(out, arg);
        } else {
          write_arg_default<0>(out, arg); // never instantiates write_arg_rt
        }
      } else {
        // has_formatter<T>: a spec on a custom arg is rejected at compile
        // time (spec_compatible_with_arg); walk the formatter's own string.
        auto inner = ::ffmt::formatter<std::decay_t<T>>::format(arg);
        using inner_t = decltype(inner);
        // nvcc: the constant expressions read the static member, since a
        // constexpr local is rejected there
        // (toolchain_bugs/nvcc_constexpr_local_in_nested_lambda.cpp); the
        // run-time walk reads the local copy, since device code cannot take
        // the address of a host static.
        constexpr auto f = inner_t::format_string;
        constexpr int n = static_cast<int>(flen(f));
        std::apply(
            [&](auto... vs) {
              constexpr int specs = spec_level<std::decay_t<decltype(vs)>...>(inner_t::format_string.data, n);
              if constexpr (specs) validate_format<std::decay_t<decltype(vs)>...>(inner_t::format_string.data, n);
              format_rt<specs>(out, f.data, n, vs...);
            },
            inner.values);
      }
    }, args...);
}

// The format loop, for print's format string and a formatter's: parses the
// (compile-time validated) string at run time and dispatches each
// placeholder to dispatch_arg. Without Specs, its code generation stays
// independent of spec support (no parse_spec, no write_arg_rt).
template <int Specs, typename... Args>
FMT_HD inline void format_rt(fmt_buf &out, const char *fmt, int fmt_len, Args... args) {
  int pos = 0;
  int auto_idx = 0;
  while (auto ph = find_placeholder(fmt, fmt_len, pos)) {
    write_literal_segment(out, fmt, pos, static_cast<int>(ph->open));
    if constexpr (Specs) {
      int idx = (ph->index >= 0) ? ph->index : auto_idx;
      format_spec spec = parse_spec(fmt, static_cast<int>(ph->spec_beg),
                                    static_cast<int>(ph->close),
                                    ph->index < 0 ? auto_idx + 1 : -1);
      if (ph->index < 0) auto_idx += 1 + spec.dyn_count;
      dyn_args dyn = resolve_dyn_args(spec, args...);
      dispatch_arg<Specs>(out, idx, ph->has_spec && ph->close > ph->spec_beg, spec, dyn, args...);
    } else {
      int idx = (ph->index >= 0) ? ph->index : auto_idx++;
      format_spec empty{};
      dyn_args dyn{0, -1};
      dispatch_arg<0>(out, idx, /*has_spec*/ false, empty, dyn, args...);
    }
    pos = static_cast<int>(ph->close) + 1;
  }
  write_literal_segment(out, fmt, pos, fmt_len);
}
// ── end: written this way for GPU register pressure ───────────────────────

// Where a cut before data[n] goes so that it splits no UTF-8 code point:
// back over continuation bytes to the code point's first byte.
FMT_HD inline int code_point_start(const char *data, int n) {
  for (int k = 0; k < 3 && n > 0 && (static_cast<unsigned char>(data[n]) & 0xC0) == 0x80; k++) n--;
  return n;
}

// Escape % → %% in place. Required for backends whose emit syscall is a
// printf-family function (CUDA's vprintf interprets %); harmless to skip
// when emit is a verbatim writer like fputs. Lives outside flush_buf so
// custom FFMT_EMIT_BUFFER overrides can opt into it if they need it.
//
// When the escaped text no longer fits, it is cut as end_line cuts: the
// longest prefix whose escaped form fits with a '~' (a '%' is never split
// from its twin, nor a code point), and a trailing '\n' from println
// survives the cut.
FMT_HD inline void escape_percent_inplace(fmt_buf &out) {
  bool nl = out.len > 0 && out.data[out.len - 1] == '\n';
  int body = out.len - nl;
  int room = fmt_buf::cap - 1 - nl;
  int src_n = 0, dst_n = 0;
  while (src_n < body) {
    int w = (out.data[src_n] == '%') ? 2 : 1;
    if (dst_n + w > room) break;
    dst_n += w;
    src_n++;
  }
  bool cut = src_n < body;
  if (cut) { // room for the '~'
    while (dst_n > room - 1) dst_n -= (out.data[--src_n] == '%') ? 2 : 1;
    int start = code_point_start(out.data, src_n); // continuation bytes: 1 each
    dst_n -= src_n - start;
    src_n = start;
  } else if (dst_n == src_n) return; // no '%'
  // Expand right-to-left. dst - src equals the number of '%' still to the
  // left, so it never goes negative: no unread byte is overwritten.
  for (int s = src_n - 1, d = dst_n - 1; s >= 0; s--) {
    char c = out.data[s];
    out.data[d--] = c;
    if (c == '%') out.data[d--] = '%';
  }
  out.len = dst_n;
  if (cut) out.data[out.len++] = '~';
  if (nl) out.data[out.len++] = '\n';
}

// A line has cap - 1 bytes, println's '\n' included, so that its '\0'
// fits. A longer one is cut to end in '~', never inside a UTF-8 code point.
// The writers stop at cap, past the room: a len beyond it means a cut.
// The cut out of line: inlined, it made print_rt too big to inline into the
// kernel, which then kept print_string in private memory (sm_80: +16 B for
// "{}{}\n" of a double; a room passed at run time did the same).
template <int Room> [[gnu::noinline]] FMT_HD inline void cut_line(fmt_buf &out) {
  int n = code_point_start(out.data, Room - 1); // data[Room - 1] gives way to '~'
  out.data[n] = '~';
  out.len = n + 1;
}
template <bool Newline> FMT_HD inline void end_line(fmt_buf &out) {
  constexpr int room = fmt_buf::cap - 1 - Newline;
  if (out.len > room) cut_line<room>(out);
  if constexpr (Newline) out.data[out.len++] = '\n';
}

// Flush buf: null-terminate and hand the bytes to FFMT_EMIT_BUFFER.
// The default macro selects the right syscall per backend; users can override
// to point at OpenMP, an instrumented stream, etc. The `escape_pct` flag is
// honored by the default ACPP emit (CUDA vprintf), ignored otherwise.
FMT_HD inline void flush_buf(fmt_buf &out, bool escape_pct = true) {
  out.data[out.len] = '\0';
  FFMT_EMIT_BUFFER(out, escape_pct);
}

// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
// One print: the buffer, format_rt (with spec support where the format
// string has specs), '\n' for println, the emit. Out of line, the
// arguments by value: inlined, its buffer joined the caller's frame (OpenMP
// regions: +32 bytes of private memory); by reference, the caller kept the
// arguments in memory.
// icpx OpenMP host pass: never inlined. Intel's OpenMP lowering
// (VPOParoptPass) takes seconds per `target teams distribute parallel for`
// region once a print's body is inlined into its host version (4 regions
// of one print: 22 s, against 0.2 s for a call; 39 min for id 109's build).
#if defined(FFMT_ICPX_OMP) && !defined(__SPIR__) && !defined(__SPIRV__)
  #define FFMT_PRINT_RT_NOINLINE [[gnu::noinline]]
#else
  #define FFMT_PRINT_RT_NOINLINE
#endif
template <bool Newline, int Specs, sycl_formattable... Args>
FFMT_PRINT_RT_NOINLINE FMT_HD inline void print_rt(const print_string<std::type_identity_t<Args>...> &ps, Args... args) {
  fmt_buf out;
  if constexpr (Specs) format_rt<Specs, Args &...>(out, ps.str, ps.len, args...);
  else format_rt<0>(out, ps.str, ps.len, args...);
  end_line<Newline>(out);
  flush_buf(out, ps.needs_pct_escape);
}
// ── end: written this way for GPU register pressure ───────────────────────
} // namespace buffer_path

#endif // FFMT_BUFFER_PATH

} // namespace detail


// ============================================================
// formatter_expand — splice user `formatter<T>` results into
// the parent format string + arg pack at compile time.
// Specifiers path only: the buffer path dispatches formatter
// args at runtime inside buffer_path::dispatch_arg, so this
// machinery would be dead weight there.
// ============================================================

#if !FFMT_BUFFER_PATH
namespace detail {
namespace formatter_expand {

// One round of splicing: each custom-formatter argument is replaced by its
// inner format string and its values. The spliced string uses explicit
// indices into the flattened value list, so positional and repeated
// placeholders keep pointing at the right values ("{1} {0}" and "({1}, {0})"
// both work). Custom values left over are spliced by the next print<>.
template <typename T>
inline constexpr auto inner_format_string =
    decltype(formatter<std::decay_t<T>>::format(std::declval<T>()))::format_string;

template <typename T> consteval size_t n_values() {
  if constexpr (sycl_printable<T>) return 1;
  else return std::tuple_size_v<decltype(formatter<T>::format(std::declval<T>()).values)>;
}

struct splice_arg {
  size_t base = 0;             // index of its first value in the flattened list
  const char *inner = nullptr; // custom formatter's format string,
  int len = -1;                // or len < 0 for a printable value
};

template <typename T> consteval splice_arg splice_arg_of(size_t base) {
  if constexpr (sycl_printable<T>) return {base};
  else return {base, inner_format_string<T>.data, static_cast<int>(flen(inner_format_string<T>))};
}

template <typename... Args> struct splice_table {
  splice_arg a[sizeof...(Args)];
  consteval splice_table() {
    size_t base = 0, i = 0;
    ((a[i++] = splice_arg_of<Args>(base), base += n_values<Args>()), ...);
  }
};

// Writes (out != nullptr) or measures the spliced format string.
template <typename... Args> consteval size_t splice(char *out, const char *s, int len) {
  constexpr splice_table<Args...> tab;
  size_t op = 0;
  auto put = [&](char c) { if (out) out[op] = c; op++; };
  auto copy = [&](const char *b, const char *e) { while (b < e) put(*b++); };
  // Copies text, rewriting each placeholder's index i to base + i.
  auto reindex = [&](const char *t, int n, size_t base, auto &&on_arg) {
    int pos = 0, auto_idx = 0;
    for (auto ph = find_placeholder(t, n, 0); ph;
         ph = find_placeholder(t, n, pos)) {
      copy(t + pos, t + ph->open);
      on_arg(static_cast<size_t>(ph->index < 0 ? auto_idx++ : ph->index), base,
             t + (ph->has_spec ? ph->spec_beg - 1 : ph->close), t + ph->close);
      pos = static_cast<int>(ph->close) + 1;
    }
    copy(t + pos, t + n);
  };
  auto placeholder = [&](size_t i, size_t base, const char *spec, const char *spec_end) {
    char d[20];
    int k = 0;
    for (size_t v = base + i; k == 0 || v; v /= 10) d[k++] = static_cast<char>('0' + v % 10);
    put('{');
    while (k) put(d[--k]);
    copy(spec, spec_end); // ":spec" or nothing
    put('}');
  };
  reindex(s, len, 0, [&](size_t i, size_t, const char *spec, const char *spec_end) {
    const splice_arg &a = tab.a[i];
    // len, not a null test: GCC rejects comparing a variable template's
    // address with null in a constant expression.
    if (a.len < 0) placeholder(0, a.base, spec, spec_end);
    else reindex(a.inner, a.len, a.base, placeholder);
  });
  return op;
}

template <fixed_string Fmt, typename... Args> consteval auto splice_format() {
  fixed_string<splice<Args...>(nullptr, Fmt.data, static_cast<int>(flen(Fmt))) + 1> r{};
  splice<Args...>(r.data, Fmt.data, static_cast<int>(flen(Fmt)));
  return r;
}

template <typename T> constexpr auto values_of(T arg) {
  if constexpr (sycl_printable<T>) return std::tuple<T>{arg};
  else return formatter<T>::format(arg).values;
}

} // namespace formatter_expand

template <fixed_string Fmt> consteval auto append_newline() {
  fixed_string<flen(Fmt) + 2> r;
  for (size_t i = 0; i < flen(Fmt); i++) r.data[i] = Fmt[i];
  r.data[flen(Fmt)] = '\n';
  return r;
}
} // namespace detail
#endif // !FFMT_BUFFER_PATH


// ============================================================
// Public API
// ============================================================

#if !FFMT_BUFFER_PATH

// Specifiers path (DPC++, icpx OpenMP): the format string becomes the printf
// format, which must be a compile-time constant, so it is an NTTP and the
// public entry point a function template parameterized on it. The
// FFMT_PRINT macro hides the angle-bracket call shape.
template <detail::fixed_string Fmt, sycl_formattable... Args>
inline void print(Args... args) {
  // Validated first, so that a bad index fails here, not inside the splicer.
  detail::validate_format<std::decay_t<Args>...>(Fmt.data, static_cast<int>(detail::flen(Fmt)));
  if constexpr ((detail::sycl_printable<std::decay_t<Args>> && ...)) {
    detail::specifiers_path::print<Fmt>(args...);
  } else { // splice the custom formatters in (compile time) and print that
    auto values = std::tuple_cat(detail::formatter_expand::values_of(args)...);
    std::apply(
        [](auto &...vs) {
          print<detail::formatter_expand::splice_format<Fmt, std::decay_t<Args>...>()>(vs...);
        },
        values);
  }
}

template <detail::fixed_string Fmt, sycl_formattable... Args>
inline void println(Args... args) {
  print<detail::append_newline<Fmt>()>(args...);
}

#else // FFMT_BUFFER_PATH

// Buffer path: the value-style public API
//   ffmt::println("…", args…)
// for both primitive and formatter args. The format literal is captured by
// print_string's consteval ctor (so no NTTP at the call site). format_rt
// dispatches primitive args to the spec-aware writers; formatter args
// recurse into it on the formatter's sub-format-string.
// ── begin: written this way for GPU register pressure ─────────────────────
// Shorter forms print the same but grew kernels in the CI resources check
// (registers, private memory, spills; test/resource_usage.py). Measure
// before changing.
// Always inlined, so that ps.specs folds where ps is a constant: a
// print<double> function would be shared by every print with one double
// argument, and a print without specs would bring format_rt<1> along (and
// one without float digits exact_decimal, with format_rt<2>).
template <sycl_formattable... Args>
FMT_HD [[gnu::always_inline]] inline void print(const detail::print_string<std::type_identity_t<Args>...> &ps, Args... args) {
  if (ps.specs == 2) detail::buffer_path::print_rt<false, 2, Args...>(ps, args...);
  else if (ps.specs == 1) detail::buffer_path::print_rt<false, 1, Args...>(ps, args...);
  else detail::buffer_path::print_rt<false, 0, Args...>(ps, args...);
}

template <sycl_formattable... Args>
FMT_HD [[gnu::always_inline]] inline void println(const detail::print_string<std::type_identity_t<Args>...> &ps, Args... args) {
  if (ps.specs == 2) detail::buffer_path::print_rt<true, 2, Args...>(ps, args...);
  else if (ps.specs == 1) detail::buffer_path::print_rt<true, 1, Args...>(ps, args...);
  else detail::buffer_path::print_rt<true, 0, Args...>(ps, args...);
}
// ── end: written this way for GPU register pressure ───────────────────────

#endif // FFMT_BUFFER_PATH

} // namespace ffmt

// ============================================================
// Built-in formatter specializations for SYCL types
// ============================================================
// Only enabled when <sycl/sycl.hpp> is in play (skips host-only coverage builds
// which include the header without SYCL).

#if defined(FFMT_ACPP) || defined(FFMT_DPCPP)

namespace ffmt {
namespace detail {

// The format of a sycl::range ("{}x{}") or sycl::id ("({}, {})") of N <= 3
// dimensions, and its formatted value.
template <int N, bool Id> consteval auto dims_fmt() {
  constexpr int n = Id ? 4 * N - 1 : 3 * N - 1; // a prefix, then for an id ')'
  fixed_string<n + 1 + Id> r{};
  for (int i = 0; i < n; i++) r.data[i] = (Id ? "({}, {}, {}" : "{}x{}x{}")[i];
  if (Id) r.data[n] = ')';
  return r;
}

template <bool Id, typename V, size_t... Is>
constexpr auto format_dims(const V &v, std::index_sequence<Is...>) {
  return formatted<dims_fmt<static_cast<int>(sizeof...(Is)), Id>(), std::decay_t<decltype(v[Is])>...>{{v[Is]...}};
}

} // namespace detail

// sycl::range<N> -> "AxBxC"
template <int N> struct formatter<::sycl::range<N>> {
  static constexpr auto format(::sycl::range<N> r) {
    return detail::format_dims<false>(r, std::make_index_sequence<N>{});
  }
};

// sycl::id<N> -> "(A, B, C)"
template <int N> struct formatter<::sycl::id<N>> {
  static constexpr auto format(::sycl::id<N> id) {
    return detail::format_dims<true>(id, std::make_index_sequence<N>{});
  }
};

// sycl::item<N, WithOffset> -> "item(global=(...), range=...)" — recursively
// resolved through the formatters for sycl::id and sycl::range. The second
// template parameter exists in both DPC++ and ACPP; a single specialization
// covers both backends and both WithOffset values.
template <int N, bool WithOffset>
struct formatter<::sycl::item<N, WithOffset>> {
  static constexpr auto format(::sycl::item<N, WithOffset> it) {
    return formatted<detail::fixed_string{"item(global={}, range={})"},
                     ::sycl::id<N>, ::sycl::range<N>>{
      {it.get_id(), it.get_range()}
    };
  }
};

// sycl::nd_item<N> -> "nd_item(global=..., local=..., range=...)"
template <int N>
struct formatter<::sycl::nd_item<N>> {
  static constexpr auto format(::sycl::nd_item<N> nd) {
    return formatted<detail::fixed_string{"nd_item(global={}, local={}, range={})"},
                     ::sycl::id<N>, ::sycl::id<N>, ::sycl::range<N>>{
      {nd.get_global_id(), nd.get_local_id(), nd.get_global_range()}
    };
  }
};

} // namespace ffmt

#endif // FFMT_ACPP || FFMT_DPCPP

#if !FFMT_BUFFER_PATH
namespace ffmt {
// std::complex on the specifiers path: plain "{}" only, one layout with %g,
// not {fmt}'s value-dependent layout and shortest digits (README, Backend
// differences). The buffer path prints it itself (write_complex).
template <typename T>
  requires std::same_as<T, float> || std::same_as<T, double>
struct formatter<std::complex<T>> {
  static constexpr auto format(std::complex<T> c) {
    return formatted<"({:g}{:+g}i)", T, T>{{c.real(), c.imag()}};
  }
};
} // namespace ffmt
#endif

// Convenience macro — nicer syntax without explicit template angle brackets
#if FFMT_BUFFER_PATH
#define FFMT_PRINT(fmtstr, ...) ::ffmt::print(fmtstr __VA_OPT__(,) __VA_ARGS__)
#define FFMT_PRINTLN(fmtstr, ...) ::ffmt::println(fmtstr __VA_OPT__(,) __VA_ARGS__)
#else
#define FFMT_PRINT(fmtstr, ...) ::ffmt::print<fmtstr>(__VA_ARGS__)
#define FFMT_PRINTLN(fmtstr, ...) ::ffmt::println<fmtstr>(__VA_ARGS__)
#endif
