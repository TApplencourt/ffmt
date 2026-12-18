# Setup for id 108: GitHub icpx SYCL, AOT for PVC, -O2, no fast-math, build only (no GPU).
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# GitHub runner: icpx from Intel's oneAPI apt repo (oneAPI 2026.2) and a
# current ocloc for the ahead-of-time PVC build, so IGC's codegen is checked
# at build time; there is no GPU to run on. Installed only if missing. ocloc
# and the IGC it loads are pinned release .debs from Intel's GitHub, not the
# Launchpad PPA (ppa:kobuk-team/intel-graphics), to avoid its outages.
# noble's own ocloc is too old for the SPIR-V current icpx emits.
if [ ! -f /opt/intel/oneapi/setvars.sh ]; then
  wget -qO- https://apt.repos.intel.com/intel-gpg-keys/GPG-PUB-KEY-INTEL-SW-PRODUCTS.PUB \
    | sudo gpg --dearmor -o /usr/share/keyrings/oneapi-archive-keyring.gpg
  echo "deb [signed-by=/usr/share/keyrings/oneapi-archive-keyring.gpg] https://apt.repos.intel.com/oneapi all main" \
    | sudo tee /etc/apt/sources.list.d/oneAPI.list
  wget -q \
    https://github.com/intel/intel-graphics-compiler/releases/download/v2.42.6/intel-igc-core-2_2.42.6+23070_amd64.deb \
    https://github.com/intel/intel-graphics-compiler/releases/download/v2.42.6/intel-igc-opencl-2_2.42.6+23070_amd64.deb \
    https://github.com/intel/compute-runtime/releases/download/26.40.40196.8/intel-ocloc_26.40.40196.8-0_amd64.deb || exit 1
  sudo apt-get update
  sudo apt-get install -y intel-oneapi-compiler-dpcpp-cpp-2026.2 ./intel-*.deb
  sudo ldconfig   # IGC's .debs put libigc in /usr/local/lib and do not run it
fi
set --   # setvars.sh reads the caller's "$@" as its own arguments
source /opt/intel/oneapi/setvars.sh
# ubuntu-24.04 has GCC 16 from the toolchain PPA only.
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo add-apt-repository -y ppa:ubuntu-toolchain-r/test
  sudo apt-get install -y g++-16
fi
# icpx picks its GCC by install path, not PATH: GCC 16, as on JLSE.
export CXX=icpx
export FFMT_FLAGS='-std=c++20 -Wall -Werror --gcc-install-dir=/usr/lib/gcc/x86_64-linux-gnu/16 -fsycl -fsycl-targets=spir64_gen -Xsycl-target-backend "-device pvc" -O2 -fno-fast-math'
# The README examples for this programming model: built with the flags
# above and run by the test goal, but not tests (Makefile.id).
export FFMT_EXTRA_FILES="examples/readme1_sycl.cpp examples/readme2_sycl.cpp"
# For test/resource_usage.py: IGC dumps each kernel's code, whose registers
# are the ones the kernel uses (.ze_info only has the GRF mode, 128 or 256).
export IGC_ShaderDumpEnable=1 IGC_DumpToCustomDir="$PWD/build/id-108/igc"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=g++-16
# The application programs of test/application (Makefile.id), built only:
# test/resource_usage.py measures them like the test files.
export FFMT_APPLICATION=1
