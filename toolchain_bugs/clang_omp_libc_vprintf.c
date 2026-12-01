/* Clang OpenMP offload to NVPTX with the LLVM GPU libc: values the kernel
 * keeps in registers across a device printf come back overwritten.
 *
 * Since LLVM 20, clang compiles an OpenMP device printf into a call to
 * vprintf. ptxas compiles a call to vprintf as the CUDA system call, which
 * preserves every register, so the kernel keeps live values in caller-saved
 * registers across it. But when the LLVM GPU libc is installed
 * (lib/nvptx64-nvidia-cuda/libc.a), clang links it into the device image,
 * and nvlink binds the call to libc's vprintf, an ordinary function that
 * overwrites them. LLVM installs without the GPU libc call the CUDA vprintf
 * and pass.
 *
 * Here a[0]..a[6] are loaded before the inner printf and checked after it.
 * Reproduces with the compiler of ids 5, 6, 19 and 20 (LLVM 23.1.6 with the
 * GPU libc, A100, sm_80), as set by test/setup/. ffmt hit it in print_rt:
 * the fmt_buf pointer, kept across printf("%s", buf), came back as the
 * printed length, then was freed. ffmt now emits with fwrite on clang
 * OpenMP NVPTX.
 *
 *   clang -fopenmp --offload-arch=sm_80 -O0 clang_omp_libc_vprintf.c && ./a.out
 *   clang -fopenmp --offload-arch=sm_80 -O2 clang_omp_libc_vprintf.c && ./a.out
 *
 * Expected: "hello", exit status 0. With the GPU libc, -O0 exits with 1 and
 * -O2 faults (misaligned address). */
#include <stdio.h>
static int check(long a, long b, long c, long d, long e, long f, long g, long h) {
  return a != 0 || b != 1 || c != 2 || d != 3 || e != 4 || f != 5 || g != 6 || h != 7;
}
int main(void) {
  long a[8] = {0, 1, 2, 3, 4, 5, 6, 7};
  int bad = 1;
#pragma omp target map(to : a) map(from : bad)
  bad = check(a[0], a[1], a[2], a[3], a[4], a[5], a[6], (printf("hello\n"), a[7]));
  return bad;
}
