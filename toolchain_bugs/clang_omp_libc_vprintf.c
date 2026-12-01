/* Clang OpenMP offload to NVPTX with the LLVM GPU libc: values the kernel
 * keeps in registers across a device printf come back overwritten.
 */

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
