# Setup for id 225: nvc++ -mp=gpu OpenMP offload on A100 (cc80), nvhpc 26.11 (cuda 13.4) + GCC 15.3.0 libstdc++, -O2, -Kieee.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

type module >/dev/null 2>&1 || source /etc/profile >/dev/null 2>&1
module use /vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/software/x86_64/modulefiles
# Sets NVLOCALRC: nvc++ uses GCC 15.3.0's libstdc++, not the system GCC 7.5's,
# which has no C++20 headers.
module load ffmt-nvhpc/26.11
export CUDA_VISIBLE_DEVICES=0
export OMP_TARGET_OFFLOAD=MANDATORY   # fail rather than fall back to the host
export CXX=nvc++
# -Kieee: nvc++ has no -fno-fast-math; this is its strict IEEE mode.
export FFMT_FLAGS="-std=c++20 -Wall -Werror -mp=gpu -gpu=cc80 -O2 -Kieee"
# The README examples for this programming model: built with the flags
# above and run by the test goal, but not tests (Makefile.id).
export FFMT_EXTRA_FILES="examples/readme1_omp.cpp examples/readme2_omp.cpp"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
module load ffmt-gcc/16.2.0
export FFMT_ORACLE_CXX=$GCC_HOME/bin/g++
