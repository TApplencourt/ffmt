# Setup for id 205: clang CUDA on A100 (sm_80), cuda 13.3.1 + llvm release-23.1.6, -O2, fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module use "/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/modulefiles"
module load cuda/13.3.1
module load llvm/release-23.1.6
export CXX=clang++
export FFMT_FLAGS="-std=c++20 -Wall -Werror -Wno-unknown-cuda-version -x cuda --cuda-gpu-arch=sm_80 -L${CUDA_PATH:-/usr/local/cuda}/lib64 -lcudart -O2 -ffast-math -Wno-nan-infinity-disabled"
# The README examples for this programming model: built with the flags
# above and run by the test goal, but not tests (Makefile.id).
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-gcc/16.2.0
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
