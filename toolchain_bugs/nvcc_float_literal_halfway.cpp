// nvcc: a float literal exactly halfway between two floats becomes the wrong
// float. 16777217.0f (2^24 + 1, halfway between 2^24 and 2^24 + 2) must be
// 16777216 (round to nearest, ties to even); nvcc makes it 16777218.
//
// nvcc's front end writes the literal as 1.6777218E7F into the host code it
// passes to the host compiler (lit.cudafe1.cpp with --keep), and the device
// code gets the same value. 33554434.0f becomes 33554436 the same way;
// 16777219.0f, 0.500000029802322387695312f and the double ties
// 9007199254740993.0 and 1e23 are right. g++ 14.1.0 alone gets all of them
// right. Host code only, no device code needed.
//
// ffmt: the {fmt} reference is built by another host compiler
// (FFMT_ORACLE_CXX), so float_literal_halfway:1,
// PRINT("{}\n", 16777217.0f * 64), printed 1.073742e+09 through ffmt and
// 1.0737418e+09 through {fmt} on the
// nvcc H100 ids (210, 211). The GH200 nvcc ids (212, 213, aarch64 host) passed it.
//
// Seen with nvcc 12.9.1 (host g++ 13.3.0) and 13.3.1 (V13.3.73, host
// g++ 14.1.0 and 15.3.0) on x86-64, at -O0 and -O2. Fixed in 13.5.1
// (V13.5.79, host g++ 15.3.0 and 16.2.0). nvc++ 26.11 (x86-64, -O0 and -O2)
// does the same, which float_literal_halfway:1 shows on its ids (224, 225).
//
//   nvcc -std=c++20 -x cu nvcc_float_literal_halfway.cpp -o halfway
//   ./halfway
//
// Expected: 0x1p+24, exit 0. nvcc: 0x1.000002p+24, exit 1.
#include <cstdio>

int main() {
  float x = 16777217.0f;
  printf("%a\n", x);
  return x == 16777216.0f ? 0 : 1;
}
