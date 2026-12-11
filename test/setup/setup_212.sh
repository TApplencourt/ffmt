# Setup for id 212: nvcc CUDA on GH200 (sm_90), cuda 13.5.1 + g++ 16.2.0, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/aarch64/modulefiles
module load ffmt-cuda/13.5.1
# CUDA 13.5 supports GCC up to 16.
module load ffmt-gcc/16.2.0
export CUDA_VISIBLE_DEVICES=0
export CXX=$CUDA_PATH/bin/nvcc
export FFMT_FLAGS="-std=c++20 -x cu --extended-lambda --expt-relaxed-constexpr -arch=sm_90 -ccbin=$GCC_HOME/bin/g++ -Xcompiler=-Wall,-Werror,-fno-fast-math -O0"
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
