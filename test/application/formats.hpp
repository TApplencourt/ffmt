#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <iterator>

#if defined(__clang__) || defined(__CUDACC__) || defined(__HIPCC__)
#define APP_UNROLL _Pragma("unroll")
#else
#define APP_UNROLL
#endif

namespace app {

// APP_KERNEL is the kernel's header (Makefile.id). Its State is a per-thread
// local pack: the driver stores components in global SoA arrays, loads
// input_count components, and stores output_count components.
#include APP_KERNEL

static_assert(input_count <= std::size(State{}.v) && output_count <= std::size(State{}.v));

}  // namespace app

#undef APP_UNROLL

// Each case is one record, written once as P(printf's format, ffmt's, args):
// APP_PRINT prints it, APP_EXPECT computes on the host what the method
// prints, snprintf for printf and the pinned {fmt} for ffmt.
#if APP_FORMAT_CASE == 0
#define APP_RECORD(P, s, i) P("APP id=%d\n", "APP id={}\n", i)
#elif APP_FORMAT_CASE == 1
#define APP_RECORD(P, s, i) \
  P("APP id=%d value=%.17g\n", "APP id={} value={}\n", i, (s).v[app::diagnostic_index])
#elif APP_FORMAT_CASE == 2
#define APP_RECORD(P, s, i) \
  P("APP id=%d value=%.6e\n", "APP id={} value={:.6e}\n", i, (s).v[app::diagnostic_index])
#else
#define APP_RECORD(P, s, i) APP_MULTI(P, s, i)
#endif

#if defined(__CUDA_ARCH__) || defined(__HIP_DEVICE_COMPILE__) || defined(__SYCL_DEVICE_ONLY__)
#define APP_EXPECT(native, formatted, ...) (-1)
#elif APP_METHOD == 2
#define FMT_HEADER_ONLY
#include <fmt/format.h>
#define APP_EXPECT(native, formatted, ...) \
  static_cast<int>(fmt::format_to_n(dst, cap, formatted, __VA_ARGS__).size)
#else
#define APP_EXPECT(native, formatted, ...) std::snprintf(dst, cap, native, __VA_ARGS__)
#endif

namespace app {

APP_HD inline void emit_record(const State &s, int i) { APP_RECORD(APP_PRINT, s, i); }

inline int expected_record(char *dst, std::size_t cap, const State &s, int i) {
  return APP_RECORD(APP_EXPECT, s, i);
}

} // namespace app
