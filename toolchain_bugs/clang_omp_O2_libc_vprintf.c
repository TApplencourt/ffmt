/* Clang OpenMP offload to NVPTX with the LLVM GPU libc, -O1 and up: values
 * the kernel keeps in registers across a device printf come back
 * overwritten.
 *
 * Since LLVM 20, clang compiles an OpenMP device printf into a call to
 * vprintf. ptxas compiles a call to vprintf as the CUDA system call, so the
 * kernel keeps live values in caller-saved registers (here R38-R49) across
 * it. But when the LLVM GPU libc is installed
 * (lib/nvptx64-nvidia-cuda/libc.a), clang links it into the device image,
 * and nvlink binds the call to libc's vprintf, an ordinary function that
 * overwrites those registers. LLVM installs without the GPU libc call the
 * CUDA vprintf and pass.
 *
 * Reproduces with the compiler and flags of ids 6 and 20 (LLVM 23.1.6 with
 * the GPU libc, A100, sm_80), as set by test/setup/. -O0 passes, and so does
 * sm_70 on a V100. ffmt hit it in print_rt: the fmt_buf pointer, kept in
 * R32:R33 across printf("%s", buf), came back as the printed length, then
 * was freed (compute-sanitizer: "Invalid pointer to free", address 0x15).
 * ffmt now emits with fwrite on clang OpenMP NVPTX.
 *
 *   clang -fopenmp --offload-arch=sm_80 -O2 clang_omp_O2_libc_vprintf.c && ./a.out
 *
 * Expected: "hello", then "got 554594688956454920, want 554594688956454920".
 * With the GPU libc, "got" differs and the exit status is 1. */
#include <stdio.h>
#define N 16
int main(void) {
  long in[N], out = 0, want = 0;
  for (int i = 0; i < N; i++) {
    in[i] = 1000 + i;
    want = want * 31 + in[i];
  }
#pragma omp target map(to : in) map(from : out)
  {
    long v[N]; /* fully unrolled: N values live in registers... */
#pragma clang loop unroll(full)
    for (int i = 0; i < N; i++) v[i] = in[i];
    printf("hello\n"); /* ...across the call to vprintf */
    long r = 0;
#pragma clang loop unroll(full)
    for (int i = 0; i < N; i++) r = r * 31 + v[i];
    out = r;
  }
  printf("got %ld, want %ld\n", out, want);
  return out != want;
}
