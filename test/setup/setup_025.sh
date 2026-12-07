# Setup for id 025: Kokkos 5.2.2 Serial on Rome, g++ 16.2.0, buffer path, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

kokkos_prefix=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/rome/install/kokkos-serial
kokkos_libdir=lib
if [ ! -d "$kokkos_prefix/lib" ]; then kokkos_libdir=lib64; fi
export LD_LIBRARY_PATH=$kokkos_prefix/$kokkos_libdir:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/rome/install/host-runtime/lib:${LD_LIBRARY_PATH:-}
type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-gcc/16.2.0
export CXX=$GCC_HOME/bin/g++
export FMT_DIR=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/third_party/fmt-main
export FFMT_FLAGS="-std=c++20 -Wall -Werror -O0 -fno-fast-math -DFFMT_BUFFER_PATH=1 -DFFMT_TEST_KOKKOS=1 -DFFMT_TEST_KOKKOS_SPACE=Kokkos::Serial -isystem$kokkos_prefix/include"
export FFMT_EXTRA_FILES="examples/ccpreference_print.cpp"
export FFMT_LDFLAGS="-L$kokkos_prefix/$kokkos_libdir -lkokkoscontainers -lkokkoscore -ldl -pthread"
unset kokkos_prefix kokkos_libdir
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$CXX
