# Setup for id 011: host clang++ 23 (ubuntu-26.04), buffer path, ASan+UBSan, -O2, no fast-math.
# Sourced by test/run_id.sh; must export CXX and FFMT_FLAGS.

# clang 23 from apt.llvm.org, installed if missing (libclang-rt: the
# sanitizer and profile runtimes; llvm: llvm-cov and llvm-profdata); another
# clang version is another id.
if ! command -v clang++-23 >/dev/null 2>&1; then
  wget -q https://apt.llvm.org/llvm.sh
  sudo bash llvm.sh 23
  rm -f llvm.sh
  sudo apt-get install -y libclang-rt-23-dev llvm-23
fi
if ! command -v g++-16 >/dev/null 2>&1; then
  sudo apt-get update && sudo apt-get install -y g++-16
fi
# clang picks its GCC by install path, not PATH: GCC 16, as on JLSE.
export FFMT_CLANG_GCC_INSTALL_DIR=/usr/lib/gcc/x86_64-linux-gnu/16
export CXX=clang++-23
# -fno-sanitize=bool: libstdc++'s std::basic_format_arg keeps a `bool
# _M_bool` in a union initialised through `_M_none()`, so `_S_get<bool>`
# loads a 0 byte that UBSan reports as an invalid bool. The load is in
# <format>, not in ffmt, so only that one check is turned off.
export UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
export ASAN_OPTIONS=detect_leaks=1:strict_string_checks=1:detect_stack_use_after_return=1
export FFMT_FLAGS="-std=c++20 -Wall -Werror --gcc-install-dir=$FFMT_CLANG_GCC_INSTALL_DIR -O2 -fno-fast-math -DFFMT_BUFFER_PATH=1 -fsanitize=address,undefined -fno-sanitize=bool"
# A host example the buffer path can print (the specifiers path rejects its
# specs): built and run by the test goal, but not a test (Makefile.id).
export FFMT_EXTRA_FILES="examples/ccpreference_print.cpp"
# The {fmt} reference (Makefile.id): GCC 16 builds it on every id.
export FFMT_ORACLE_CXX=g++-16
