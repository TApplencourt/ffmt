# Setup for id 201: clang CUDA on A100 (sm_80), llvm release-23.1.6 + cuda 13.2.2 + GCC 16.2.0 libstdc++, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module use "/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/modulefiles"
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-cuda/13.2.2
module load ffmt-gcc/16.2.0
# clang picks its GCC by install path, not PATH: without this it takes the
# system GCC 14.
export FFMT_CLANG_GCC_INSTALL_DIR=$GCC_HOME/lib/gcc/x86_64-pc-linux-gnu/16.2.0
module load llvm/release-23.1.6
export CXX=clang++
export FFMT_FLAGS="-std=c++20 -Wall -Werror -x cuda --cuda-path=$CUDA_PATH --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR --cuda-gpu-arch=sm_80 -L$CUDA_PATH/lib64 -lcudart -O2 -fno-fast-math"
# The README examples for this programming model: built with the flags
# above and run by the test goal, but not tests (Makefile.id).
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
# The application programs of test/application (Makefile.id), with ptxas's
# report of each kernel's resources in their build logs.
export FFMT_APPLICATION=1
export FFMT_TEST_FLAGS='-Xcuda-ptxas -v'
