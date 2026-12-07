// nvcc: a constexpr local of a lambda, used in a constant expression inside
// a nested lambda that captures [&], is rejected: "expression must have a
// constant value", "attempt to access run-time storage".
//
// f.data (array-to-pointer) odr-uses f, so the inner lambda captures it by
// reference, and the id-expression still names the constexpr object, usable
// in constant expressions. Valid C++: g++ 14.3, g++ 16.2 and clang++ 23.1
// accept it with -std=c++20. nvcc accepts it as -x c++ (the host compiler
// only); its own front end rejects it as -x cu. Host code only, no device
// code needed. With f a constexpr reference to a static member, nvcc accepts
// it.
//
// ffmt hit it in dispatch_arg's custom-formatter branch (constexpr auto f =
// decltype(inner)::format_string, then any_spec(f.data, n) in the
// std::apply lambda): formatter and nvptx_o2_ice failed to compile on the
// nvcc ids (212, 213).
//
// Seen with nvcc 12.9.1 and 13.3.1, host g++ 14.
//
//   nvcc -std=c++20 -x cu -c nvcc_constexpr_local_in_nested_lambda.cpp
//
// Expected: compiles. nvcc: "error: expression must have a constant value".
struct str { char data[4]; };
constexpr bool has_brace(const char *s, int n) {
  for (int i = 0; i < n; ++i)
    if (s[i] == '{') return true;
  return false;
}
template <class F> void call(F f) { f(1); }
int main() {
  [&]<typename T>(T) {
    constexpr str f{"a{b"};
    call([&](auto) {
      if constexpr (has_brace(f.data, 3)) {}
    });
  }(0);
}
