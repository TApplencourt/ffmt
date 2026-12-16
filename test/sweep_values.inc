// Values for the differential sweeps against {fmt} (float_sweep_*,
// hexfloat_sweep*, and buffer_cap): deterministic pseudo-random doubles/floats (raw bit
// patterns, so every exponent and subnormals are hit) plus short decimals that
// land on rounding ties. Far denser than the hand-picked cases of
// test_floats.cpp, which aim at specific code paths, specials and spec options;
// this is what would have caught the >2^53 precision bugs.
//
// Each RUN makes its values where it prints them, with the same integer code
// on the host and on the device: a vector built on the host is not visible
// to a device kernel (#44). Finite is tested on the bits, not with x - x == 0,
// which fast-math may fold to true. The including test #undefs the macros.
// Biased exponent bound of the {:f} sweeps (test_float_sweep_fixed.cpp): a double
// below 2^300 has at most 91 integer digits, so even {:.17f} with a sign is
// 110 bytes, under the buffer path's FFMT_BUFFER_SIZE (128). The doubles from
// there up print past the cap: test_buffer_cap.cpp sweeps them.
#define SWEEP_FIXED_FITS (1023 + 300)
#define XORSHIFT(st) (st ^= st << 13, st ^= st >> 7, st ^= st << 17, st)
// SWEEP_DOUBLES_EXP: the random bit patterns are those whose biased exponent
// is in [lo, hi); 0x7FF (infinity and NaN) is never in range.
#define SWEEP_DOUBLES(fmt) SWEEP_DOUBLES_EXP(fmt, 0, 0x7FF)
#define SWEEP_DOUBLES_EXP(fmt, lo, hi) RUN(                                      \
  uint64_t st = 0x9E3779B97F4A7C15ULL;                                           \
  for (int n = 0; n < 400;) {                    /* random finite bit patterns */ \
    uint64_t b = XORSHIFT(st);                                                   \
    int e = static_cast<int>(b >> 52 & 0x7FF);                                   \
    if (e >= (lo) && e < (hi)) { PRINTLN(fmt, __builtin_bit_cast(double, b)); n++; } \
  }                                                                              \
  /* 10^j from the bits of j, exact for j < 8: no table, neither a local one */ \
  /* (llvm#245290) nor a static one (toolchain_bugs/nvcxx_omp_static_in_lambda). */ \
  for (int i = 0; i < 200; i++) {                /* k / 10^j and (k + 0.5) / 2^j */ \
    double k = static_cast<double>(XORSHIFT(st) % 100000);                       \
    unsigned j = static_cast<unsigned>(XORSHIFT(st) % 8);                        \
    double p10 = (j & 1 ? 1e1 : 1) * (j & 2 ? 1e2 : 1) * (j & 4 ? 1e4 : 1);     \
    PRINTLN(fmt, k / p10);                                                       \
    PRINTLN(fmt, (k + 0.5) / static_cast<double>(1u << (XORSHIFT(st) % 12)));    \
  })
#define SWEEP_FLOATS(fmt) RUN(                                                   \
  uint64_t st = 0x2545F4914F6CDD1DULL;                                           \
  for (int n = 0; n < 300;) {                                                    \
    uint32_t b = static_cast<uint32_t>(XORSHIFT(st));                            \
    if ((b >> 23 & 0xFF) != 0xFF) { PRINTLN(fmt, __builtin_bit_cast(float, b)); n++; } \
  })
