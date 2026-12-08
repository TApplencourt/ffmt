# Setup for id 000: host g++ 16 (ubuntu-26.04), specifiers path, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# ubuntu-26.04's GCC 16 (apt g++-16), installed if missing; another GCC
# version is another id.
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo apt-get update && sudo apt-get install -y g++-16
fi
export CXX=g++-16
export FFMT_FLAGS="-std=c++20 -Wall -Werror -O2 -fno-fast-math -DFFMT_BUFFER_PATH=0"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=g++-16
