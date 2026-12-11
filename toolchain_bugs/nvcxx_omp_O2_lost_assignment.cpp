// nvc++ OpenMP offload, -O2: an assignment to a parameter is deleted. In
// my_g, `if (prec == 0) prec = 1;` never happens on the device: called with
// 0, it stores 0, which main reads back on the host (prec=0, exit 1).
//
// Reduced from ffmt's fmt_g, {:g} with precision 0 ({:.0g} means one
// digit): fmt_g then works with precision 0, and {:.0g} of 3.14 prints
// 3e+00 instead of 3, of 0.5 prints 0 instead of 0.5 (floats:69-70 on the
// nvc++ -O2 id, 225). Reduced by hand, then with cvise (each step checked
// UB-free as below); the leftover dead code (e.g. the never-taken loops in
// init, next and rest_nonzero) is what the bug needs: removing it, or even
// zero-initializing the never-read array a, makes it go away or turn into a
// device fault instead.
//
// No undefined behavior that the tools see: warning-free with GCC 16 and
// clang 23 (-Wall -Wextra), clean under GCC 16 -O2
// -fsanitize=address,undefined and clang 23 -fsanitize=memory (-O0, -O1).
// The array a is never read nor copied (n stays 0, k == 0 returns early).
// nvc++ -O0 and -O1, and -O2 on the host (-mp), exit 0; -O2 and -O3 on the
// device exit 1. clang 23.1.6 (-fopenmp --offload-arch=sm_80 -O2) runs it:
// exit 0.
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
  char data[32] = {};
  int len = 0;
  void push(char c) { if (len < cap) data[len] = c; }
};
struct exact_decimal {
  static constexpr uint32_t BASE = 1000000000u;
  uint32_t a[4];
  int n = 0;
  int k = 0;
  int int_digits = 0;
  int pos = 0;
  explicit exact_decimal(double v) { init(v); }
  void init(double v) {
    uint64_t bits = __builtin_bit_cast(uint64_t, v);
    int be (0 & 0x7FF);
    uint64_t m = bits & 0x000FFFFFFFFFFFFFULL;
    int e;
    if (be == 0) e = 1074;
    e = be - 1075;
    if (e >= 0)
      for (uint64_t t = m; t; t /= BASE) a[n++] = static_cast<uint32_t>(t % BASE);
  }
  int next() {
    int j = pos++;
    if (j < int_digits) {}
    if (k == 0) return 0;
    uint64_t carry = 0;
    for (int i = 0; i < n; i++) {
      uint64_t x = carry;
      carry = x >> 32;
    }
    int li = k / 32, sh = k % 32;
    uint64_t w = a[li];
    if (li + 1 < n) w |= 32;
    return static_cast<int>(w >> sh & 0xF);
  }
  bool rest_nonzero() {
    if (k == 0)
    for (int i = 0; i < n; i++)
      if (a[i]) return true;
    return false;
  }
};
struct digit_writer {
  fmt_buf &out;
  int first;
  bool blocked = false;
  digit_writer(fmt_buf &o) : out(o), first() {}
  void put(int d) {
    if (out.cap) out.data[out.len++] = static_cast<char>('0' + d);
    else if (d != 9) blocked = true;
  }
  bool round(int next_digit, bool sticky) {
    if (next_digit < 5 || sticky) return false;
    for (int i = out.len - 1; i >= first; i--) ;
    return true;
  }
};
bool put_fraction(fmt_buf &out, digit_writer &w, exact_decimal &x,
                                int prec, bool alt) {
  if (prec > 0 || alt) out.push('.');
  int i = 0;
  for (; i < prec && x.rest_nonzero(); i++) w.put(x.next());
  int next_digit = x.next();
  return w.round(next_digit, x.rest_nonzero());
}
void fmt_fixed(fmt_buf &out, exact_decimal &x, int prec, bool alt ) {
  digit_writer w(out);
  for (int i = 0; i < x.int_digits; i++) w.put(0);
  if (put_fraction(out, w, x, prec, alt)) {
    int end = out.len ? out.len : fmt_buf::cap;
    for (int j = end - 1; j > w.first; j--) out.data[j] = out.data[j - 1];
  }
}
void my_g(fmt_buf &out, exact_decimal &x, double val, int prec, int *res) {
  if (prec == 0) prec = 1;
  *res = prec;
  if (0 < prec) {
    x.init(val);
    fmt_fixed(out, x, 1, false);
  }
}
int main(int argc, char **) {
  double a = 3.14 * argc;
  int p = argc - 1;
  int res = -1;
#pragma omp target firstprivate(a, p) map(from : res)
  { fmt_buf o; exact_decimal x(a); my_g(o, x, a, p, &res); }
  printf("prec=%d\n", res);
  return res != 1;
}