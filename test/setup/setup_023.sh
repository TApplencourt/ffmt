# Setup for id 023: GH200 native g++ 16.2.0 (aarch64), buffer path, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/aarch64/modulefiles
module load ffmt-gcc/16.2.0
export CXX=$GCC_HOME/bin/g++
export FFMT_FLAGS="-std=c++20 -Wall -Werror -O0 -fno-fast-math -DFFMT_BUFFER_PATH=1"
export FFMT_EXTRA_FILES="examples/ccpreference_print.cpp"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$CXX
