# Setup for id 70: AdaptiveCpp 25.10.0 generic/SSCP on A40 (sm_86), LLVM 20.1.8, -O0, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

case ${FFMT_RUNTIME_ROOT:-} in
  /*) ;;
  *) echo "setup_70.sh: FFMT_RUNTIME_ROOT must be an absolute path" >&2; return 1 ;;
esac
type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module load gcc/13.3.0
module load cuda/12.9.1
export CUDA_VISIBLE_DEVICES=0
export ACPP_VISIBILITY_MASK=cuda   # the GPU backend only: fail rather than fall back to the host
export PATH=$FFMT_RUNTIME_ROOT/software/h100/install/adaptivecpp/bin:$FFMT_RUNTIME_ROOT/software/x86_64/install/llvm20-shared/bin:$PATH
export LD_LIBRARY_PATH=$FFMT_RUNTIME_ROOT/software/h100/install/adaptivecpp/lib:$FFMT_RUNTIME_ROOT/software/h100/install/adaptivecpp/lib64:$FFMT_RUNTIME_ROOT/software/x86_64/install/llvm20-shared/lib:$FFMT_RUNTIME_ROOT/software/x86_64/install/llvm20-shared/lib/x86_64-unknown-linux-gnu:$FFMT_RUNTIME_ROOT/software/h100/install/host-runtime/lib:${LD_LIBRARY_PATH:-}
export CXX=$FFMT_RUNTIME_ROOT/software/h100/install/adaptivecpp/bin/acpp
export FMT_DIR=$FFMT_RUNTIME_ROOT/third_party/fmt-main
export FFMT_FLAGS="-std=c++20 -Wall -Werror --acpp-targets=generic -O0 -fno-fast-math"
export FFMT_EXTRA_FILES="examples/readme1_sycl.cpp examples/readme2_sycl.cpp"
export FFMT_LDFLAGS=-no-pie
# AdaptiveCpp's generic target compiles each kernel when it is first
# launched, a few seconds per RUN: float_sweep and floats run for minutes,
# past Makefile.id's 60 s default.
export FFMT_TIMEOUT=600
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
oracle=${FFMT_RUNTIME_ROOT:?FFMT_RUNTIME_ROOT must be set}/software/x86_64/install/gcc-16.2.0
export FFMT_ORACLE_CXX=$oracle/bin/g++
export LD_LIBRARY_PATH=$oracle/lib64:${LD_LIBRARY_PATH:-}   # its libstdc++ first
unset oracle
