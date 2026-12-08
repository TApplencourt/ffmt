# Setup for id 309: Kokkos 5.2.2 HIP on MI300X (gfx942), ROCm 10.1.0 hipcc, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-gcc/16.2.0
# clang picks its GCC by install path, not PATH: without this it takes the
# system GCC 14.
export FFMT_CLANG_GCC_INSTALL_DIR=$GCC_HOME/lib/gcc/x86_64-pc-linux-gnu/16.2.0
# ROCm 10.1.0 (TheRock), newer than any /soft module; the tarball
# therock-dist-linux-gfx94X-dcgpu-10.1.0.tar.gz from
# https://stable.repo.amd.com/rocm/core/tarball/, unpacked as is.
export ROCM_PATH=/vast/projects/intel_anl_shared/ffmt-ci/work/tapplencourt/rocm-10.1.0
export PATH=$ROCM_PATH/bin:$PATH
export LD_LIBRARY_PATH=$ROCM_PATH/lib:${LD_LIBRARY_PATH:-}
export HIP_VISIBLE_DEVICES=0
# Built against ROCm 10.1.0 by /vast/projects/intel_anl_shared/ffmt-ci/work/tapplencourt/mi300x/build.sh.
kokkos_prefix=/vast/projects/intel_anl_shared/ffmt-ci/work/tapplencourt/mi300x/install/kokkos-hip
kokkos_libdir=lib
if [ ! -d "$kokkos_prefix/lib" ]; then kokkos_libdir=lib64; fi
export LD_LIBRARY_PATH=$kokkos_prefix/$kokkos_libdir:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/mi300x/install/host-runtime/lib:${LD_LIBRARY_PATH:-}
export CXX=$ROCM_PATH/bin/hipcc
export FMT_DIR=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/third_party/fmt-main
export FFMT_FLAGS="-std=c++20 -Wall -Werror -x hip --offload-arch=gfx942 --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -O2 -fno-fast-math -DFFMT_TEST_KOKKOS=1 -DFFMT_TEST_KOKKOS_SPACE=Kokkos::HIP -isystem$kokkos_prefix/include"
export FFMT_LDFLAGS="-L$kokkos_prefix/$kokkos_libdir -lkokkoscontainers -lkokkoscore -ldl -pthread"
unset kokkos_prefix kokkos_libdir
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
