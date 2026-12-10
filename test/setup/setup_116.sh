# Setup for id 116: Kokkos 5.2.2 SYCL on Chiatta Max 1550, Intel LLVM 7.2.0 clang++, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
export LD_LIBRARY_PATH=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/chiatta/install/intel-llvm/lib:${LD_LIBRARY_PATH:-}
export PATH=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/chiatta/install/intel-llvm/bin:$PATH
export ONEAPI_DEVICE_SELECTOR=level_zero:gpu
unset ZE_AFFINITY_MASK
kokkos_prefix=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/chiatta/install/kokkos-sycl
kokkos_libdir=lib
if [ ! -d "$kokkos_prefix/lib" ]; then kokkos_libdir=lib64; fi
export LD_LIBRARY_PATH=$kokkos_prefix/$kokkos_libdir:$LD_LIBRARY_PATH
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-gcc/16.2.0
# clang picks its GCC by install path, not PATH: without this it takes
# the system GCC 14.
export FFMT_CLANG_GCC_INSTALL_DIR=$GCC_HOME/lib/gcc/x86_64-pc-linux-gnu/16.2.0
export CXX=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/chiatta/install/intel-llvm/bin/clang++
export FMT_DIR=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/third_party/fmt-main
export FFMT_FLAGS="-std=c++20 -Wall -Werror --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -fsycl -include sycl/sycl.hpp -O0 -fno-fast-math -DFFMT_TEST_KOKKOS=1 -DFFMT_TEST_KOKKOS_SPACE=Kokkos::SYCL -isystem$kokkos_prefix/include"
export FFMT_EXTRA_FILES="examples/readme1_sycl.cpp examples/readme2_sycl.cpp"
export FFMT_LDFLAGS="-L$kokkos_prefix/$kokkos_libdir -lkokkoscontainers -lkokkoscore -ldl -pthread"
unset kokkos_prefix kokkos_libdir
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
