# Setup for id 016: host g++ 16 (ubuntu-26.04), buffer path, C++23, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# ubuntu-26.04's GCC 16 (apt g++-16), installed if missing; another GCC
# version is another id.
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo apt-get update && sudo apt-get install -y g++-16
fi
export CXX=g++-16
export FFMT_FLAGS="-std=c++23 -Wall -Werror -O2 -fno-fast-math -DFFMT_BUFFER_PATH=1"
# A host example the buffer path can print (the specifiers path rejects its
# specs): built and run by the test goal, but not a test (Makefile.id).
export FFMT_EXTRA_FILES="examples/ccpreference_print.cpp"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=g++-16
