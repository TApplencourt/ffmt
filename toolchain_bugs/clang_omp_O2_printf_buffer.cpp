// LLVM 23.1.6 clang OpenMP -> NVPTX, -O2: GPU-libc printf("%s", buf)
// faults after the spec-less buffer formatter. The preceding literal
// printf succeeds; the buffered prints fail. Seen on A100 (sm_80).
//
//   clang++ -Iinclude -std=c++20 -Wall -Werror -fopenmp \
//     --offload-arch=sm_80 -O2 -fno-fast-math \
//     toolchain_bugs/clang_omp_O2_printf_buffer.cpp
//   OMP_TARGET_OFFLOAD=MANDATORY ./a.out
//
// Expected: 3.14 followed by "percent=100% value=3.14". The unmodified
// LLVM 23.1.6 path aborts with an illegal or misaligned memory access.
#include <cstdio>
#include "ffmt/base.hpp"

template <typename T> T opaque(T value) {
  volatile T temporary = value;
  return temporary;
}

int main() {
  double value = opaque(3.14);
#pragma omp target teams distribute parallel for map(to : value)
  for (int index = 0; index < 1; ++index) {
    std::printf("%.17g\n", value);
    ffmt::print("{}\n", value);
    ffmt::println("percent={} value={}", "100%", value);
  }
}
