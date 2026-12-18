#ifndef TEST_INC
#define TEST_NAME formatter
#define TEST_INC "test_formatter.cpp"

#include "capture.hpp" // pulls in <fmt/format.h> and ffmt/base.hpp

// Custom types with formatters, for the customization point.
// Specializations must be visible before the test body is included.
namespace test_fmt {
struct point { int x; int y; };
struct boxed { int v; };
struct swapped { int x; int y; };          // formatter uses positional indices
struct segment { point a; point b; };      // formatter values are custom types
struct spec_pair { unsigned a; unsigned b; };
struct meters { double v; };               // formatter asks for float digits
}

template <>
struct fmt::formatter<test_fmt::point> {
  constexpr auto parse(fmt::format_parse_context& ctx) { return ctx.begin(); }
  auto format(const test_fmt::point& p, fmt::format_context& ctx) const {
    return fmt::format_to(ctx.out(), "({}, {})", p.x, p.y);
  }
};
template <>
struct fmt::formatter<test_fmt::boxed> {
  constexpr auto parse(fmt::format_parse_context& ctx) { return ctx.begin(); }
  auto format(const test_fmt::boxed& b, fmt::format_context& ctx) const {
    return fmt::format_to(ctx.out(), "[{}]", b.v);
  }
};

template <>
struct fmt::formatter<test_fmt::swapped> {
  constexpr auto parse(fmt::format_parse_context& ctx) { return ctx.begin(); }
  auto format(const test_fmt::swapped& p, fmt::format_context& ctx) const {
    return fmt::format_to(ctx.out(), "({1}, {0})", p.x, p.y);
  }
};
template <>
struct fmt::formatter<test_fmt::segment> {
  constexpr auto parse(fmt::format_parse_context& ctx) { return ctx.begin(); }
  auto format(const test_fmt::segment& g, fmt::format_context& ctx) const {
    return fmt::format_to(ctx.out(), "{}->{}", g.a, g.b);
  }
};
template <>
struct fmt::formatter<test_fmt::spec_pair> {
  constexpr auto parse(fmt::format_parse_context& ctx) { return ctx.begin(); }
  auto format(const test_fmt::spec_pair& p, fmt::format_context& ctx) const {
    return fmt::format_to(ctx.out(), "[{:x}|{:>5}]", p.a, p.b);
  }
};
template <>
struct fmt::formatter<test_fmt::meters> {
  constexpr auto parse(fmt::format_parse_context& ctx) { return ctx.begin(); }
  auto format(const test_fmt::meters& m, fmt::format_context& ctx) const {
    return fmt::format_to(ctx.out(), "{:.2f} m", m.v);
  }
};

template <>
struct ffmt::formatter<test_fmt::point> {
  static constexpr auto format(test_fmt::point p) {
    return formatted<detail::fixed_string{"({}, {})"}, int, int>{ {p.x, p.y} };
  }
};
template <>
struct ffmt::formatter<test_fmt::boxed> {
  static constexpr auto format(test_fmt::boxed b) {
    return formatted<detail::fixed_string{"[{}]"}, int>{ {b.v} };
  }
};

template <>
struct ffmt::formatter<test_fmt::swapped> {
  static constexpr auto format(test_fmt::swapped p) {
    return formatted<detail::fixed_string{"({1}, {0})"}, int, int>{ {p.x, p.y} };
  }
};
template <>
struct ffmt::formatter<test_fmt::segment> {
  static constexpr auto format(test_fmt::segment g) {
    return formatted<detail::fixed_string{"{}->{}"}, test_fmt::point, test_fmt::point>{ {g.a, g.b} };
  }
};
template <>
struct ffmt::formatter<test_fmt::spec_pair> {
  static constexpr auto format(test_fmt::spec_pair p) {
    return formatted<detail::fixed_string{"[{:x}|{:>5}]"}, unsigned, unsigned>{ {p.a, p.b} };
  }
};
template <>
struct ffmt::formatter<test_fmt::meters> {
  static constexpr auto format(test_fmt::meters m) {
    return formatted<detail::fixed_string{"{:.2f} m"}, double>{ {m.v} };
  }
};

#include "test_body.inc"
#else

// Custom non-SYCL formatter.
RUN(PRINTLN("p = {}", test_fmt::point{1, 2}));
RUN(PRINTLN("b = {}", test_fmt::boxed{42}));

// Mixed primitive + custom (auto-indexed) — exercises the splicer with
// non-trivial Fmt2 expansion and the runtime args-tuple flatten.
RUN(PRINTLN("step {} of {}: p={}", 3, 100, test_fmt::point{4, 8}));

// All-primitive path on the same entry point — should bypass expansion
RUN(PRINTLN("plain {} works too", 42));

// PRINT (no newline) variant
RUN(PRINT("[{}]\n", test_fmt::point{0, 0}));

// Indices are renumbered when a formatter is spliced in, so positional
// indices work in formatter strings and in the outer string (the specifiers
// path printed "(2, 1) (2, 1)" for the first case and rejected the others).
RUN(PRINTLN("{} {}", test_fmt::swapped{1, 2}, test_fmt::swapped{3, 4}));
RUN(PRINTLN("{1} then {0}", test_fmt::point{1, 2}, test_fmt::boxed{3}));
RUN(PRINTLN("{0} {0} {1}", test_fmt::boxed{7}, 5));
// Nested: the formatter's values are themselves custom types.
RUN(PRINTLN("seg {} n={}", test_fmt::segment{{1, 2}, {3, 4}}, 9));
RUN(PRINTLN("spec = {}", test_fmt::spec_pair{255u, 255u}));
// The formatter's string asks for float digits and the outer one does not:
// each decides for itself whether exact digits are compiled in.
RUN(PRINTLN("d = {}", test_fmt::meters{1.5}));
RUN(PRINTLN("{:>6} {}", 2.5, test_fmt::meters{0.3}));

#endif
