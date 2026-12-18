# Setup for id 208: GitHub clang-23 CUDA (sm_80), CUDA 13.2 + GCC 16 libstdc++, -O2, no fast-math, build only (no GPU).
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# GitHub runner: clang-23 from apt.llvm.org, with libomp for -fopenmp, and
# the CUDA 13.2 pieces clang needs for NVPTX: nvcc's package (headers,
# libdevice, ptxas, nvlink), cudart, and libcurand-dev, whose header clang's
# CUDA wrapper includes even when cuRAND is unused. Installed only if
# missing; no GPU or driver. clang 23 and CUDA 13.2, as the A100 ids
# (200-207) that run on JLSE.
if ! command -v clang++-23 >/dev/null 2>&1; then
  wget -q https://apt.llvm.org/llvm.sh
  sudo bash llvm.sh 23
  rm -f llvm.sh
  sudo apt-get install -y libomp-23-dev
fi
export CUDA_PATH=/usr/local/cuda-13.2
# cuobjdump: test/resource_usage.py reads the GPU code each test embeds.
if [ ! -x "$CUDA_PATH/bin/ptxas" ] || [ ! -x "$CUDA_PATH/bin/cuobjdump" ]; then
  wget -q https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2404/x86_64/cuda-keyring_1.1-1_all.deb
  sudo dpkg -i cuda-keyring_1.1-1_all.deb
  rm -f cuda-keyring_1.1-1_all.deb
  sudo apt-get update
  sudo apt-get install -y cuda-nvcc-13-2 cuda-cudart-dev-13-2 libcurand-dev-13-2 cuda-cuobjdump-13-2
fi
# ubuntu-24.04 has GCC 16 from the toolchain PPA only.
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo add-apt-repository -y ppa:ubuntu-toolchain-r/test
  sudo apt-get install -y g++-16
fi
# clang picks its GCC by install path, not PATH: GCC 16, as on JLSE.
export FFMT_CLANG_GCC_INSTALL_DIR=/usr/lib/gcc/x86_64-linux-gnu/16
export CXX=clang++-23
export FFMT_FLAGS="-std=c++20 -Wall -Werror --cuda-path=${CUDA_PATH} --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -x cuda --cuda-gpu-arch=sm_80 -L${CUDA_PATH}/lib64 -lcudart -O2 -fno-fast-math"
# The README examples for this programming model: built with the flags
# above and run by the test goal, but not tests (Makefile.id).
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
# For test/resource_usage.py: ptxas names the kernels and reports their spills.
export FFMT_TEST_FLAGS='-Xcuda-ptxas -v'
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=g++-16
# The application programs of test/application (Makefile.id), built only:
# test/resource_usage.py measures them like the test files.
export FFMT_APPLICATION=1
