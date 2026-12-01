// DPC++ 7.2.0 (intel/llvm v7.2.0, LLVM 23) SYCL, -O2: the upper half of a
// 64x64 multiply, written with 32-bit halves, comes out 0 on a Max 1550.
//
// The -O2 pipeline folds it into a mul i128, the DPC++ driver passes it to
// llvm-spirv with SPV_INTEL_arbitrary_precision_integers, and IGC compiles
// the upper half to 0. -O1 is fine, and oneAPI 2026.2 does not form the
// mul i128.
//
// Reported: https://github.com/argonne-lcf/AuroraBugTracking/issues/201
//
//   clang++ -fsycl -O2 dpcpp_sycl_O2_mulhi_upper_zero.cpp && ./a.out
//   upper 64 bits of 4294967296 * 4294967296: got 0, want 1
#include <sycl/sycl.hpp>
#include <cinttypes>
#include <cstdint>
#include <cstdio>

int main() {
  sycl::queue q;
  uint64_t *p = sycl::malloc_shared<uint64_t>(3, q);
  p[0] = 1ull << 32;
  p[1] = 1ull << 32;
  q.single_task([=] {
    uint64_t x = p[0];
    uint64_t y = p[1];
    uint64_t a = x >> 32;
    uint64_t b = x & 0xffffffff;
    uint64_t c = y >> 32;
    uint64_t d = y & 0xffffffff;
    uint64_t mid = (b * d >> 32) + (a * d & 0xffffffff) + (b * c & 0xffffffff);
    p[2] = a * c + (mid >> 32) + (a * d >> 32) + (b * c >> 32);
  }).wait();
  uint64_t want = static_cast<uint64_t>((static_cast<unsigned __int128>(p[0]) * p[1]) >> 64);
  std::printf("upper 64 bits of %" PRIu64 " * %" PRIu64 ": got %" PRIu64 ", want %" PRIu64 "\n",
              p[0], p[1], p[2], want);
  bool ok = p[2] == want;
  sycl::free(p, q);
  return ok ? 0 : 1;
}
