# Setup for id 115: chipStar 4b91fc6 HIP over Level Zero on Chiatta Max 1550, LLVM 23.1.2 SPIR-V backend, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /soft/modulefiles
module load intel/oneapi/release/2026.2.0 compiler
export LD_LIBRARY_PATH=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/chiatta/install/chipstar-20261119-23-Release/lib:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/chiatta/install/chipstar-20261119-23-Release/lib64:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/install/clang-chip-spv-23-20261119-23-Release/lib:${LD_LIBRARY_PATH:-}
export PATH=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/chiatta/install/chipstar-20261119-23-Release/bin:/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/install/clang-chip-spv-23-20261119-23-Release/bin:$PATH
export CHIP_BE=level0
export CHIP_DEVICE_TYPE=gpu
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
module load ffmt-gcc/16.2.0
# clang picks its GCC by install path, not PATH: without this it takes
# the /soft GCC 13.3.0.
export FFMT_CLANG_GCC_INSTALL_DIR=$GCC_HOME/lib/gcc/x86_64-pc-linux-gnu/16.2.0
export CXX=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/chiatta/install/chipstar-20261119-23-Release/bin/hipcc
export FMT_DIR=/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/third_party/fmt-main
export FFMT_FLAGS="-std=c++20 -Wall -Werror --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -x hip -O2 -fno-fast-math"
# chipStar compiles the kernels' SPIR-V through Level Zero when the program
# first launches them, unless its module cache has them: uncached at -O0,
# the float and hexfloat sweeps take over a minute, past Makefile.id's 60 s
# default.
export FFMT_TIMEOUT=600
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
