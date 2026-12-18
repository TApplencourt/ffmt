# Setup for id 310: GitHub ROCm 10.1.0 HIP (gfx942), -O2, no fast-math, build only (no GPU).
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# GitHub runner: ROCm 10.1.0 from AMD's stable wheel index, in a virtual
# environment (no root, no apt; about 4 GB, cached by the workflow). Its
# hipcc builds for MI300X (gfx942), as id 305 does on JLSE; there is no GPU
# to run on. Installed only if missing.
rocm_venv=${FFMT_ROCM_VENV:-$HOME/rocm-10.1.0}
if [ ! -x "$rocm_venv/bin/rocm-sdk" ]; then
  python3 -m venv "$rocm_venv" &&
    "$rocm_venv/bin/pip" install -q --index-url https://stable.repo.amd.com/rocm/whl-next/ \
      "rocm[devel]==10.1.0" || exit 1
fi
export ROCM_PATH=$("$rocm_venv/bin/rocm-sdk" path --root)
export PATH=$ROCM_PATH/bin:$PATH
# ubuntu-24.04 has GCC 16 from the toolchain PPA only.
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo add-apt-repository -y ppa:ubuntu-toolchain-r/test
  sudo apt-get install -y g++-16
fi
# clang picks its GCC by install path, not PATH: GCC 16, as on JLSE.
export FFMT_CLANG_GCC_INSTALL_DIR=/usr/lib/gcc/x86_64-linux-gnu/16
export CXX=$ROCM_PATH/bin/hipcc
export FFMT_FLAGS="-std=c++20 -Wall -Werror --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -x hip --offload-arch=gfx942 -O2 -fno-fast-math"
unset rocm_venv
# For test/resource_usage.py: the compiler reports each kernel's registers, scratch and spills.
export FFMT_TEST_FLAGS='-Rpass-analysis=kernel-resource-usage'
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=g++-16
# The application programs of test/application (Makefile.id), built only:
# test/resource_usage.py measures them like the test files.
export FFMT_APPLICATION=1
