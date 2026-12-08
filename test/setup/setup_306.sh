# Setup for id 306: AdaptiveCpp 25.10.0 generic/SSCP on MI300X (gfx942), LLVM 20.1.8, ROCm 10.1.0, -O0, no fast-math.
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
acpp=/vast/projects/intel_anl_shared/ffmt-ci/work/tapplencourt/mi300x/install/adaptivecpp
export ACPP_VISIBILITY_MASK=hip   # the GPU backend only: fail rather than fall back to the host
export PATH=$acpp/bin:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/install/llvm20-shared/bin:$PATH
export LD_LIBRARY_PATH=$acpp/lib:$acpp/lib64:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/install/llvm20-shared/lib:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/install/llvm20-shared/lib/x86_64-unknown-linux-gnu:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/mi300x/install/host-runtime/lib:${LD_LIBRARY_PATH:-}
export CXX=$acpp/bin/acpp
export FMT_DIR=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/third_party/fmt-main
export FFMT_FLAGS="-std=c++20 -Wall -Werror --acpp-targets=generic --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -O0 -fno-fast-math"
export FFMT_EXTRA_FILES="examples/readme1_sycl.cpp examples/readme2_sycl.cpp"
export FFMT_LDFLAGS=-no-pie
# AdaptiveCpp's generic target compiles each kernel when it is first
# launched, a few seconds per RUN: the float sweeps and floats run for minutes,
# past Makefile.id's 60 s default.
export FFMT_TIMEOUT=600
unset acpp
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
