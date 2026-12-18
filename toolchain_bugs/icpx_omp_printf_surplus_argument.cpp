// Reported: not yet
// icpx OpenMP offload on PVC, -O0 and -O2: a printf whose format is picked at
// run time and that gets more arguments than the format converts prints,
// then segfaults when the host waits for the target region. C allows the
// surplus argument: "If the format is exhausted while arguments remain, the
// excess arguments are evaluated but are otherwise ignored" (C11
// 7.21.6.1p2). Without it, or with one literal format, it prints and exits.
// icpx SYCL's experimental::printf segfaults the same way.
//
//   icpx -fiopenmp -fopenmp-targets=spir64 -O2 icpx_omp_printf_surplus_argument.cpp && ./a.out
//   v=1
//   Segmentation fault
//
// ffmt avoids it: every format a print can pick on the specifiers path
// converts every argument.
#include <cstdio>

int main(int argc, char **) {
#pragma omp target
  printf(argc == 1 ? "v=%d\n" : "w=%d\n", argc, argc);
  return 0;
}
