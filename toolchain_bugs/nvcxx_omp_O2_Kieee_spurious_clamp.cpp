// nvc++ OpenMP offload, -O2 -Kieee: a clamp that should not fire does. In
// fmt_g, `if (prec > 1 << 30) prec = 1 << 30;` with prec 6: the device then
// prints all the digits of the double nearest 3.14, as with a precision of
// at least 51, and main reads back
// len=53 3.140000000000000124344978758017532527446746826171875 (exit 1).
//
// Reduced from ffmt's fmt_g, where #150 added that clamp: on the nvc++ -O2
// id (225), every double through fmt_g printed in all its digits (41 tests,
// e.g. {} of 3.14 and {:.40g} of 1/3). ffmt now clamps in fmt_g's caller.
// Same function as nvcxx_omp_O2_lost_assignment.cpp, but not the same
// reproducer: adding this clamp to that one hides its bug. Reduced with
// cvise, then by hand (each step checked UB-free as below).
//
// No undefined behavior that the tools see: warning-free with GCC 16 and
// clang 23 (-Wall -Wextra), clean under GCC 16 -O2
// -fsanitize=address,undefined and clang 23 -fsanitize=memory (-O0, -O1).
// With -Kieee, nvc++ -O0 and -O1 on the device, and -O2 on the host (-mp),
// print 3.14, exit 0, as does -O2 without -Kieee; -O2 and -O3 with -Kieee
// on the device exit 1. Without the clamp line, -O2 -Kieee prints 3.14. clang 23.1.6 (-fopenmp
// --offload-arch=sm_80 -O2) runs it: exit 0.
//
// Seen with nvc++ 26.11 (x86-64), on an A100 (-gpu=cc80).
//
//   nvc++ -std=c++20 -mp=gpu -gpu=cc80 -O2 -Kieee nvcxx_omp_O2_Kieee_spurious_clamp.cpp -o spurious_clamp
//   OMP_TARGET_OFFLOAD=MANDATORY ./spurious_clamp
//
// Expected: len=4 3.14, exit 0. nvc++ -O2 -Kieee: the line above, exit 1.
#include <cstdint>
#include <cstdio>
#include <cstring>
inline uint64_t pow10_u64(int n) {
  uint64_t p = 1;
  for (int i = 0; i < n; i++) p *= 10;
  return p;
}
int count_digits(uint64_t n) {
  int count = 1;
  while (n >= 10) { n /= 10; ++count; }
  return count;
}
struct fmt_buf {
  static constexpr int cap = 128;
  char data[cap + 32]{};
  int len = 0;
  void push(char c) { if (len < cap) data[len++] = c; }
  void push_n(char c, int n) { for (int i = 0; i < n && len < cap; i++) data[len++] = c; }
};
template <int LIMBS>
struct exact_decimal {
  uint32_t a[LIMBS];
  int n = 0;
  int k = 0;
  uint64_t ipart = 0;
  int int_digits = 0;
  int pos = 0;
  exact_decimal(double v) { init(v); }
  void init(double v) {
    n = k = int_digits = pos = 0;
    ipart = 0;
    uint64_t bits = __builtin_bit_cast(uint64_t, v);
    int be = static_cast<int>(bits >> 52) & 0x7FF;
    uint64_t m = bits & 0x000FFFFFFFFFFFFFULL;
    int e;
    if (be == 0) e = 1074;
    else { m |= 1ULL << 52; e = be - 1075; }
    if (m == 0) e = -1;
    else for (; e < 0 && !(m & 1); m >>= 1) e++;
    if (e < 0) {
      k = -e;
      uint64_t r = m;
      if (k < 64) { ipart = m >> k; r = m & ((1ULL << k) - 1); }
      n = (k + 31) / 32;
      for (int i = 0; i < n; i++) a[i] = 0;
      a[0] = static_cast<uint32_t>(r);
      if (n > 1) a[1] = static_cast<uint32_t>(r >> 32);
      int_digits = ipart ? count_digits(ipart) : 0;
    }
  }
  int next() {
    int j = pos++;
    if (j < int_digits)
      return static_cast<int>(ipart / pow10_u64(int_digits - 1 - j) % 10);
    if (k == 0) return 0;
    uint64_t carry = 0;
    for (int i = 0; i < n; i++) {
      uint64_t x = static_cast<uint64_t>(a[i]) * 10 + carry;
      a[i] = static_cast<uint32_t>(x);
      carry = x >> 32;
    }
    int li = k / 32, sh = k % 32;
    uint64_t w = a[li];
    if (li + 1 < n) w |= static_cast<uint64_t>(a[li + 1]) << 32;
    a[li] &= (1u << sh) - 1;
    return static_cast<int>(w >> sh) & 0xF;
  }
  bool rest_nonzero() const {
    for (int i = 0; i < n; i++)
      if (a[i]) return true;
    return false;
  }
};
struct digit_writer {
  fmt_buf &out;
  int first;
  digit_writer(fmt_buf &o) : out(o), first(o.len) {}
  void put(int d) { out.push(static_cast<char>('0' + d)); }
  bool round(int next_digit, bool sticky) {
    if (next_digit < 5 || sticky) return false;
    return true;
  }
};
template <int LIMBS>
bool put_fraction(fmt_buf &out, digit_writer &w, exact_decimal<LIMBS> &x,
                  int prec, bool alt, bool pad = true) {
  if (prec > 0 || alt) out.push('.');
  int i = 0;
  for (; i < prec && x.rest_nonzero(); i++) w.put(x.next());
  if (i < prec && pad) out.push_n('0', i);
  int next_digit = x.next();
  return w.round(next_digit, x.rest_nonzero());
}
template <int LIMBS>
void fmt_fixed(fmt_buf &out, exact_decimal<LIMBS> &x, int prec, bool alt) {
  digit_writer w(out);
  if (x.int_digits == 0) w.put(0);
  for (int i = 0; i < x.int_digits; i++) w.put(x.next());
  put_fraction(out, w, x, prec, alt);
}
template <int LIMBS>
int fmt_sci(fmt_buf &out, exact_decimal<LIMBS> &x, int prec, bool upper, bool alt, bool pad) {
  digit_writer w(out);
  int exp = x.int_digits - 1;
  if (put_fraction(out, w, x, prec, alt, pad)) out.push(upper ? 'E' : 'e');
  if (exp < 10) out.push('0');
  return exp;
}
inline void trim_trailing_zeros(fmt_buf &buf, int start) {
  int dot_pos = -1;
  for (int i = start; i < buf.len; i++)
    if (buf.data[i] == '.') dot_pos = i;
  if (dot_pos < 0) return;
  int trim = buf.len;
  while (trim > dot_pos + 1 && buf.data[trim - 1] == '0') trim--;
  if (trim == dot_pos + 1) trim = dot_pos;
  buf.len = trim;
}
template <int LIMBS>
void fmt_g(fmt_buf &out, exact_decimal<LIMBS> &x, double val, int prec, bool upper, bool alt) {
  if (prec == 0)
    prec = 1;
  if (prec > 1 << 30) prec = 1 << 30;
  int start = out.len;
  int e = fmt_sci(out, x, 1, upper, alt, alt);
  if (e < prec) {
    out.len = start;
    x.init(val);
    fmt_fixed(out, x, prec - e, alt);
  }
  if (!alt)
    trim_trailing_zeros(out, start);
}
int main(int argc, char **) {
  double v = 3.14 * argc;
  int p = 5 + argc;
  char s[64]{};
  int len = -1;
#pragma omp target map(from : s, len)
  {
    fmt_buf o;
    exact_decimal<35> x(v);
    fmt_g(o, x, v, p, false, false);
    len = o.len;
    for (int i = 0; i < len && i < 63; i++) s[i] = o.data[i];
  }
  printf("len=%d %s\n", len, s);
  return std::strcmp(s, "3.14") != 0;
}
