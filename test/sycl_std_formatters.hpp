#pragma once
// Host-side fmt::formatter specializations for SYCL composite types.
// Mirror exactly the device-side output produced by ffmt::formatter
// so test reference output (fmt::format) can be diffed against device output.
//
// Test-only — kept here, not in the main header, which does not depend on
// {fmt}.

#include <fmt/format.h>
#ifdef FFMT_REFERENCE_PASS
// The reference pass is host code built without SYCL (test_body.inc): these
// hold the values for it. An unnamed namespace: no clash with SYCL's own
// types in the device pass's object.
#include <cstddef>
namespace {
namespace sycl {
template <int N> struct range {
  size_t v[N];
  template <typename... I> range(I... i) : v{static_cast<size_t>(i)...} {}
  size_t operator[](int i) const { return v[i]; }
};
template <int N> struct id : range<N> { using range<N>::range; };
} // namespace sycl
} // namespace
#else
#include <sycl/sycl.hpp>
#endif

template <int N>
struct fmt::formatter<::sycl::range<N>> : fmt::formatter<std::string> {
  auto format(const ::sycl::range<N>& r, fmt::format_context& ctx) const {
    std::string s;
    for (int i = 0; i < N; i++) {
      if (i) s += 'x';
      s += std::to_string(r[i]);
    }
    return fmt::formatter<std::string>::format(s, ctx);
  }
};

template <int N>
struct fmt::formatter<::sycl::id<N>> : fmt::formatter<std::string> {
  auto format(const ::sycl::id<N>& id, fmt::format_context& ctx) const {
    std::string s = "(";
    for (int i = 0; i < N; i++) {
      if (i) s += ", ";
      s += std::to_string(id[i]);
    }
    s += ")";
    return fmt::formatter<std::string>::format(s, ctx);
  }
};
