#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>

#if defined(__clang__) || defined(__CUDACC__) || defined(__HIPCC__)
#define APP_UNROLL _Pragma("unroll")
#else
#define APP_UNROLL
#endif

namespace app {

// This is a per-thread local pack. The driver stores components in global SoA
// arrays, loads input_count components, and stores output_count components.
inline constexpr int state_capacity = APP_KERNEL == 2 ? 37 : (APP_KERNEL == 4 ? 60 : 16);
struct State { double v[state_capacity]; };

#if APP_KERNEL == 0
#include "kernels/warpx_boris.hpp"
#elif APP_KERNEL == 1
#include "kernels/mfem_jacobi.hpp"
#elif APP_KERNEL == 2
#include "kernels/quda_gauge.hpp"
#elif APP_KERNEL == 3
#include "kernels/dftfe_density.hpp"
#elif APP_KERNEL == 4
#include "kernels/lammps_snap.hpp"
#else
#error "Unknown APP_KERNEL."
#endif

static_assert(input_count <= state_capacity && output_count <= state_capacity);

}  // namespace app

#undef APP_UNROLL

#if APP_FORMAT_CASE == 1 && !defined(__CUDA_ARCH__) && \
    !defined(__HIP_DEVICE_COMPILE__) && !defined(__SYCL_DEVICE_ONLY__)
#define FMT_HEADER_ONLY
#include <fmt/format.h>
#include <bit>
#include <charconv>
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
#if APP_FORMAT_CASE == 1 && (defined(__CUDA_ARCH__) || \
    defined(__HIP_DEVICE_COMPILE__) || defined(__SYCL_DEVICE_ONLY__))
    (void)dst; (void)cap; (void)s; (void)i;
    return -1;
#elif APP_FORMAT_CASE == 1
    const double value = selected_value(s);
    std::string rendered = fmt::format("APP id={} value={}\n", i, value);
    const std::string marker = " value=";
    size_t begin = rendered.find(marker);
    if (begin == std::string::npos || rendered.back() != '\n')
      throw std::runtime_error("Unexpected pinned fmt default-double record");
    begin += marker.size();
    std::string decimal = rendered.substr(begin, rendered.size() - begin - 1);
    double parsed = 0;
    auto result = std::from_chars(decimal.data(), decimal.data() + decimal.size(), parsed,
                                  std::chars_format::general);
    if (result.ec != std::errc{} || result.ptr != decimal.data() + decimal.size() ||
        std::bit_cast<uint64_t>(parsed) != std::bit_cast<uint64_t>(value))
      throw std::runtime_error("Default GPU double does not round-trip to actual GPU bits");
    if (rendered.size() >= cap)
      throw std::runtime_error("Default GPU record exceeds validation buffer");
    std::memcpy(dst, rendered.data(), rendered.size());
    return static_cast<int>(rendered.size());
#else
    (void)dst; (void)cap; (void)s; (void)i;
    return -1;
#endif
  } else if constexpr (format_case == 2) {
    return std::snprintf(dst, cap, "APP id=%d value=%.6e\n", i, selected_value(s));
  } else {
    return expected_multi(dst, cap, s, i);
  }
}

} // namespace app
