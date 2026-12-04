# Setup for id 83: Kokkos 5.2.2 SYCL on Chiatta Max 1550, Intel LLVM 7.2.0 clang++, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

case ${FFMT_RUNTIME_ROOT:-} in
  /*) ;;
  *) echo "setup_83.sh: FFMT_RUNTIME_ROOT must be an absolute path" >&2; return 1 ;;
esac
type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
export LD_LIBRARY_PATH=$FFMT_RUNTIME_ROOT/software/chiatta/install/intel-llvm/lib:${LD_LIBRARY_PATH:-}
export PATH=$FFMT_RUNTIME_ROOT/software/chiatta/install/intel-llvm/bin:$PATH
export ONEAPI_DEVICE_SELECTOR=level_zero:gpu
unset ZE_AFFINITY_MASK
kokkos_prefix=$FFMT_RUNTIME_ROOT/software/chiatta/install/kokkos-sycl
kokkos_libdir=lib
if [ ! -d "$kokkos_prefix/lib" ]; then kokkos_libdir=lib64; fi
export LD_LIBRARY_PATH=$kokkos_prefix/$kokkos_libdir:$LD_LIBRARY_PATH
export CXX=$FFMT_RUNTIME_ROOT/software/chiatta/install/intel-llvm/bin/clang++
export FMT_DIR=$FFMT_RUNTIME_ROOT/third_party/fmt-main
export FFMT_FLAGS="-std=c++20 -Wall -Werror -fsycl -include sycl/sycl.hpp -O2 -fno-fast-math -DFFMT_TEST_KOKKOS=1 -DFFMT_TEST_KOKKOS_SPACE=Kokkos::SYCL -isystem$kokkos_prefix/include"
export FFMT_EXTRA_FILES="examples/readme1_sycl.cpp examples/readme2_sycl.cpp"
export FFMT_LDFLAGS="-L$kokkos_prefix/$kokkos_libdir -lkokkoscontainers -lkokkoscore -ldl -pthread"
unset kokkos_prefix kokkos_libdir
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
oracle=${FFMT_RUNTIME_ROOT:?FFMT_RUNTIME_ROOT must be set}/software/x86_64/install/gcc-16.2.0
export FFMT_ORACLE_CXX=$oracle/bin/g++
export LD_LIBRARY_PATH=$oracle/lib64:${LD_LIBRARY_PATH:-}   # its libstdc++ first
unset oracle
