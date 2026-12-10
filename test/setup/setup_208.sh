# Setup for id 208: GitHub clang-23 CUDA (sm_80), CUDA 12.9, -O2, no fast-math, build only (no GPU).
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# GitHub runner: clang-23 from apt.llvm.org, with libomp for -fopenmp, and
# the CUDA 12.9 pieces clang needs for NVPTX: nvcc's package (headers,
# libdevice, ptxas, nvlink), cudart, and libcurand-dev, whose header clang's
# CUDA wrapper includes even when cuRAND is unused. Installed only if
# missing; no GPU or driver. clang 23 and CUDA 12.9, as the A100 ids
# (200-207) that run on JLSE.
if ! command -v clang++-23 >/dev/null 2>&1; then
  wget -q https://apt.llvm.org/llvm.sh
  sudo bash llvm.sh 23
  rm -f llvm.sh
  sudo apt-get install -y libomp-23-dev
fi
export CUDA_PATH=/usr/local/cuda-12.9
if [ ! -x "$CUDA_PATH/bin/ptxas" ]; then
  wget -q https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2404/x86_64/cuda-keyring_1.1-1_all.deb
  sudo dpkg -i cuda-keyring_1.1-1_all.deb
  rm -f cuda-keyring_1.1-1_all.deb
  sudo apt-get update
  sudo apt-get install -y cuda-nvcc-12-9 cuda-cudart-dev-12-9 libcurand-dev-12-9
fi
export CXX=clang++-23
export FFMT_FLAGS="-std=c++20 -Wall -Werror --cuda-path=${CUDA_PATH} -x cuda --cuda-gpu-arch=sm_80 -L${CUDA_PATH}/lib64 -lcudart -O2 -fno-fast-math"
# The README examples for this programming model: built with the flags
# above and run by the test goal, but not tests (Makefile.id).
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# For test/resource_usage.py: ptxas reports each kernel's registers, stack and spills.
export FFMT_TEST_FLAGS='-Xcuda-ptxas -v'
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
# ubuntu-24.04 has it from the toolchain PPA only.
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo add-apt-repository -y ppa:ubuntu-toolchain-r/test
  sudo apt-get install -y g++-16
fi
export FFMT_ORACLE_CXX=g++-16
