// Prints longer than the buffer path's FFMT_BUFFER_SIZE (128 bytes). Every
// such case lives here or in test_buffer_cap_buffer_only.cpp, and nowhere
// else: the reference (ffmt_reference, capture.hpp) cuts {fmt}'s output where
// the buffer path does, a cut that no other file reaches. The specifiers path
// has no cap and prints the whole line, so test/configs.json expects these to
// fail there. Cases that also use a spec the specifiers path cannot compile
// go to test_buffer_cap_buffer_only.cpp.
#ifndef TEST_INC
#define TEST_NAME buffer_cap
#define TEST_INC "test_buffer_cap.cpp"
#include "test_body.inc"
#else

// ── Writes near the buffer cap ────────────────────────────────────────────────
#define FILL120 "........................................................................................................................"
RUN(PRINT("{}{:o}\n", FILL120, ~0ull));                       // write_uint_raw, base 8
RUN(PRINT("{}{}\n", FILL120, ~0ull));                         // write_arg_default
RUN(PRINT("{}{}\n", FILL120, reinterpret_cast<void*>(0x123456789abcdef0ULL)));
RUN(PRINT("{}{:p}\n", FILL120, reinterpret_cast<void*>(0x123456789abcdef0ULL)));
RUN(PRINT("{}{}{}\n", FILL120, FILL120, 12345));              // already full
// println keeps its '\n' even when the line is truncated; before the fix the
// next line was glued onto the truncated one.
RUN(PRINTLN("{}{}", FILL120, FILL120));
// {} of a float near the cap: the sign, then the digits that fit.
RUN(PRINT("{}{}\n", FILL120, -1.2345678901234567e-300));     // 8 left: sign + 7
RUN(PRINT("{}.......{}\n", FILL120, -1.5));                    // 1 left: the sign only
RUN(PRINT("{}........{}\n", FILL120, -1.5));                   // full
// Alternate hex prefix at the cap.
RUN(PRINT("{}{:#X}\n", FILL120, ~0ull));                      // prefix + base 16

// ── Wide widths ───────────────────────────────────────────────────────────────
// The truncation branches in pad_in_place.
RUN(PRINT("{:200d}\n", 7));         // plain lpad overflow
RUN(PRINT("{:+200d}\n", 7));        // sign+overflow: hits sign-bound check
RUN(PRINT("{:0200d}\n", 7));        // zero-pad+overflow: hits zfill-bound check
RUN(PRINT("{:150.2f}\n", 3.14));
// Width above 255 (stored in 8 bits, {:300} padded to 44).
RUN(PRINT("[{:300}]\n", 1));
RUN(PRINT("[{:<1000}]\n", -7));

// ── Floats whose digits run past the cap ──────────────────────────────────────
RUN(PRINT("{:f}\n", 1.7976931348623157e308));          // 309 integer digits
RUN(PRINT("{:.150e}\n", 1.0 / 3.0));
// Precision above 127 (stored in 8 bits, it wrapped negative).
RUN(PRINT("{:.200f}\n", 0.1));

// ── Fixed sweeps of large doubles ─────────────────────────────────────────────
// The part of test_float_sweep_fixed.cpp's {:f} sweeps whose lines do not fit
// (SWEEP_FIXED_FITS, sweep_values.inc). After every RUN(...): the resource
// check (test/resource_usage.py) numbers the kernels by the RUN( lines.
#include "sweep_values.inc"
SWEEP_DOUBLES_EXP("{:f}", SWEEP_FIXED_FITS, 0x7FF);
SWEEP_DOUBLES_EXP("{:.0f}", SWEEP_FIXED_FITS, 0x7FF);
SWEEP_DOUBLES_EXP("{:.3f}", SWEEP_FIXED_FITS, 0x7FF);
SWEEP_DOUBLES_EXP("{:.17f}", SWEEP_FIXED_FITS, 0x7FF);
#undef SWEEP_FLOATS
#undef SWEEP_DOUBLES
#undef SWEEP_DOUBLES_EXP
#undef SWEEP_FIXED_FITS
#undef XORSHIFT

// '#' adds a point to a shortest float cut at the cap: "1.e~" (was "1e+~").
RUN(PRINT("{}...{:#}\n", FILL120, 1e20));

// ── The cut: a line has FFMT_BUFFER_SIZE - 1 bytes, '\n' included ──────────
// A longer one ends in '~', never inside a UTF-8 code point.
RUN(PRINT("{}......{}", FILL120, 'x'));        // 127 bytes: fits
RUN(PRINT("{}.......{}", FILL120, 'x'));       // 128: cut
RUN(PRINTLN("{}.....{}", FILL120, 'x'));       // 126 and '\n': fits
RUN(PRINTLN("{}......{}", FILL120, 'x'));      // 127 and '\n': cut, keeps '\n'
RUN(PRINT("{}.....{}", FILL120, "éé"));        // 2-byte argument at the cut
RUN(PRINT(FILL120 "....€{}", 1));              // 3-byte literal at the cut
RUN(PRINT("{}...{}x", FILL120, "😀"));         // 4-byte argument at the cut
#undef FILL120

#endif
