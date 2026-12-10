// nvc++ OpenMP offload, -O2: an assignment to a parameter is deleted. In
// my_g, `if (prec == 0) prec = 1;` never happens on the device: called with
// 0, it stores 0, which main reads back on the host (prec=0, exit 1). In the
// IR nvc++ hands to its device compiler (-gpu=keep, .gpu file) the compare
// and the store are gone.
//
// Reduced from ffmt's fmt_g, {:g} with precision 0 ({:.0g} means one
// digit): fmt_g then works with precision 0, and {:.0g} of 3.14 prints
// 3e+00 instead of 3, of 0.5 prints 0 instead of 0.5 (floats:69-70 on the
// nvc++ -O2 id, 225). Most further cuts make it go away; what is left is the
// code fmt_g runs, simplified where the bug survives it.
//
// No undefined behavior that the tools see: warning-free with GCC 16 and
// clang 23 (-Wall -Wextra), and GCC 16 -O2 -fsanitize=address,undefined runs
// it clean (exit 0); for 3.14 the array a is never read. nvc++ -O0 and -O1,
// and -O2 on the host (-mp), exit 0; -O2 and -O3 on the device exit 1.
// clang 23.1.6 (-fopenmp --offload-arch=sm_80 -O2) runs it: exit 0.
//
// Seen with nvc++ 26.11 (x86-64), on an A100 (-gpu=cc80).
//
//   nvc++ -std=c++20 -mp=gpu -gpu=cc80 -O2 nvcxx_omp_O2_lost_assignment.cpp -o lost_assignment
//   OMP_TARGET_OFFLOAD=MANDATORY ./lost_assignment
//
// Expected: prec=1, exit 0. nvc++ -O2: prec=0, exit 1.
#include <cstdint>
#include <cstdio>
struct fmt_buf {
  static constexpr int cap = 128;
  char data[cap + 32]{};
  int len = 0;
  void push(char c) { if (len < cap) data[len++] = c; }
};
inline uint64_t pow10_u64(int n) { uint64_t p = 1; for (int i = 0; i < n; i++) p *= 10; return p; }
inline int count_digits(uint64_t n) { int c = 1; while (n >= 10) { n /= 10; ++c; } return c; }
struct exact_decimal {
  static constexpr uint32_t BASE = 1000000000u;
  uint32_t a[4];
  int n = 0;           // limbs in use
  int k = 0;           // fraction width in bits; 0 when the value is an integer
  uint64_t ipart = 0;  // integer part when k > 0
  int int_digits = 0;
  int top_digits = 0;  // decimal digits in a[n-1] when k == 0
  int pos = 0;         // digits consumed by next()
  explicit exact_decimal(double v) { init(v); }
  void init(double v) {
    uint64_t bits = __builtin_bit_cast(uint64_t, v);
    int be = static_cast<int>((bits >> 52) & 0x7FF);
    uint64_t m = bits & 0x000FFFFFFFFFFFFFULL;
    int e;
    if (be == 0) e = -1074;
    else { m |= 1ULL << 52; e = be - 1075; }
    if (e >= 0) {
      for (uint64_t t = m; t; t /= BASE) a[n++] = static_cast<uint32_t>(t % BASE);
      while (e > 0) { // multiply by 2^e, at most 2^32 per pass
        int s = e > 32 ? 32 : e;
        uint64_t carry = 0;
        for (int i = 0; i < n; i++) {
          uint64_t x = (static_cast<uint64_t>(a[i]) << s) + carry;
          carry = x / BASE;
        }
        while (carry) { a[n++] = static_cast<uint32_t>(carry % BASE); carry /= BASE; }
      }
      top_digits = count_digits(a[n - 1]);
      uint64_t r = m;
      if (n > 1) a[1] = static_cast<uint32_t>(r >> 32);
      int_digits = ipart ? count_digits(ipart) : 0;
    }
  }
  int int_digit(int j) const {
    if (j < top_digits)
      return static_cast<int>(a[n - 1] / pow10_u64(top_digits - 1 - j) % 10);
    return static_cast<int>(a[n - 2 - j / 9] / pow10_u64(8 - j % 9) % 10);
  }
  int next() {
    int j = pos++;
    if (j < int_digits) {
      if (k == 0) return int_digit(j);
      return static_cast<int>(ipart / pow10_u64(int_digits - 1 - j) % 10);
    }
    if (k == 0) return 0;
    uint64_t carry = 0;
    for (int i = 0; i < n; i++) {
      uint64_t x = static_cast<uint64_t>(a[i]) * 10 + carry;
      carry = x >> 32;
    }
    int li = k / 32, sh = k % 32;
    uint64_t w = a[li];
    if (li + 1 < n) w |= static_cast<uint64_t>(a[li + 1]) << 32;
    return static_cast<int>((w >> sh) & 0xF);
  }
  bool rest_nonzero() const {
    if (k == 0) {
    }
    for (int i = 0; i < n; i++)
      if (a[i]) return true;
    return false;
  }
};
struct digit_writer {
  fmt_buf &out;
  int first;               // index of the first digit
  int last = 0;            // last digit put (its parity decides ties)
  bool blocked = false;    // a digit past the cap was not '9': no carry gets out
  explicit digit_writer(fmt_buf &o) : out(o), first(o.len) {}
  void put(int d) {
    if (out.len < fmt_buf::cap) out.data[out.len++] = static_cast<char>('0' + d);
    else if (d != 9) blocked = true;
  }
  bool round(int next_digit, bool sticky) {
    if (next_digit < 5 || sticky) return false;
    for (int i = out.len - 1; i >= first; i--) {
    }
    return true;
  }
};
inline bool put_fraction(fmt_buf &out, digit_writer &w, exact_decimal &x,
                                int prec, bool alt) {
  if (prec > 0 || alt) out.push('.');
  int i = 0;
  for (; i < prec && x.rest_nonzero(); i++) w.put(x.next());
  int next_digit = x.next();
  return w.round(next_digit, x.rest_nonzero());
}
inline void fmt_fixed(fmt_buf &out, exact_decimal &x, int prec, bool alt = false) {
  digit_writer w(out);
  if (x.int_digits == 0) w.put(0);
  for (int i = 0; i < x.int_digits; i++) w.put(x.next());
  if (put_fraction(out, w, x, prec, alt)) {
    int end = out.len < fmt_buf::cap ? out.len + 1 : fmt_buf::cap;
    for (int j = end - 1; j > w.first; j--) out.data[j] = out.data[j - 1];
  }
}
void my_g(fmt_buf &out, exact_decimal &x, double val, int prec, int *res) {
  if (prec == 0) prec = 1;
  *res = prec;
  if (0 < prec) {
    x.init(val);
    fmt_fixed(out, x, prec - 1, false);
  }
}
int main(int argc, char **) {
  double a = 3.14 * argc;
  int p = argc - 1; // 0
  int res = -1;
#pragma omp target firstprivate(a, p) map(from : res)
  { fmt_buf o; exact_decimal x(a); my_g(o, x, a, p, &res); }
  printf("prec=%d\n", res);
  return res != 1;
}