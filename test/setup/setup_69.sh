# Setup for id 69: GH200 native g++ 16.2.0 (aarch64), buffer path, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

gcc_prefix=${FFMT_RUNTIME_ROOT:?FFMT_RUNTIME_ROOT must be set}/software/aarch64/install/gcc-16.2.0
export LD_LIBRARY_PATH=$gcc_prefix/lib64:${LD_LIBRARY_PATH:-}
export CXX=$gcc_prefix/bin/g++
unset gcc_prefix
export FFMT_FLAGS="-std=c++20 -Wall -Werror -O0 -fno-fast-math -DFFMT_BUFFER_PATH=1"
export FFMT_EXTRA_FILES="examples/ccpreference_print.cpp"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$CXX
