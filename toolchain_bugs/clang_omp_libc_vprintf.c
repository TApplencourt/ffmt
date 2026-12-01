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
 * Here a[0]..a[6] are loaded before the inner printf and used after it.
 * Reproduces with the compiler of ids 5, 6, 19 and 20 (LLVM 23.1.6 with the
 * GPU libc, A100, sm_80), as set by test/setup/. ffmt hit it in print_rt:
 * the fmt_buf pointer, kept across printf("%s", buf), came back as the
 * printed length, then was freed. ffmt now emits with fwrite on clang
 * OpenMP NVPTX.
 *
 *   clang -fopenmp --offload-arch=sm_80 -O0 clang_omp_libc_vprintf.c && ./a.out
 *   clang -fopenmp --offload-arch=sm_80 -O2 clang_omp_libc_vprintf.c && ./a.out
 *
 * Expected: "hello", then "0 1 2 3 4 5 6 7". With the GPU libc, -O0 prints
 * "0 4294967297 6 3 4 5 6 7" and -O2 faults (misaligned address). */
#include <stdio.h>
int main(void) {
  long a[8] = {0, 1, 2, 3, 4, 5, 6, 7};
#pragma omp target map(to : a)
  printf("%ld %ld %ld %ld %ld %ld %ld %ld\n", a[0], a[1], a[2], a[3], a[4],
         a[5], a[6], (printf("hello\n"), a[7]));
}
