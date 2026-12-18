// Prints longer than FFMT_BUFFER_SIZE, as in test_buffer_cap.cpp, that also
// use a spec only the buffer path has: {:b}, '#' with a width, dynamic
// precision, '^', {:a}. A file of its own, so that an id that cannot compile
// it loses only these tests (test/configs.json lists them under
// failed_to_compile).
#ifndef TEST_INC
#define TEST_NAME buffer_cap_buffer_only
#define TEST_INC "test_buffer_cap_buffer_only.cpp"
#include "test_body.inc"
#else

// ── Writes near the buffer cap ────────────────────────────────────────────────
#define FILL120 "........................................................................................................................"
// Each case starts with 120 filler chars so the next write straddles the
// 128-byte cap. Before the fix these wrote past fmt_buf::data (up to 23 bytes
// for 64 binary digits) — invisible in the truncated output, so they only
// fail under -fsanitize=address. Keep running the host suite with ASan.
RUN(PRINT("{}{:b}\n", FILL120, ~0ull));                       // write_uint_raw, base 2
RUN(PRINT("{}{:a}\n", FILL120, 1e300));                       // hex-float exponent digits
#undef FILL120

// ── Wide widths ───────────────────────────────────────────────────────────────
RUN(PRINT("{:#200x}\n", 0xff));     // prefix+overflow: hits prefix-bound check
RUN(PRINT("{:^200s}\n", "x"));      // center align with truncation

// ── Huge dynamic precision: used to write ~1000 bytes past the buffer ────────
RUN(PRINT("{:.{}f}\n", 1.5, 1000));
RUN(PRINT("{:.{}e}\n", 1.0 / 3.0, 5000));

// ── Huge dynamic width and precision: used to overflow int ───────────────────
// In pad_in_place (no padding, or a write far past the buffer) and in fmt_g.
// A 2-byte fill: the cut does not split it.
RUN(PRINTLN("a{:>{}}", 42, std::numeric_limits<int>::max()));
RUN(PRINTLN("{:0{}}", 42, std::numeric_limits<int>::max()));
RUN(PRINT("{:.{}g}\n", 1e-4, std::numeric_limits<int>::max()));
RUN(PRINTLN("{:é>{}}", 42, std::numeric_limits<int>::max()));

// ── A multi-byte fill whose last code point does not fit before the cap ────
// The line is cut there and ends in '~' (padding, then the leftover width).
RUN(PRINT("a{:é>{}}", 42, 300));    // 2-byte fill stops 1 byte short
RUN(PRINT("a{:😀>{}}", 42, 300));   // 4-byte fill stops 3 bytes short
RUN(PRINT("a{:😀<{}}", 42, 300));   // the same in push_n (right padding)

#endif
