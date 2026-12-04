# Setup for id 50: nvcc CUDA on H100 (sm_90), cuda 13.3.1 + g++ 14.1.0, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module load cuda/13.3.1
# CUDA 13.3 supports GCC up to 15: the newest such module here.
module load gcc/14.1.0
export CUDA_VISIBLE_DEVICES=0
export CXX=$CUDA_PATH/bin/nvcc
export FFMT_FLAGS="-std=c++20 -x cu --extended-lambda --expt-relaxed-constexpr -arch=sm_90 -ccbin=/soft/compilers/gcc/x86_64-suse-linux/14.1.0/bin/g++ -Xcompiler=-Wall,-Werror,-fno-fast-math -O0"
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
oracle=${FFMT_RUNTIME_ROOT:?FFMT_RUNTIME_ROOT must be set}/software/x86_64/install/gcc-16.2.0
export FFMT_ORACLE_CXX=$oracle/bin/g++
export LD_LIBRARY_PATH=$oracle/lib64:${LD_LIBRARY_PATH:-}   # its libstdc++ first
unset oracle
