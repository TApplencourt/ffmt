# Setup for id 218: clang CUDA on GH200 (sm_90), llvm release-23.1.6 + cuda 12.9.1 + GCC 15.3.0 libstdc++, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module use "/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/modulefiles"
module load llvm/release-23.1.6
module load cuda/12.9.1
export CUDA_PATH=${CUDA_PATH:-/soft/compilers/cuda/cuda-12.9.1}
if [ ! -x "$CUDA_PATH/bin/nvcc" ]; then echo "setup_218.sh: missing $CUDA_PATH/bin/nvcc" >&2; return 1; fi
export LD_LIBRARY_PATH=$CUDA_PATH/lib64:${LD_LIBRARY_PATH:-}
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/aarch64/modulefiles
module load ffmt-gcc/15.3.0
# Capture GCC 15 before the independent GCC 16 oracle replaces GCC_HOME below.
export FFMT_CLANG_GCC_INSTALL_DIR=$GCC_HOME/lib/gcc/aarch64-unknown-linux-gnu/15.3.0
export CUDA_VISIBLE_DEVICES=0
export CXX=clang++
# GCC 15 enables libstdc++ assertions for unoptimized builds. At -O0 Clang
# retains their host-only abort even for valid std::array subscripts, which
# ptxas rejects; _GLIBCXX_NO_ASSERTIONS restores GCC 14's valid-code behavior.
export FFMT_FLAGS="-std=c++20 -Wall -Werror -x cuda --cuda-path=$CUDA_PATH --cuda-gpu-arch=sm_90 --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -L$CUDA_PATH/lib64 -lcudart -O0 -fno-fast-math -D_GLIBCXX_NO_ASSERTIONS"
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/aarch64/modulefiles
module load ffmt-gcc/16.2.0
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
