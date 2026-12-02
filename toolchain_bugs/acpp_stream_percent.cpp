// Reported: not yet (https://github.com/TApplencourt/ffmt/issues/116)
// AdaptiveCpp 25.10.0 (9f842c7) generic target: sycl::stream prints a string as a
// printf format on NVIDIA and AMD GPUs ('%%' prints '%', '%d' reads a missing
// argument); on the host backend the same binary prints it verbatim.
//
//   acpp --acpp-targets=generic acpp_stream_percent.cpp
//   ACPP_VISIBILITY_MASK=cuda ./a.out; echo $?    # V100; hip on MI300X: the same
//   got:      50% left
//   expected: 50%% left
//   1
//   ACPP_VISIBILITY_MASK=omp ./a.out; echo $?
//   got:      50%% left
//   expected: 50%% left
//   0
#include <sycl/sycl.hpp>
#include <cstdio>
#include <cstring>
#include <unistd.h>

int main() {
  // The kernel's output goes to a file, then is compared.
  FILE *out = tmpfile();
  int saved = dup(1);
  dup2(fileno(out), 1);
  sycl::queue q;
  q.submit([&](sycl::handler &cgh) {
    sycl::stream os(1024, 256, cgh);
    cgh.single_task([=] { os << "50%% left\n"; });
  }).wait();
  fflush(stdout);
  dup2(saved, 1);

  char got[64] = {};
  rewind(out);
  fread(got, 1, sizeof got - 1, out);
  const char *expected = "50%% left\n";
  printf("got:      %s", got);
  printf("expected: %s", expected);
  return strcmp(got, expected) != 0;
}
