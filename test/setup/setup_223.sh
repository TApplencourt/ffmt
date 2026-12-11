# Setup for id 223: Kokkos 5.2.2 CUDA on A40 (sm_86), llvm release-23.1.6 + cuda 13.2.2 + GCC 16.2.0 libstdc++, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module use "/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/modulefiles"
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-gcc/16.2.0
# clang picks its GCC by install path, not PATH: without this it takes the
# system GCC 14.
export FFMT_CLANG_GCC_INSTALL_DIR=$GCC_HOME/lib/gcc/x86_64-pc-linux-gnu/16.2.0
module load llvm/release-23.1.6
module load ffmt-cuda/13.2.2
export CUDA_VISIBLE_DEVICES=0
kokkos_prefix=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/h100/install/kokkos-cuda-sm86-cuda13.2.2
kokkos_libdir=lib
if [ ! -d "$kokkos_prefix/lib" ]; then kokkos_libdir=lib64; fi
export LD_LIBRARY_PATH=$kokkos_prefix/$kokkos_libdir:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/h100/install/host-runtime/lib:${LD_LIBRARY_PATH:-}
export CXX=clang++
export FMT_DIR=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/third_party/fmt-main
export FFMT_FLAGS="-std=c++20 -Wall -Werror -x cuda --cuda-path=$CUDA_PATH -isystem$CUDA_PATH/include/cccl --cuda-gpu-arch=sm_86 -L$CUDA_PATH/lib64 -lcudart --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -O2 -fno-fast-math -DFFMT_TEST_KOKKOS=1 -DFFMT_TEST_KOKKOS_SPACE=Kokkos::Cuda -isystem$kokkos_prefix/include"
export FFMT_EXTRA_FILES="examples/readme1_cuda.cu examples/readme2_cuda.cu"
export FFMT_LDFLAGS="-L$kokkos_prefix/$kokkos_libdir -lkokkoscontainers -lkokkoscore -ldl -pthread -lcuda"
unset kokkos_prefix kokkos_libdir
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
