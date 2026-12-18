// Reported: known (https://github.com/CHIP-SPV/chipStar/pull/1123: "Dynamic
// strings still use _cl_print_str char-by-char fallback")
// chipStar HIP over SPIR-V: printf("%s") of a string built in the kernel
// prints one character per printf call (llvm_passes/HipPrintf.cpp,
// _cl_print_str: `printf("%c", C)` in a loop), so the lines of many work
// items printing at once mix. A string literal is put into the format
// string, so its line prints whole.
//
// chipStar 4b91fc6 on Max 1550 (Level Zero), -O0 and -O2, 256 work items:
//
//   hipcc -O2 chipstar_printf_runtime_string.cpp
//   ./a.out | grep -cx 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz
//   0
//   ./a.out | sort | uniq -c | sort -rn | head -2
//       251
//         1 yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuuu...
//   hipcc -O2 -DRUNTIME_STRING=0 chipstar_printf_runtime_string.cpp
//   ./a.out | grep -cx 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz
//   256
//
// ffmt's buffer path prints each line with printf("%s", buffer) from a
// buffer built in the kernel (test_interleave.cpp, ids 114 and 115).
#include <hip/hip_runtime.h>

#ifndef RUNTIME_STRING
#define RUNTIME_STRING 1
#endif

__global__ void print_line() {
#if RUNTIME_STRING
  char line[64];
  for (int i = 0; i < 62; i++)
    line[i] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"[i];
  line[62] = '\0';
  printf("%s\n", line);
#else
  printf("%s\n", "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz");
#endif
}

int main() {
  print_line<<<4, 64>>>();
  return hipDeviceSynchronize() != hipSuccess;
}
