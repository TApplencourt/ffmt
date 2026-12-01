/* clang -> SPIR-V, -O2: the upper half of a 64x64 multiply, written with
 * 32-bit halves, is folded into a mul i128, which the SPIR-V backend cannot
 * emit without SPV_ALTERA_arbitrary_precision_integers. -O1 is fine.
 *
 * Reported: https://github.com/llvm/llvm-project/issues/247367
 *
 *   clang --target=spirv64 -O2 -c clang_spirv_O2_mulhi_i128.c
 *   fatal error: error in backend: OpTypeInt type with a width other than 8,
 *   16, 32 or 64 bits requires the following SPIR-V extension:
 *   SPV_ALTERA_arbitrary_precision_integers
 *
 * ffmt's umul128 is this code; chipStar (CHIP-SPV/chipStar#2611) and DPC++
 * 7.2.0 (dpcpp_sycl_O2_mulhi_upper_zero.cpp) hit it through the same fold.
 */
typedef unsigned long u64;

u64 mulhi(u64 x, u64 y) {
  u64 a = x >> 32, b = x & 0xffffffff;
  u64 c = y >> 32, d = y & 0xffffffff;
  u64 mid = (b * d >> 32) + (a * d & 0xffffffff) + (b * c & 0xffffffff);
  return a * c + (mid >> 32) + (a * d >> 32) + (b * c >> 32);
}
