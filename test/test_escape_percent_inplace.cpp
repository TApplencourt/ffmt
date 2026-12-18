// White-box test of buffer_path::escape_percent_inplace.
// A file of its own, so that an id that cannot compile it loses only these
// tests (test/configs.json lists them under failed_to_compile).
#ifndef TEST_INC
#define TEST_NAME escape_percent_inplace
#define TEST_INC "test_escape_percent_inplace.cpp"
#include "test_body.inc"
#else
// ── escape_percent_inplace (runs on the host; the kernel prints the result) ─
// The ACPP device emit escapes % → %% in place. When the escaped text no
// longer fits, it is cut like any line (end_line): the longest fitting
// prefix (never half of a %% pair, nor of a code point) and a '~', and it
// keeps println's trailing '\n'. Before the fix the right-to-left copy
// overran unread source bytes and the output came out as "%%%%…".
{
  // n bytes (a whole line: at most FFMT_BUFFER_SIZE - 1 with the '\n'):
  // kind 0, ASCII with a '%' every 10; kind 1, with an 'é' every 10 as
  // well; kind 2, an 'a' then only '%', so that the room for the '~' drops
  // a "%%".
  auto make_input = [](int n, bool nl, int kind) {
    std::string in;
    for (int i = 0; (int)in.size() < n; i++) {
      if (kind == 2) in += i == 0 ? 'a' : '%';
      else if (i % 10 == 9) in += '%';
      else if (kind == 1 && i % 10 == 4 && (int)in.size() + 2 <= n) in += "é";
      else in += char('a' + i % 10);
    }
    if (nl) in += '\n';
    return in;
  };
  for (int kind : {0, 1, 2}) {
  for (int n : {5, 100, 116, 117, 118, 126}) {
    for (bool nl : {false, true}) {
      std::string in = make_input(n, nl, kind);
#ifdef FFMT_STD_PATH
      // Reference: escape code point by code point; if all of it does not
      // fit, the prefix that fits with a '~'.
      std::string body = nl ? in.substr(0, in.size() - 1) : in, all, want;
      size_t room = FFMT_BUFFER_SIZE - 1 - (nl ? 1 : 0);
      std::vector<std::string> units;
      for (size_t i = 0; i < body.size();) {
        size_t k = 1;
        while (i + k < body.size() && (static_cast<unsigned char>(body[i + k]) & 0xC0) == 0x80) k++;
        units.push_back(body[i] == '%' ? "%%" : body.substr(i, k));
        i += k;
      }
      for (auto &u : units) all += u;
      if (all.size() <= room) want = all;
      else {
        for (auto &u : units) {
          if (want.size() + u.size() > room - 1) break;
          want += u;
        }
        want += '~';
      }
      if (nl) want += '\n';
      RUN(printf("[%s]\n", want.c_str()));
#else
      ffmt::detail::fmt_buf b;
      for (char c : in) b.data[b.len++] = c;
      ffmt::detail::buffer_path::escape_percent_inplace(b);
      b.data[b.len] = '\0';
#if defined(FFMT_ACPP)
      RUN({
        ffmt::detail::fmt_buf part;
        part.push('[');
        ffmt::detail::buffer_path::flush_buf(part);
        for (int pos = 0; pos < b.len; pos += 64) {
          part.len = 0;
          for (int offset = 0; offset < 64 && pos + offset < b.len; ++offset)
            part.push(b.data[pos + offset]);
          ffmt::detail::buffer_path::flush_buf(part);
        }
        part.len = 0;
        part.push(']');
        part.push('\n');
        ffmt::detail::buffer_path::flush_buf(part);
      });
#else
      RUN(printf("[%s]\n", b.data));
#endif
#endif
    }
  }
  }
}

#endif
