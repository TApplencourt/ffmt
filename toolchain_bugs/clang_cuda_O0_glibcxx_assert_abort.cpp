// clang CUDA, -O0, with GCC 15's libstdc++: indexing a std::array in device
// code fails in ptxas with "Unresolved extern function 'abort'".
//
// GCC 15's libstdc++ turns its assertions on in unoptimized builds
// (bits/c++config.h: _GLIBCXX_ASSERTIONS unless __OPTIMIZE__ or
// _GLIBCXX_NO_ASSERTIONS), so std::array::operator[] checks its index and
// calls std::__glibcxx_assert_fail on failure. clang supplies a __device__
// version of that function (lib/clang/<ver>/include/cuda_wrappers/bits/
// c++config.h, llvm#136133 and #144886), which ends in __builtin_abort().
// For NVPTX clang lowers __builtin_abort() to a call to an external abort
// (__builtin_trap() gives trap;). CUDA device code has no abort, so ptxas
// rejects the call. HIP builds the same code: its device libraries define
// abort as s_trap 2.
//
// ffmt: write_complex reads the two halves of a std::complex through a
// std::array; it uses std::get<N>, which checks at compile time, instead of
// operator[].
//
// Reported: https://github.com/llvm/llvm-project/issues/250333
//
// Seen with clang 23.1.6, CUDA 12.9.1 and GCC 15.3.0's libstdc++, sm_90, on
// x86-64. Builds with -O1 and up, with -D_GLIBCXX_NO_ASSERTIONS, with GCC 14's
// libstdc++, and as HIP for gfx942.
//
//   clang++ -std=c++20 -x cuda --cuda-gpu-arch=sm_90 \
//     --gcc-install-dir=<gcc-15>/lib/gcc/<triple>/15.3.0 -O0 \
//     -c clang_cuda_O0_glibcxx_assert_abort.cpp
//
// Expected: builds. clang: ptxas fatal : Unresolved extern function 'abort'.
#include <array>

__global__ void kernel(unsigned *out) {
  std::array<unsigned, 2> values{1u, 2u};
  out[0] = values[threadIdx.x & 1];
}

int main() { return 0; }
