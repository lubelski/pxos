// Host tests for the Palm-like 3x fonts' compiler (tools/palm3x/fontc.cpp):
// it reads a good grid file, packs a glyph to its ink, and refuses every
// kind of malformed grid with the line it is on. The fonts' own glyph rules
// (heights, baselines, widths) are checked on the compiled fonts in
// test_ui.cpp (test_text_and_fonts).
//
// Build and run: scripts/host_test.sh
#define PALM3X_FONTC_NO_MAIN
#include "../../tools/palm3x/fontc.cpp"

#include <cstdio>
#include <string>

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

// A tiny font: a 4-row line, the baseline under row 3; "l" and the box.
const char* kGood =
    "# a comment\n"
    "font: Tiny\nline: 4\nascent: 3\ncaps: 3\nxheight: 2\ndescent: 1\nfallback: U+FFFD\n"
    "\n"
    "glyph U+006C l\n#..\n#..\n#..\n...\n"
    "\n"
    "glyph U+FFFD\n....\n##..\n##..\n....\n";

std::string replace(std::string s, const std::string& from, const std::string& to) {
  const size_t at = s.find(from);
  if (at == std::string::npos) {
    CHECK(false);
    return s;
  }
  return s.replace(at, from.size(), to);
}

// Parses `text`; true when it fails with an error naming `lineNo`.
bool failsAt(const std::string& text, int lineNo) {
  palm3x::ParsedFont f;
  std::string error;
  if (palm3x::parseFont(text, f, error)) return false;
  return error.rfind("line " + std::to_string(lineNo) + ":", 0) == 0;
}

void test_good() {
  palm3x::ParsedFont f;
  std::string error;
  CHECK(palm3x::parseFont(kGood, f, error));
  CHECK(error.empty());
  CHECK(f.name == "Tiny" && f.line == 4 && f.ascent == 3 && f.descent == 1 && f.fallback == 0xFFFD);
  CHECK(f.glyphs.size() == 2 && f.glyphs[0].codepoint == 'l' && f.glyphs[0].width == 3);
  // "l": one column of three rows on the baseline, one bit each.
  const palm3x::Packed p = palm3x::pack(f, f.glyphs[0]);
  CHECK(p.left == 0 && p.top == -3 && p.w == 1 && p.h == 3);
  CHECK(p.bits.size() == 1 && p.bits[0] == 0xE0);
  // The box: 2 x 2 from row 1, packed with no padding between rows.
  const palm3x::Packed b = palm3x::pack(f, f.glyphs[1]);
  CHECK(b.left == 0 && b.top == -2 && b.w == 2 && b.h == 2 && b.bits.size() == 1 && b.bits[0] == 0xF0);
  // The C++ names the font and points its fallback at the box.
  const std::vector<palm3x::ParsedFont> fonts = {f};
  const std::string src = palm3x::emitSource(fonts);
  CHECK(src.find("{0x006c, 0, 1, 3, 0, -3, 192}") != std::string::npos);
  CHECK(src.find("&kStandardGlyphs[1]}") != std::string::npos);
}

void test_malformed() {
  const std::string g = kGood;
  // A row of another width, a stray character, too few and too many rows.
  CHECK(failsAt(replace(g, "#..\n#..\n#..\n", "#..\n#...\n#..\n"), 12));
  CHECK(failsAt(replace(g, "#..\n#..\n#..\n", "#..\n#x.\n#..\n"), 12));
  CHECK(failsAt(replace(g, "#..\n#..\n#..\n...\n", "#..\n#..\n#..\n"), 10));
  CHECK(failsAt(replace(g, "#..\n#..\n#..\n...\n", "#..\n#..\n#..\n...\n...\n"), 15));
  // Ink in the last column: no spacing.
  CHECK(failsAt(replace(g, "#..\n#..\n#..\n", "#.#\n#..\n#..\n"), 10));
  // Glyphs out of code order, or one twice.
  CHECK(failsAt(replace(g, "glyph U+FFFD", "glyph U+006C"), 16));
  CHECK(failsAt(replace(g, "glyph U+FFFD", "glyph U+0020"), 16));
  // A bad code, a header key missing, unknown, twice, or out of range.
  CHECK(failsAt(replace(g, "glyph U+006C l", "glyph 6C"), 10));
  CHECK(failsAt(replace(g, "xheight: 2\n", ""), 9));
  CHECK(failsAt(replace(g, "caps: 3\n", "caps: 3\nweight: 7\n"), 6));
  CHECK(failsAt(replace(g, "caps: 3\n", "caps: 3\ncaps: 3\n"), 6));
  CHECK(failsAt(replace(g, "descent: 1", "descent: 2"), 10));
  CHECK(failsAt(replace(g, "line: 4", "line: four"), 3));
  // No fallback glyph in the font.
  CHECK(failsAt(replace(g, "fallback: U+FFFD", "fallback: U+0041"), 20));
  // No glyphs at all.
  palm3x::ParsedFont f;
  std::string error;
  CHECK(!palm3x::parseFont("font: Tiny\nline: 4\n", f, error) && !error.empty());
}

}  // namespace

int main() {
  test_good();
  test_malformed();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
