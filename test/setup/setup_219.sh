# Setup for id 219: clang CUDA on GH200 (sm_90), llvm release-23.1.6 + cuda 13.2.2 + GCC 16.2.0 libstdc++, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module use "/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/modulefiles"
module load llvm/release-23.1.6
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/aarch64/modulefiles
module load ffmt-cuda/13.2.2
module load ffmt-gcc/16.2.0
# clang picks its GCC by install path, not PATH: without this it takes the
# system GCC.
export FFMT_CLANG_GCC_INSTALL_DIR=$GCC_HOME/lib/gcc/aarch64-unknown-linux-gnu/16.2.0
export CUDA_VISIBLE_DEVICES=0
export CXX=clang++
export FFMT_FLAGS="-std=c++20 -Wall -Werror -x cuda --cuda-path=$CUDA_PATH --cuda-gpu-arch=sm_90 --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -L$CUDA_PATH/lib64 -lcudart -O2 -fno-fast-math"
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
