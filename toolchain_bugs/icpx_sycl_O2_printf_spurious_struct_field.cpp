// icpx -fsycl -O2 on PVC (oneAPI 2026.2, IGC 2.11.43): spec.alt is never set,
// yet it reads back true and "0x" is printed. Exits 1 at -O2, 0 at -O0.
//   icpx -fsycl -O2 repro.cpp && ./a.out
// The printf is never executed, but without it the result is right. A
// never-firing assert does the same (IGC implements it with its printf
// machinery, BiFModule assert.cl); IGC_FunctionControl=3 does too.
#include <sycl/sycl.hpp>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

bool is_type_char(char c) {
  return c == 'd' || c == 'x' || c == 'X' || c == 'o' || c == 'b' || c == 'B' || c == 'f' ||
         c == 'F' || c == 'e' || c == 'E' || c == 'g' || c == 'G' || c == 'a' || c == 'A' ||
         c == 'c' || c == 's' || c == 'p';
}

struct spec_t {
  char fill[4] = {' '};
  char fill_size = 1;
  char align = 0;
  char sign = 0;
  char type = 0;
  bool alt = false; // never set to true
  bool zero_pad = false;
  short width = 0;
};

spec_t parse_spec(const char *s) {
  spec_t spec;
  if (is_type_char(s[0])) spec.type = s[0];
  return spec;
}

struct buf_t {
  char data[160] = {};
  int len = 0;
};

template <typename U> void write_hex(buf_t &out, U val) {
  int n = 0;
  for (U t = val; t > 0; t /= 16) n++;
  for (int pos = out.len + n - 1; val > 0; val /= 16) out.data[pos--] = "0123456789abcdef"[val % 16];
  out.len += n;
}

void pad(buf_t &out, int start, char sign, const char *prefix, int prefix_n, char align, int width) {
  int content_len = out.len - start;
  int total = (sign ? 1 : 0) + prefix_n + content_len;
  int lpad = (align == '>' && width > total) ? width - total : 0;
  int prepend = lpad + (sign ? 1 : 0) + prefix_n;
  if (prepend > 0) {
    for (int i = content_len - 1; i >= 0; i--) out.data[start + prepend + i] = out.data[start + i];
    int p = start;
    if (sign) out.data[p++] = sign;
    for (int i = 0; i < prefix_n; i++) out.data[p++] = prefix[i];
    out.len = p + content_len;
  }
}

template <typename T> void write_int(buf_t &out, T arg, const spec_t &spec) {
  using U = std::make_unsigned_t<T>;
  char type = spec.type ? spec.type : 'd';
  U u = arg < 0 ? U(0) - U(arg) : U(arg);
  int base = (type == 'b' || type == 'B') ? 2 : (type == 'o') ? 8 : (type == 'x' || type == 'X') ? 16 : 10;
  bool upper = type == 'X' || type == 'B';
  char prefix[3] = {};
  int prefix_n = 0;
  if (spec.alt) { // false, so no "0x" prefix
    if (base == 2) { prefix[0] = '0'; prefix[1] = upper ? 'B' : 'b'; prefix_n = 2; }
    else if (base == 16) { prefix[0] = '0'; prefix[1] = upper ? 'X' : 'x'; prefix_n = 2; }
  }
  int start = out.len;
  write_hex(out, u);
  pad(out, start, arg < 0 ? '-' : 0, prefix, prefix_n, spec.align ? spec.align : '>', spec.width);
}

// Writes arg in hex ("x") to res.
template <typename T> void format_hex(char *res, const char *spec_str, T arg) {
  buf_t out;
  spec_t spec = parse_spec(spec_str);
  write_int(out, arg, spec);
  for (int i = 0; i <= out.len; i++) res[i] = out.data[i];
  if (out.len > 100) // never true
    sycl::ext::oneapi::experimental::printf("unreachable\n");
}

int main() {
  sycl::queue q;
  char *res = sycl::malloc_shared<char>(256, q);
  long long *v = sycl::malloc_shared<long long>(1, q);
  *v = -1;
  int bad = 0;

  q.single_task([=] { format_hex(res, "x", int(*v)); }).wait();
  std::printf("int:       got '%s', want '-1'\n", res);
  bad += std::strcmp(res, "-1") != 0;

  q.single_task([=] { format_hex(res, "x", *v); }).wait();
  std::printf("long long: got '%s', want '-1'\n", res);
  bad += std::strcmp(res, "-1") != 0;

  sycl::free(v, q);
  sycl::free(res, q);
  return bad != 0;
}
