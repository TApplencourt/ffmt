# Setup for id 212: nvcc CUDA on GH200 (sm_90), cuda 13.3.1 + g++ 15.3.0, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module load cuda/13.3.1
export CUDA_PATH=${CUDA_PATH:-/soft/compilers/cuda/cuda-13.3.1}
if [ ! -x "$CUDA_PATH/bin/nvcc" ]; then echo "setup_212.sh: missing $CUDA_PATH/bin/nvcc" >&2; return 1; fi
export PATH=$CUDA_PATH/bin:$PATH
export LD_LIBRARY_PATH=$CUDA_PATH/lib64:${LD_LIBRARY_PATH:-}
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/aarch64/modulefiles
module load ffmt-gcc/15.3.0
# Capture GCC 15 before the independent GCC 16 oracle replaces GCC_HOME below.
export FFMT_NVCC_HOST_CXX=$GCC_HOME/bin/g++
export CUDA_VISIBLE_DEVICES=0
export CXX=$CUDA_PATH/bin/nvcc
export FFMT_FLAGS="-std=c++20 -x cu --extended-lambda --expt-relaxed-constexpr -arch=sm_90 -ccbin=$FFMT_NVCC_HOST_CXX -Xcompiler=-Wall,-Werror,-fno-fast-math -O0"
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/aarch64/modulefiles
module load ffmt-gcc/16.2.0
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
