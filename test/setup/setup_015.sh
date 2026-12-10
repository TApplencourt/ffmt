# Setup for id 015: host clang++ 23 (ubuntu-26.04), buffer path, coverage instrumentation, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# For the coverage gate: .github/scripts/coverage_union.py runs the
# binaries of both coverage ids and takes the union of their regions.
# clang 23 from apt.llvm.org, installed if missing (libclang-rt: the
# sanitizer and profile runtimes; llvm: llvm-cov and llvm-profdata); another
# clang version is another id.
if ! command -v clang++-23 >/dev/null 2>&1; then
  wget -q https://apt.llvm.org/llvm.sh
  sudo bash llvm.sh 23
  rm -f llvm.sh
  sudo apt-get install -y libclang-rt-23-dev llvm-23
fi
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo apt-get update && sudo apt-get install -y g++-16
fi
# clang picks its GCC by install path, not PATH: GCC 16, as on JLSE.
export FFMT_CLANG_GCC_INSTALL_DIR=/usr/lib/gcc/x86_64-linux-gnu/16
export CXX=clang++-23
export FFMT_FLAGS="-std=c++20 -Wall -Werror --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -O2 -fno-fast-math -DFFMT_BUFFER_PATH=1 -fprofile-instr-generate -fcoverage-mapping"
# A host example the buffer path can print (the specifiers path rejects its
# specs): built and run by the test goal, but not a test (Makefile.id).
export FFMT_EXTRA_FILES="examples/ccpreference_print.cpp"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=g++-16
