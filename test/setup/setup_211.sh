# Setup for id 211: nvcc CUDA on H100 (sm_90), cuda 13.3.1 + g++ 15.3.0, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module load cuda/13.3.1
# CUDA 13.3 supports GCC up to 15: the newest such module here.
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-gcc/15.3.0
# Capture GCC 15 before the independent GCC 16 oracle replaces GCC_HOME below.
export FFMT_NVCC_HOST_CXX=$GCC_HOME/bin/g++
export CUDA_VISIBLE_DEVICES=0
export CXX=$CUDA_PATH/bin/nvcc
export FFMT_FLAGS="-std=c++20 -x cu --extended-lambda --expt-relaxed-constexpr -arch=sm_90 -ccbin=$FFMT_NVCC_HOST_CXX -Xcompiler=-Wall,-Werror,-fno-fast-math -O2"
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-gcc/16.2.0
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
