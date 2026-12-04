// Fonts: a viewer of the pixel fonts every screen draws in (docs/fonts.md),
// to judge them on the panel itself (docs/fonts-app.md). A font is a family
// and one of four styles (its Standard and Bold, and the two sizes of
// display digits), chosen in two pickers under the title row, apart
// from the default font; four views show it at the panel's pixels: every
// glyph in a grid, one glyph enlarged with its metrics, sample text, and the
// sizes side by side; and a test card of round 2's questions (Options >
// Test Card). The family picker lists round 2's draft families after the
// default font's, Standard only. The screen's own text stays in the default font. It
// changes no settings and writes no records; where it was left is kept as
// its state (as-fonts), as the other apps keep theirs.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"

namespace ui {

const char* const kFontsStyleNames[kFontsStyleCount] = {"Standard", "Bold", "Digits Medium", "Digits Large"};

namespace {

enum FontsState : int { kFontsStateFamily, kFontsStateStyle, kFontsStateView, kFontsStatePage, kFontsStateGlyph };
constexpr AppPref kFontsStateList[] = {{"family", nullptr, nullptr, 0, 0},
                                       {"style", nullptr, nullptr, 0, 0},
                                       {"view", nullptr, nullptr, 0, 0},
                                       {"page", nullptr, nullptr, 0, 0},
                                       {"glyph", nullptr, nullptr, 0, 0}};  // a code point; 0: none yet
constexpr int kFontsStateWords = sizeof(kFontsStateList) / sizeof(kFontsStateList[0]);

// The pickers' row under the title row: the family's chevron 16 px in, its
// value 29 px after it, as a form's picker draws them; the style's picker
// after the widest family's name, so it stays put whichever is chosen.
// A 2 px rule under the row parts the controls from the specimen.
constexpr int kPickerTop = 68;  // the values' text
constexpr int kRuleY = 110;
constexpr int kSpecimenTop = 120;
constexpr int kSpecimenGap = 10;  // above the buttons
constexpr int kLeft = 16;
constexpr int kScrollRoom = 36;  // the scroll bar's 28 px and a margin
// The views' push buttons, in the screen's lower left as Palm's Date Book
// had its views: each as wide as its name and 18 px either side.
constexpr const char* kViewNames[3] = {"Characters", "Samples", "Sizes"};
constexpr int kViewPad = 18;
// The glyph view's buttons: Done where Characters is, then Previous and
// Next, each a chevron.
constexpr int kDoneW = 130, kStepW = 72, kButtonGap = 16;
// The grid's cells: the font's widest glyph and line, and this much room.
constexpr int kCellPadW = 14, kCellPadH = 12;
// The Sizes view's sample for each style.
constexpr const char* kSizeSamples[kFontsStyleCount] = {"Handgloves", "Handgloves", "1,234.5", "9:41"};

// Samples (docs/fonts-app.md): what Memos and Tasks hold, in a few kinds.
struct SampleBlock {
  const char* caption;
  const char* text;
};
constexpr SampleBlock kTextSamples[] = {
    {"Pangram", "The quick brown fox jumps over the lazy dog."},
    {"Sentences",
     "Call Dana about the move on Thursday. Pick up bread, eggs and coffee on the way home. Renew the library "
     "books before the 14th."},
    {"Figures and punctuation", "0123456789 $12.50 3:45 pm 98.6% (a+b) #4 @home \"quoted\" 'single' a–b a—b… ¿¡ ?! "
                                "* & / \\ [ ] { } < > | ~ ^ _ ; ="},
};
// For a font with kerning pairs, a text full of them, set with its pairs
// and again with them off.
constexpr const char* kKerningSample = "To Yves: Wave at Tara, Pay Fay. AVATAR, TAKEOVER, LYNX, PLAY.";

constexpr SampleBlock kDigitsMediumSamples[] = {
    {"Calc", "1,234.56 12 × 3 = 36 100 ÷ 8 = 12.5 −7.25"},
    {"Set Date", "29 Nov 2026"},
    {"Figures", "0123456789"},
};
// The test card (docs/fonts-app.md): round 2's questions only the glass
// settles, each item's versions side by side at the panel's pixels, a
// label over each. The glyphs are fonts::drafts::kTestCard's
// (fonts/drafts/test-card.txt); the lines and gaps are drawn.
struct CardItem {
  int count;
  const char* labels[3];
  const char* texts[3];  // in kTestCard; nullptr: lines or gaps, drawn
};
constexpr CardItem kCardItems[] = {
    {3, {"notched", "solid", "cut"}, {"\uE000 \uE001 \uE002", "n b q", "\uE003 \uE004 \uE005"}},
    {2, {"1 px lines", "2 px lines", nullptr}, {nullptr, nullptr, nullptr}},
    {2, {"1 px gaps", "2 px gaps", nullptr}, {nullptr, nullptr, nullptr}},
    {3, {"square", "cut 4 x 4", "plus"}, {"\uE010", "\uE011", "\uE012"}},
    {3, {"0 px over", "1 px over", "2 px over"}, {"The hill", "The \uE020i\uE021\uE021", "The \uE022i\uE023\uE023"}},
    {2, {"o level", "o 1 px past", nullptr}, {"non", "n\uE030n", nullptr}},
};
constexpr int kCardItemCount = sizeof(kCardItems) / sizeof(kCardItems[0]);
constexpr int kCardGaps = 2;  // the gaps item: drawn, as the lines item is
constexpr int kCardGap = 14;                  // under each item

constexpr SampleBlock kDigitsLargeSamples[] = {
    {"Clock", "9:41"},
    {"Timer", "4:59"},
    {"Sleep screen's day", "29"},
};

std::string utf8(uint32_t c) {
  std::string out;
  if (c < 0x80) {
    out.push_back(static_cast<char>(c));
  } else if (c < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (c >> 6)));
    out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xE0 | (c >> 12)));
    out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
  }
  return out;
}

int maxAdvance(const Font& f) {
  int w = 1;
  for (int i = 0; i < f.count; ++i) w = std::max(w, static_cast<int>(f.glyphs[i].advance / 64));
  return w;
}

// The rows any glyph of the font inks, from the baseline (negative is up).
void inkRows(const Font& f, int& top, int& bottom) {
  top = 0;
  bottom = 0;
  for (int i = 0; i < f.count; ++i) {
    const Glyph& g = f.glyphs[i];
    if (!g.w || !g.h) continue;
    top = std::min(top, static_cast<int>(g.top));
    bottom = std::max(bottom, g.top + g.h);
  }
  if (bottom <= top) bottom = top + 1;
}

// `text` cut, a character at a time, to fit `width` in `f`. No ellipsis: a
// sample is only cut short.
std::string fitted(const Font& f, std::string text, int width) {
  while (!text.empty() && Surface::textWidth(f, text.c_str()) > width) {
    size_t n = text.size() - 1;
    while (n > 0 && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) --n;
    text.resize(n);
  }
  while (!text.empty() && text.back() == ' ') text.pop_back();
  return text;
}

// A dashed line across, `t` px thick: the cap height's and x-height's.
void dashedLine(Surface& s, int x0, int x1, int y, int t) {
  for (int x = x0; x < x1; x += 10) s.fill({x, y, std::min(6, x1 - x), t}, kBlack);
}

// The test card's lines (`gap` false) or gaps, `t` px, in a 40 x 26 box at
// (x, y): lines are a box's outline, gaps a cross of paper through a
// black box, so each shows across and down.
void cardLinesOrGaps(Surface& s, int x, int y, bool gap, int t) {
  constexpr int w = 40, h = 26;
  if (gap) {
    s.fill({x, y, w, h}, kBlack);
    s.fill({x + (w - t) / 2, y, t, h}, kWhite);
    s.fill({x, y + (h - t) / 2, w, t}, kWhite);
  } else {
    s.fill({x, y, w, t}, kBlack);
    s.fill({x, y + h - t, w, t}, kBlack);
    s.fill({x, y, t, h}, kBlack);
    s.fill({x + w - t, y, t, h}, kBlack);
    s.fill({x + (w - t) / 2, y, t, h}, kBlack);
  }
}

void pushButtons(Surface& s, const Rect* r, const char* const* names, int count, int selected) {
  for (int i = 0; i < count; ++i) {
    const Rect& b = r[i];
    const bool sel = i == selected;
    if (sel) {
      s.fill(b, kBlack);
    } else {
      // Neighbours share their 2 px edge, as Task Details' priorities do.
      s.strokeRoundRect(b.x, b.y, b.w + (i < count - 1 ? 2 : 0), b.h, Corners::all(0), 2, kBlack);
    }
    s.textCentered(fonts::kStandard, b.x, b.w, b.y + (b.h - fonts::kStandard.lineHeight) / 2, names[i],
                   sel ? kWhite : kBlack);
  }
}

}  // namespace

// Version 2 (2026-12-03): the styles are Standard, Bold and the two sizes of
// digits. Version 1 had Large and Large Bold between Bold and the digits: a
// record of it loads with Large as Standard, Large Bold as Bold, and the
// digits where they are now.
static bool upgradeFontsState(uint8_t fromVersion, uint32_t* values, int count) {
  if (fromVersion != 1 || count <= kFontsStateStyle) return false;
  const uint32_t was = values[kFontsStateStyle];
  values[kFontsStateStyle] = was == 2 ? 0 : was == 3 ? 1 : was >= 4 ? was - 2 : was;
  return true;
}
const AppPrefsSpec kFontsState = {"fonts",          nullptr, 2, kFontsStateList, kFontsStateWords, AppPrefsKind::Unsaved,
                                  upgradeFontsState};

// --- The font shown -----------------------------------------------------------------

const Font& App::fontsFont() const {
  const fonts::Family& f = fonts::shownFamily(fontsFamily_);
  if (fonts::isDraftFamily(fontsFamily_)) return *f.standard;
  switch (fontsStyle_) {
    case 1:
      return *f.bold;
    case 2:
      return fonts::kDigitsMedium;
    case 3:
      return fonts::kDigitsLarge;
    default:
      return *f.standard;
  }
}

std::string App::fontsFontName() const {
  // The digits are one set for every family: their name is their own.
  if (fontsStyle_ >= 2) return kFontsStyleNames[fontsStyle_];
  return std::string(fonts::shownFamilyName(fontsFamily_)) + " " + kFontsStyleNames[fontsStyle_];
}

int App::fontsStyleCount() const { return fonts::isDraftFamily(fontsFamily_) ? 1 : kFontsStyleCount; }

int App::fontsGlyphIndex() const {
  const Font& f = fontsFont();
  for (int i = 0; i < f.count; ++i)
    if (f.glyphs[i].codepoint == fontsGlyph_) return i;
  return 0;
}

namespace {
const char* fontsViewLogName(int v) {
  static const char* const kNames[] = {"characters", "glyph", "samples", "sizes", "card"};
  return kNames[v];
}
}  // namespace

Refresh App::openFonts() {
  screen_ = Screen::Fonts;
  if (fontsState_ >= 0) {
    const uint32_t fam = appPrefs_.get(fontsState_, kFontsStateFamily);
    const uint32_t style = appPrefs_.get(fontsState_, kFontsStateStyle);
    const uint32_t view = appPrefs_.get(fontsState_, kFontsStateView);
    const uint32_t glyph = appPrefs_.get(fontsState_, kFontsStateGlyph);
    fontsFamily_ = fam < static_cast<uint32_t>(fonts::kShownFamilyCount) ? static_cast<int>(fam) : 0;
    fontsStyle_ = style < static_cast<uint32_t>(fontsStyleCount()) ? static_cast<int>(style) : 0;
    fontsView_ = view <= static_cast<uint32_t>(FontsView::Card) ? static_cast<FontsView>(view) : FontsView::Characters;
    fontsPage_ = static_cast<int>(std::min<uint32_t>(appPrefs_.get(fontsState_, kFontsStatePage), 1000));
    fontsGlyph_ = glyph ? glyph : 'A';
  }
  // A glyph the font no longer has (a record from another build) is its
  // first; a page past the end is the last.
  const Font& f = fontsFont();
  fontsGlyph_ = f.glyphs[fontsGlyphIndex()].codepoint;
  fontsPage_ = std::min(fontsPage_, fontsPages() - 1);
  char cp[12];
  std::snprintf(cp, sizeof(cp), "U+%04X", static_cast<unsigned>(fontsGlyph_));
  log("ui: app state load app=fonts font=\"%s\" view=%s page=%d/%d glyph=%s", fontsFontName().c_str(),
      fontsViewLogName(static_cast<int>(fontsView_)), currentPage() + 1, pageCount(), cp);
  return Refresh::Fast;
}

void App::saveFontsState(const char* why) {
  const uint32_t v[kFontsStateWords] = {static_cast<uint32_t>(fontsFamily_), static_cast<uint32_t>(fontsStyle_),
                                        static_cast<uint32_t>(fontsView_), static_cast<uint32_t>(fontsPage_),
                                        fontsGlyph_};
  const bool changed = setAppState(fontsState_, v);
  log("ui: app state save app=fonts font=\"%s\" view=%s page=%d changed=%d why=%s", fontsFontName().c_str(),
      fontsViewLogName(static_cast<int>(fontsView_)), fontsPage_ + 1, changed ? 1 : 0, why);
}

Refresh App::fontsChoose(int family, int style, const char* why) {
  // A draft has Standard only.
  if (fonts::isDraftFamily(family)) style = 0;
  if (family == fontsFamily_ && style == fontsStyle_) return Refresh::None;
  // The grid keeps its first glyph on screen, by its character, where the
  // new font has it; the other views keep their page, as far as there is
  // one. The glyph view keeps its character, or the new font's first.
  uint32_t first = 0;
  if (fontsView_ == FontsView::Characters) {
    const Font& was = fontsFont();
    const int i = std::min(fontsPage_ * fontsGrid().perPage(), was.count - 1);
    first = was.glyphs[i].codepoint;
  }
  fontsFamily_ = family;
  fontsStyle_ = style;
  const Font& f = fontsFont();
  if (fontsView_ == FontsView::Characters) {
    int at = 0;
    for (int i = 0; i < f.count; ++i)
      if (f.glyphs[i].codepoint == first) at = i;
    fontsPage_ = at / fontsGrid().perPage();
  }
  fontsPage_ = std::min(fontsPage_, fontsPages() - 1);
  fontsGlyph_ = f.glyphs[fontsGlyphIndex()].codepoint;
  log("ui: fonts font=\"%s\" why=%s", fontsFontName().c_str(), why);
  return Refresh::Fast;
}

Refresh App::fontsShowView(FontsView v, const char* why) {
  if (v == fontsView_) return Refresh::None;
  const FontsView was = fontsView_;
  fontsView_ = v;
  // Back from a glyph, the grid's page that holds it; any other view from
  // its first page.
  fontsPage_ = was == FontsView::Glyph && v == FontsView::Characters ? fontsGlyphIndex() / fontsGrid().perPage() : 0;
  fontsPage_ = std::min(fontsPage_, fontsPages() - 1);
  char cp[12];
  std::snprintf(cp, sizeof(cp), "U+%04X", static_cast<unsigned>(fontsGlyph_));
  log("ui: fonts view=%s page=%d/%d%s%s why=%s", fontsViewLogName(static_cast<int>(v)), currentPage() + 1,
      pageCount(), v == FontsView::Glyph ? " glyph=" : "", v == FontsView::Glyph ? cp : "", why);
  return Refresh::Fast;
}

Refresh App::fontsStep(int delta, const char* from) {
  // Round from the last glyph to the first, and back.
  const Font& f = fontsFont();
  const int i = (fontsGlyphIndex() + delta + f.count) % f.count;
  fontsGlyph_ = f.glyphs[i].codepoint;
  log("ui: fonts glyph U+%04X index=%d/%d from=%s", static_cast<unsigned>(fontsGlyph_), i + 1, f.count, from);
  return Refresh::Fast;
}

Refresh App::fontsKey(const keyboard::Key& k) {
  if (modeKey(k) != Refresh::None) return Refresh::Fast;
  if (k.kind != keyboard::KeyKind::Char && k.kind != keyboard::KeyKind::Space) return Refresh::None;
  // The key's character, as it types, Shift and all (one capital).
  const uint32_t c =
      k.kind == keyboard::KeyKind::Space ? ' ' : static_cast<unsigned char>(keyboard::keyChar(k, kbShift_));
  kbShift_ = keyboard::Shift::Off;
  const Font& f = fontsFont();
  if (!findGlyph(f, c)) {
    log("ui: fonts key U+%04X missing", static_cast<unsigned>(c));
    return Refresh::None;
  }
  fontsGlyph_ = c;
  log("ui: fonts glyph U+%04X index=%d/%d from=keyboard", static_cast<unsigned>(c), fontsGlyphIndex() + 1, f.count);
  if (fontsView_ != FontsView::Glyph) fontsShowView(FontsView::Glyph, "keyboard");
  return Refresh::Fast;
}

// --- Layout ---------------------------------------------------------------------------

int App::fontsSpecimenBottom() const { return buttonsTop() - kSpecimenGap; }

Rect App::fontsFamilyPicker() const {
  return chrome::pickerRowRect(kLeft - 19, kPickerTop, fonts::shownFamilyName(fontsFamily_));
}

Rect App::fontsStylePicker() const {
  // After the widest family's name in the default font, so it keeps its
  // place whichever family is chosen.
  int widest = 0;
  for (int i = 0; i < fonts::kShownFamilyCount; ++i)
    widest = std::max(widest, Surface::textWidth(fonts::kStandard, fonts::shownFamilyName(i)));
  const int chevronX = kLeft + 29 + widest + 24;
  return chrome::pickerRowRect(chevronX - 19, kPickerTop, kFontsStyleNames[fontsStyle_]);
}

Rect App::fontsViewButton(int i) const {
  int x = kLeft;
  for (int k = 0; k < i; ++k) x += Surface::textWidth(fonts::kStandard, kViewNames[k]) + 2 * kViewPad;
  return lowerLeftButton(x, Surface::textWidth(fonts::kStandard, kViewNames[i]) + 2 * kViewPad);
}

Rect App::fontsGlyphButton(int i) const {
  if (i == 0) return lowerLeftButton(kLeft, kDoneW);
  return lowerLeftButton(kLeft + kDoneW + kButtonGap + (i - 1) * (kStepW + kButtonGap), kStepW);
}

App::FontsGrid App::fontsGrid() const {
  const Font& f = fontsFont();
  FontsGrid g;
  g.x = kLeft;
  g.y = kSpecimenTop;
  const int w = area().w - kLeft - kScrollRoom;
  const int h = fontsSpecimenBottom() - kSpecimenTop;
  g.cols = std::max(1, w / (maxAdvance(f) + kCellPadW));
  g.cellW = w / g.cols;
  g.cellH = f.lineHeight + kCellPadH;
  g.rows = std::max(1, h / g.cellH);
  return g;
}

void App::fontsRows(std::vector<FontsRow>& out) const {
  out.clear();
  const Font& sys = fonts::kStandard;
  const int width = area().w - kLeft - kScrollRoom;
  if (fontsView_ == FontsView::Card) {
    // Each item: its labels in the default font, its versions under them.
    for (int i = 0; i < kCardItemCount; ++i) {
      FontsRow r;
      r.card = i;
      r.h = sys.lineHeight + 4 + fonts::drafts::kTestCard.lineHeight + kCardGap;
      out.push_back(r);
    }
    return;
  }
  if (fontsView_ == FontsView::Sizes) {
    // The family's two styles, then the two sizes of digits: a label of
    // two lines (the name, the line's height), the sample beside it. A
    // draft's Standard alone.
    const fonts::Family& fam = fonts::shownFamily(fontsFamily_);
    const Font* const styles[kFontsStyleCount] = {fam.standard, fam.bold, &fonts::kDigitsMedium,
                                                  &fonts::kDigitsLarge};
    for (int i = 0; i < fontsStyleCount(); ++i) {
      FontsRow r;
      r.font = styles[i];
      r.style = i;
      r.text = kSizeSamples[i];
      r.h = std::max(2 * sys.lineHeight, static_cast<int>(styles[i]->lineHeight)) + 6;
      out.push_back(r);
    }
    return;
  }
  // Samples: each kind's caption in the default font's Bold, then its text
  // wrapped in the font shown.
  const Font& f = fontsFont();
  std::vector<SampleBlock> blocks;
  std::string accents;
  if (fontsStyle_ == 2) {
    blocks.assign(std::begin(kDigitsMediumSamples), std::end(kDigitsMediumSamples));
  } else if (fontsStyle_ == 3) {
    blocks.assign(std::begin(kDigitsLargeSamples), std::end(kDigitsLargeSamples));
  } else {
    blocks.assign(std::begin(kTextSamples), std::end(kTextSamples));
    // The accented letters the font has: Latin-1's, the capitals, then
    // the small letters after a space.
    for (int i = 0; i < f.count; ++i) {
      const uint32_t c = f.glyphs[i].codepoint;
      if (c == 0xE0 && !accents.empty()) accents += ' ';
      if (c >= 0xC0 && c <= 0xFF && c != 0xD7 && c != 0xF7 && c != 0xDF) accents += utf8(c);
    }
  }
  std::vector<std::string> texts;
  for (const SampleBlock& b : blocks) texts.push_back(b.text);
  if (!accents.empty()) {
    blocks.push_back({"Accented letters", nullptr});
    texts.push_back(accents);
  }
  // The font without its pairs, for the comparison: the one font shown at
  // a time, so one copy serves.
  static Font unkerned;
  std::vector<const Font*> setIn(blocks.size(), &f);
  if (f.kernCount) {
    unkerned = f;
    unkerned.kerns = nullptr;
    unkerned.kernCount = 0;
    blocks.push_back({"Kerning on", nullptr});
    texts.push_back(kKerningSample);
    setIn.push_back(&f);
    blocks.push_back({"Kerning off", nullptr});
    texts.push_back(kKerningSample);
    setIn.push_back(&unkerned);
  }
  for (size_t b = 0; b < blocks.size(); ++b) {
    FontsRow cap;
    cap.text = blocks[b].caption;
    cap.h = fonts::kBold.lineHeight;
    cap.keep = true;
    out.push_back(cap);
    std::vector<TextLine> lines;
    wrapText(*setIn[b], texts[b], width, lines);
    for (size_t i = 0; i < lines.size(); ++i) {
      FontsRow r;
      r.font = setIn[b];
      r.text = texts[b].substr(static_cast<size_t>(lines[i].start), static_cast<size_t>(lines[i].end - lines[i].start));
      while (!r.text.empty() && r.text.back() == ' ') r.text.pop_back();
      r.h = f.lineHeight + (i + 1 == lines.size() ? 10 : 0);
      out.push_back(r);
    }
  }
}

void App::fontsRowPages(const std::vector<FontsRow>& rows, std::vector<int>& starts) const {
  starts.assign(1, 0);
  const int room = fontsSpecimenBottom() - kSpecimenTop;
  int used = 0;
  for (size_t i = 0; i < rows.size(); ++i) {
    // A caption goes to the next page with its first line.
    const int need = rows[i].h + (rows[i].keep && i + 1 < rows.size() ? rows[i + 1].h : 0);
    if (used > 0 && used + need > room) {
      starts.push_back(static_cast<int>(i));
      used = 0;
    }
    used += rows[i].h;
  }
}

int App::fontsPages() const {
  switch (fontsView_) {
    case FontsView::Glyph:
      return 1;
    case FontsView::Characters: {
      const FontsGrid g = fontsGrid();
      return std::max(1, (fontsFont().count + g.perPage() - 1) / g.perPage());
    }
    default: {
      std::vector<FontsRow> rows;
      fontsRows(rows);
      std::vector<int> starts;
      fontsRowPages(rows, starts);
      return static_cast<int>(starts.size());
    }
  }
}

App::FontsGlyphLayout App::fontsGlyphLayout() const {
  const Font& f = fontsFont();
  FontsGlyphLayout l;
  int bottom;
  inkRows(f, l.inkTop, bottom);
  l.inkRows = bottom - l.inkTop;
  const int adv = maxAdvance(f);
  const Rect c = {kLeft, kSpecimenTop, area().w - 2 * kLeft, fontsSpecimenBottom() - kSpecimenTop};
  const int line = fonts::kStandard.lineHeight;
  // The facts: under the glyph in two columns of three, or beside it in
  // one of six, whichever lets the glyph be drawn larger.
  const int realW = adv + 2 * 20;
  const int belowH = 3 * line + 16;
  const int besideW = Surface::textWidth(fonts::kBold, "x-height:") + Surface::textWidth(fonts::kStandard, " 145") + 24;
  const int below = std::min((c.h - belowH) / l.inkRows, (c.w - realW) / adv);
  const int beside = std::min(c.h / l.inkRows, (c.w - realW - besideW) / adv);
  l.infoBeside = beside > below;
  l.scale = std::clamp(l.infoBeside ? beside : below, 2, 16);
  l.x = c.x;
  l.y = c.y;
  l.realX = c.x + adv * l.scale + 20;
  if (l.infoBeside) {
    l.infoX = l.realX + adv + 20;
    l.infoY = c.y;
  } else {
    l.infoX = c.x;
    l.infoY = c.y + l.inkRows * l.scale + 16;
  }
  return l;
}

// --- Taps -------------------------------------------------------------------------------

Refresh App::tapFonts(int x, int y) {
  if (fontsFamilyPicker().contains(x, y)) {
    const Rect r = fontsFamilyPicker();
    return openPopup(PopupKind::FontFamily, 0, {r.x + 41, kPickerTop, 0, 0});
  }
  if (fontsStylePicker().contains(x, y)) {
    const Rect r = fontsStylePicker();
    return openPopup(PopupKind::FontStyle, 0, {r.x + 41, kPickerTop, 0, 0});
  }
  if (fontsView_ == FontsView::Glyph) {
    if (fontsGlyphButton(0).contains(x, y)) return fontsShowView(FontsView::Characters, "done");
    if (fontsGlyphButton(1).contains(x, y)) return fontsStep(-1, "tap");
    if (fontsGlyphButton(2).contains(x, y)) return fontsStep(+1, "tap");
    return Refresh::None;
  }
  for (int i = 0; i < 3; ++i) {
    if (!fontsViewButton(i).contains(x, y)) continue;
    static constexpr FontsView kViews[3] = {FontsView::Characters, FontsView::Samples, FontsView::Sizes};
    return fontsShowView(kViews[i], "tap");
  }
  if (y < kSpecimenTop || y >= fontsSpecimenBottom()) return Refresh::None;
  if (fontsView_ == FontsView::Characters) {
    const FontsGrid g = fontsGrid();
    if (x < g.x || x >= g.x + g.cols * g.cellW) return Refresh::None;
    const int row = (y - g.y) / g.cellH, col = (x - g.x) / g.cellW;
    if (row >= g.rows) return Refresh::None;
    const int i = std::min(fontsPage_, fontsPages() - 1) * g.perPage() + row * g.cols + col;
    const Font& f = fontsFont();
    if (i >= f.count) return Refresh::None;
    fontsGlyph_ = f.glyphs[i].codepoint;
    return fontsShowView(FontsView::Glyph, "tap");
  }
  if (fontsView_ == FontsView::Sizes) {
    // A row chooses its style, as the style picker does.
    std::vector<FontsRow> rows;
    fontsRows(rows);
    std::vector<int> starts;
    fontsRowPages(rows, starts);
    const int page = std::min(fontsPage_, static_cast<int>(starts.size()) - 1);
    const int end = page + 1 < static_cast<int>(starts.size()) ? starts[static_cast<size_t>(page) + 1]
                                                                : static_cast<int>(rows.size());
    int top = kSpecimenTop;
    for (int i = starts[static_cast<size_t>(page)]; i < end; ++i) {
      const FontsRow& r = rows[static_cast<size_t>(i)];
      if (y >= top && y < top + r.h && r.font) return fontsChoose(fontsFamily_, r.style, "sizes");
      top += r.h;
    }
  }
  return Refresh::None;
}

// --- Drawing ----------------------------------------------------------------------------

void App::drawFonts(Surface& s) const {
  const Size a = area();
  // The pickers, in the default font, and the rule under them.
  {
    const Rect fr = fontsFamilyPicker(), sr = fontsStylePicker();
    chrome::chevronDown(s, fr.x + 12, kPickerTop + 13);
    s.text(fonts::kStandard, fr.x + 41, kPickerTop, fonts::shownFamilyName(fontsFamily_), kBlack);
    chrome::chevronDown(s, sr.x + 12, kPickerTop + 13);
    s.text(fonts::kStandard, sr.x + 41, kPickerTop, kFontsStyleNames[fontsStyle_], kBlack);
    s.fill({0, kRuleY, a.w, 2}, kBlack);
  }
  const Font& f = fontsFont();
  const int bottom = fontsSpecimenBottom();
  switch (fontsView_) {
    case FontsView::Characters: {
      const FontsGrid g = fontsGrid();
      const int page = std::min(fontsPage_, fontsPages() - 1);
      for (int k = 0; k < g.perPage(); ++k) {
        const int i = page * g.perPage() + k;
        if (i >= f.count) break;
        const Glyph& gl = f.glyphs[i];
        const int cx = g.x + (k % g.cols) * g.cellW, cy = g.y + (k / g.cols) * g.cellH;
        const int adv = gl.advance / 64;
        s.text(f, cx + (g.cellW - adv) / 2, cy + kCellPadH / 2, utf8(gl.codepoint).c_str(), kBlack);
      }
      // A dotted rule under each row of cells, as a memo's lines have.
      const int rows = std::min(g.rows, (f.count - page * g.perPage() + g.cols - 1) / g.cols);
      for (int r = 0; r < rows; ++r) chrome::dottedRule(s, g.x, g.y + (r + 1) * g.cellH - 3, g.cols * g.cellW);
      break;
    }
    case FontsView::Glyph: {
      const FontsGlyphLayout l = fontsGlyphLayout();
      const Glyph& gl = f.glyphs[fontsGlyphIndex()];
      const int sc = l.scale, adv = gl.advance / 64, wide = maxAdvance(f);
      const int baseY = l.y + (0 - l.inkTop) * sc;
      // The glyph's box, a dot at every pixel's corner where the blocks
      // are big enough for the dots not to read as gray, and its ink as
      // blocks a pixel apart.
      if (sc >= 6)
        for (int r = 0; r <= l.inkRows; ++r)
          for (int c = 0; c <= adv; ++c) s.fill({l.x + c * sc, l.y + r * sc, 1, 1}, kDark);
      s.fill({l.x, l.y, 1, l.inkRows * sc + 1}, kBlack);
      s.fill({l.x + adv * sc, l.y, 1, l.inkRows * sc + 1}, kBlack);
      for (int by = 0; by < gl.h; ++by)
        for (int bx = 0; bx < gl.w; ++bx) {
          const int bit = by * gl.w + bx;
          if (!(f.bits[gl.offset + bit / 8] & (0x80 >> (bit % 8)))) continue;
          const int px = gl.left + bx, py = gl.top + by - l.inkTop;
          s.fill({l.x + px * sc + 1, l.y + py * sc + 1, sc - 1, sc - 1}, kBlack);
        }
      // The baseline, solid; the cap height and the x-height, dashed;
      // across the widest glyph's room, so they stay put from glyph to
      // glyph.
      const int x0 = l.x - 8, x1 = l.x + wide * sc + 8;
      s.fill({x0, baseY - 1, x1 - x0, 3}, kBlack);
      const Glyph* capRef = findGlyph(f, 'H') ? findGlyph(f, 'H') : findGlyph(f, '0');
      const Glyph* xRef = findGlyph(f, 'x');
      if (capRef) dashedLine(s, x0, x1, baseY + capRef->top * sc - 1, 2);
      if (xRef) dashedLine(s, x0, x1, baseY + xRef->top * sc - 1, 2);
      // The glyph at the panel's own pixels, on the same baseline.
      s.text(f, l.realX, baseY - f.ascent, utf8(gl.codepoint).c_str(), kBlack);
      // The facts, in the default font.
      char cp[12], advText[8], lineText[8], baseText[8], capText[8], xText[8];
      std::snprintf(cp, sizeof(cp), "U+%04X", static_cast<unsigned>(gl.codepoint));
      std::snprintf(advText, sizeof(advText), "%d", adv);
      std::snprintf(lineText, sizeof(lineText), "%d", f.lineHeight);
      std::snprintf(baseText, sizeof(baseText), "%d", f.ascent);
      std::snprintf(capText, sizeof(capText), "%d", capRef ? -capRef->top : 0);
      std::snprintf(xText, sizeof(xText), "%d", xRef ? -xRef->top : 0);
      const std::string ch = gl.codepoint == ' ' ? "space" : gl.codepoint == 0xA0 ? "no-break space"
                             : gl.codepoint == 0xFFFD                            ? "missing"
                                                                                 : utf8(gl.codepoint);
      struct Fact {
        const char* label;
        std::string value;
      };
      const Fact facts[6] = {{cp, ch},
                             {"Advance:", advText},
                             {"Line:", lineText},
                             {"Baseline:", baseText},
                             {"Caps:", capText},
                             {"x-height:", xRef ? xText : "none"}};
      const int lh = fonts::kStandard.lineHeight;
      int colW = 0;
      for (int i = 0; i < 3; ++i)
        colW = std::max(colW, Surface::textWidth(fonts::kBold, facts[i].label) + 10 +
                                  Surface::textWidth(fonts::kStandard, facts[i].value.c_str()));
      for (int i = 0; i < 6; ++i) {
        const int x = l.infoBeside ? l.infoX : l.infoX + (i / 3) * (colW + 32);
        const int y = l.infoBeside ? l.infoY + i * lh : l.infoY + (i % 3) * lh;
        const int after = s.text(fonts::kBold, x, y, facts[i].label, kBlack);
        s.text(fonts::kStandard, after + 10, y, facts[i].value.c_str(), kBlack);
      }
      break;
    }
    case FontsView::Samples:
    case FontsView::Sizes:
    case FontsView::Card: {
      std::vector<FontsRow> rows;
      fontsRows(rows);
      std::vector<int> starts;
      fontsRowPages(rows, starts);
      const int page = std::min(fontsPage_, static_cast<int>(starts.size()) - 1);
      const int end = page + 1 < static_cast<int>(starts.size()) ? starts[static_cast<size_t>(page) + 1]
                                                                  : static_cast<int>(rows.size());
      const int labelW = Surface::textWidth(fonts::kStandard, "Digits Medium") + 20;
      int top = kSpecimenTop;
      for (int i = starts[static_cast<size_t>(page)]; i < end && top < bottom; ++i) {
        const FontsRow& r = rows[static_cast<size_t>(i)];
        if (r.card >= 0) {
          // The versions in columns, each under its label.
          const CardItem& it = kCardItems[r.card];
          const int colW = (a.w - kLeft - kScrollRoom) / 3;
          const int specimenTop = top + fonts::kStandard.lineHeight + 4;
          for (int k = 0; k < it.count; ++k) {
            const int x = kLeft + k * colW;
            s.text(fonts::kStandard, x, top, it.labels[k], kBlack);
            if (it.texts[k]) {
              s.text(fonts::drafts::kTestCard, x, specimenTop, it.texts[k], kBlack);
            } else {
              cardLinesOrGaps(s, x, specimenTop + 4, r.card == kCardGaps, k + 1);
            }
          }
        } else if (!r.font) {
          s.text(fonts::kBold, kLeft, top, r.text.c_str(), kBlack);
        } else if (fontsView_ == FontsView::Samples) {
          s.text(*r.font, kLeft, top, r.text.c_str(), kBlack);
        } else {
          // The chosen style marked by a bar at the row's left.
          if (r.style == fontsStyle_) s.fill({4, top, 5, r.h - 6}, kBlack);
          char px[16];
          std::snprintf(px, sizeof(px), "Line: %d", r.font->lineHeight);
          s.text(fonts::kStandard, kLeft, top, kFontsStyleNames[r.style], kBlack);
          s.text(fonts::kStandard, kLeft, top + fonts::kStandard.lineHeight, px, kBlack);
          const int x = kLeft + labelW;
          s.text(*r.font, x, top, fitted(*r.font, r.text, a.w - kScrollRoom - x).c_str(), kBlack);
        }
        top += r.h;
      }
      break;
    }
  }
  // The buttons in the lower left.
  if (fontsView_ == FontsView::Glyph) {
    chrome::commandButton(s, fontsGlyphButton(0), "Done", true);
    for (int i = 1; i <= 2; ++i) {
      const Rect b = fontsGlyphButton(i);
      chrome::commandButton(s, b, "", false);
      drawChevron(s, b.x + b.w / 2.0f, b.y + b.h / 2.0f, i == 1 ? Arrow::Left : Arrow::Right, kBlack);
    }
  } else {
    Rect r[3];
    for (int i = 0; i < 3; ++i) r[i] = fontsViewButton(i);
    // The test card is none of the three.
    pushButtons(s, r, kViewNames, 3,
                fontsView_ == FontsView::Characters ? 0
                : fontsView_ == FontsView::Samples  ? 1
                : fontsView_ == FontsView::Sizes    ? 2
                                                    : -1);
  }
}

}  // namespace ui
