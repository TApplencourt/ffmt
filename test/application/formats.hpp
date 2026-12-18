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

// The shortest case's reference is the pinned {fmt}, on the host.
#if APP_FORMAT_CASE == 1 && !defined(__CUDA_ARCH__) && \
    !defined(__HIP_DEVICE_COMPILE__) && !defined(__SYCL_DEVICE_ONLY__)
#define APP_HOST_FMT
#define FMT_HEADER_ONLY
#include <fmt/format.h>
#endif

namespace app {

inline constexpr int format_case = APP_FORMAT_CASE;
APP_HD inline double selected_value(const State &s) {
  return s.v[diagnostic_index];
}

APP_HD inline void emit_record(const State &s, int i) {
  if constexpr (format_case == 0) {
    APP_PRINT("APP id=%d\n", "APP id={}\n", i);
  } else if constexpr (format_case == 1) {
    APP_PRINT("APP id=%d value=%.6e\n", "APP id={} value={}\n", i,
              selected_value(s));
  } else if constexpr (format_case == 2) {
    APP_PRINT("APP id=%d value=%.6e\n", "APP id={} value={:.6e}\n", i,
              selected_value(s));
  } else {
    emit_multi(s, i);
  }
}

inline int expected_record(char *dst, std::size_t cap, const State &s, int i) {
  if constexpr (format_case == 0) {
    return std::snprintf(dst, cap, "APP id=%d\n", i);
  } else if constexpr (format_case == 1) {
#ifdef APP_HOST_FMT
    return static_cast<int>(
        fmt::format_to_n(dst, cap, "APP id={} value={}\n", i, selected_value(s)).size);
#else
    return -1;
#endif
  } else if constexpr (format_case == 2) {
    return std::snprintf(dst, cap, "APP id=%d value=%.6e\n", i, selected_value(s));
  } else {
    return expected_multi(dst, cap, s, i);
  }
}

} // namespace app
