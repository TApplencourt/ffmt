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
 * Here a[0]..a[7] are loaded before the printf (the last argument, as
 * clang evaluates arguments left to right) and checked after it.
 * Reproduces with the compiler of ids 5, 6, 19 and 20 (LLVM 23.1.6 with the
 * GPU libc, A100, sm_80), as set by test/setup/. ffmt hit it in print_rt:
 * the fmt_buf pointer, kept across printf("%s", buf), came back as the
 * printed length, then was freed. ffmt now emits with fwrite on clang
 * OpenMP NVPTX.
 *
 *   clang -fopenmp --offload-arch=sm_80 -O0 clang_omp_libc_vprintf.c && ./a.out
 *   clang -fopenmp --offload-arch=sm_80 -O2 clang_omp_libc_vprintf.c && ./a.out
 *
 * Expected: "hello", exit status 0. With the GPU libc, exit status 1.
 * -DWA prints with fputs, an ordinary libc function both sides agree on:
 * exit status 0 (it needs the GPU libc to link). */
#include <stdio.h>
static int check(long a0, long a1, long a2, long a3, long a4, long a5, long a6, long a7, int dummy) {
  (void)dummy;
  return a0 != 0 || a1 != 1 || a2 != 2 || a3 != 3 || a4 != 4 || a5 != 5 || a6 != 6 || a7 != 7;
}
int main(void) {
  long a[8] = {0, 1, 2, 3, 4, 5, 6, 7};
  int fail = 1;
#pragma omp target map(to : a) map(from : fail)
#ifdef WA
  fail = check(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], fputs("hello\n", stdout));
#else
  fail = check(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], printf("hello\n"));
#endif
  return fail;
}
