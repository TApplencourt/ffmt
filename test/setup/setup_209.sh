# Setup for id 209: GitHub LLVM 23.1.8 release clang OpenMP offload to NVPTX (sm_80), with its offload runtimes built from source, CUDA 13.2 + GCC 16 libstdc++, -O2, no fast-math, build only (no GPU).
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# GitHub runner: clang from the LLVM 23.1.8 release, which, like apt.llvm.org,
# has no OpenMP offload runtime. Without its NVPTX device runtime the regions
# stay functions of their own, and without libomptarget nothing links: the
# GPU code would not be the code that runs, which test/resource_usage.py
# reads in each test executable. So the setup builds them from the same tag
# (a minute): libomp and libomptarget for the host, the OpenMP device runtime
# and libc (printf) for NVPTX, installed where clang looks for them. Of the
# release (12 GB unpacked) it keeps what 209 uses; LLVM's libraries and
# headers only build the host runtime. Installed only if missing; the
# workflow caches it.
llvm=${FFMT_LLVM_PREFIX:-$HOME/llvm-23.1.8}
if [ ! -f "$llvm/lib/nvptx64-nvidia-cuda/libompdevice.a" ]; then
  (
    set -e
    # LLVMSupport links zstd and zlib, LLVM's cmake package finds libxml2,
    # and libc generates its headers with PyYAML.
    sudo apt-get install -y libzstd-dev zlib1g-dev libxml2-dev python3-yaml
    v=23.1.8 rel=LLVM-23.1.8-Linux-X64
    work=$(mktemp -d)
    cd "$work"
    curl -fsSL "https://github.com/llvm/llvm-project/releases/download/llvmorg-$v/$rel.tar.xz" |
      tar -xJ --wildcards "$rel/bin/clang" "$rel/bin/clang++" "$rel/bin/clang-23" \
        "$rel/bin/clang-linker-wrapper" "$rel/bin/clang-nvlink-wrapper" "$rel/bin/llvm-offload-binary" \
        "$rel/bin/clang-offload-packager" "$rel/bin/llvm-ar" "$rel/bin/llvm-ranlib" "$rel/bin/llvm-nm" \
        "$rel/bin/llvm-link" "$rel/lib/clang" "$rel/lib/cmake/llvm" "$rel/lib/libLLVM*.a" \
        "$rel/include/llvm" "$rel/include/llvm-c"
    curl -fsSL "https://github.com/llvm/llvm-project/archive/refs/tags/llvmorg-$v.tar.gz" | tar -xz
    rm -rf "$llvm"
    mv "$rel" "$llvm"
    src=$work/llvm-project-llvmorg-$v/runtimes
    # LLVM's cmake package checks that every file it exports exists: empty
    # stand-ins for the tools and libraries left in the release.
    grep -ho '${_IMPORT_PREFIX}/[^"]*' "$llvm"/lib/cmake/llvm/LLVMExports-*.cmake |
      sed "s#\${_IMPORT_PREFIX}#$llvm#" | while read -r f; do [ -e "$f" ] || : >"$f"; done
    flags=(-DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER="$llvm/bin/clang"
      -DCMAKE_CXX_COMPILER="$llvm/bin/clang++" -DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=ON
      -DCMAKE_INSTALL_PREFIX="$llvm")
    cmake -S "$src" -B host "${flags[@]}" -DLLVM_ENABLE_RUNTIMES="openmp;offload" \
      -DLLVM_DIR="$llvm/lib/cmake/llvm" -DLIBOMPTARGET_PLUGINS_TO_BUILD=cuda
    cmake --build host --target install -j "$(nproc)"
    cmake -S "$src" -B nvptx "${flags[@]}" -DLLVM_ENABLE_RUNTIMES="openmp;libc" \
      -DLLVM_RUNTIMES_TARGET=nvptx64-nvidia-cuda -DLLVM_DEFAULT_TARGET_TRIPLE=nvptx64-nvidia-cuda \
      -DLLVM_LIBC_FULL_BUILD=ON
    cmake --build nvptx --target install -j "$(nproc)"
    # Keep include/nvptx64-nvidia-cuda: clang links the GPU libc only when
    # its headers are there.
    rm -rf "$llvm/lib/cmake" "$llvm"/lib/libLLVM*.a "$llvm/include/llvm" "$llvm/include/llvm-c"
    find "$llvm" -type f -empty -delete
    rm -rf "$work"
  ) || exit 1
fi
# The CUDA 13.2 pieces clang needs for NVPTX: nvcc's package (headers,
# libdevice, ptxas, nvlink), cudart, and libcurand-dev, whose header clang's
# CUDA wrapper includes even when cuRAND is unused; cuobjdump, which
# test/resource_usage.py runs on the GPU code. No GPU or driver. clang 23
# and CUDA 13.2, as the A100 ids (200-207) that run on JLSE.
export CUDA_PATH=/usr/local/cuda-13.2
if [ ! -x "$CUDA_PATH/bin/ptxas" ] || [ ! -x "$CUDA_PATH/bin/cuobjdump" ]; then
  wget -q https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2404/x86_64/cuda-keyring_1.1-1_all.deb
  sudo dpkg -i cuda-keyring_1.1-1_all.deb
  rm -f cuda-keyring_1.1-1_all.deb
  sudo apt-get update
  sudo apt-get install -y cuda-nvcc-13-2 cuda-cudart-dev-13-2 libcurand-dev-13-2 cuda-cuobjdump-13-2
fi
# ubuntu-24.04 has GCC 16 from the toolchain PPA only.
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo add-apt-repository -y ppa:ubuntu-toolchain-r/test
  sudo apt-get install -y g++-16
fi
# clang picks its GCC by install path, not PATH: GCC 16, as on JLSE.
export FFMT_CLANG_GCC_INSTALL_DIR=/usr/lib/gcc/x86_64-linux-gnu/16
export CXX=$llvm/bin/clang++
unset llvm
export FFMT_FLAGS="-std=c++20 -Wall -Werror --cuda-path=${CUDA_PATH} --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -fopenmp --offload-arch=sm_80 -O2 -fno-fast-math"
# The README examples for this programming model: built with the flags
# above and run by the test goal, but not tests (Makefile.id).
export FFMT_EXTRA_FILES="examples/readme1_omp.cpp examples/readme2_omp.cpp"
# For test/resource_usage.py: ptxas names the kernels and reports their
# spills. -save-temps=obj: the PTX ptxas compiles, beside the executable,
# for the spills of each kernel's callees (see parse_ptxas).
export FFMT_TEST_FLAGS='-Xcuda-ptxas -v -save-temps=obj'
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=g++-16
