#include "html_page.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../book/xml.h"
#include "../net/web_fetch.h"

namespace web {

namespace {

using book::sameName;

// --- Names ------------------------------------------------------------------------

bool oneOf(std::string_view name, const char* const* list) {
  for (const char* const* p = list; *p; ++p)
    if (sameName(name, *p)) return true;
  return false;
}

// Elements with no end tag.
constexpr const char* kVoidTags[] = {"area", "base", "br",   "col",   "embed",  "hr",    "img",
                                     "input", "link", "meta", "param", "source", "track", "wbr",
                                     "basefont", "frame", "keygen", nullptr};
// Elements whose content is raw text, to their end tag: no tags in it.
constexpr const char* kRawTags[] = {"script", "style", "textarea", "title", "xmp", "noembed", "noframes", nullptr};
// Elements never read, in any mode: not text, or controls.
constexpr const char* kAlwaysDrop[] = {"head",   "script",   "style",  "noscript", "template", "svg",
                                       "math",   "iframe",   "object", "embed",    "canvas",   "audio",
                                       "video",  "select",   "textarea", "button", "datalist", "dialog",
                                       "title",  "noembed",  "noframes", "xmp",    "map",      "picture",
                                       "rp",     nullptr};
// Elements around what is not the article: dropped but for "all".
constexpr const char* kChromeDrop[] = {"nav", "aside", "footer", "form", nullptr};
// Elements whose start and end each end a block (as book::parseChapter's).
constexpr const char* kBlockTags[] = {
    "p",       "div",     "h1",     "h2",      "h3",         "h4",    "h5",     "h6",     "li",      "ul",
    "ol",      "dl",      "dt",     "dd",      "blockquote", "pre",   "hr",     "table",  "tr",      "thead",
    "tbody",   "tfoot",   "caption", "section", "article",   "header", "footer", "aside", "nav",     "figure",
    "figcaption", "address", "main", "body",   "html",       "center", "details", "summary", "hgroup", "form",
    "fieldset", "legend", "menu",   "dir",     "listing",    "plaintext", "search", nullptr};
// Blocks that end a link left open: the page's structure, not a block a
// link may wrap (a <p> or <div> inside a link reads as part of it; a
// heading ends its block, the link going on).
constexpr const char* kLinkEnders[] = {"li",    "ul",      "ol",     "dl",     "table", "tr",   "thead",
                                       "tbody", "tfoot",   "section", "article", "header", "footer", "aside",
                                       "nav",   "main",    "body",   "html",   "blockquote", "pre", "form",
                                       "hr",    nullptr};
// Blocks that end a heading left open.
constexpr const char* kHeadingEnders[] = {"p", "li", "tr", "table", "ul", "ol", "dl", "blockquote", "pre", nullptr};
// What a link may wrap without its block ending.
constexpr const char* kLinkInline[] = {"p", "div", "center", "address", "figure", "figcaption", nullptr};

int headingLevel(std::string_view name) {
  if (name.size() == 2 && (name[0] == 'h' || name[0] == 'H') && name[1] >= '1' && name[1] <= '6') return name[1] - '0';
  return 0;
}

bool isAlpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool isAlnum(char c) { return isAlpha(c) || (c >= '0' && c <= '9'); }
bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

std::string lowerText(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = lower(c);
  return out;
}

std::string_view trimView(std::string_view s) {
  while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
  while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
  return s;
}

// --- Charsets ---------------------------------------------------------------------

enum class Charset : uint8_t { Utf8, Windows1252, Latin9 };

// ISO-8859-15's eight differences from Latin-1.
uint32_t latin9(uint8_t b) {
  switch (b) {
    case 0xA4: return 0x20AC;
    case 0xA6: return 0x160;
    case 0xA8: return 0x161;
    case 0xB4: return 0x17D;
    case 0xB8: return 0x17E;
    case 0xBC: return 0x152;
    case 0xBD: return 0x153;
    case 0xBE: return 0x178;
    default: return b;
  }
}

uint32_t cp1252(uint8_t b) { return b >= 0x80 && b < 0xA0 ? book::kCp1252High[b - 0x80] : b; }

// The charset for a declared name; `known` false for one not decoded here.
Charset charsetFor(const std::string& name, bool& known) {
  known = true;
  if (name.empty() || name == "utf-8" || name == "utf8" || name == "unicode-1-1-utf-8") return Charset::Utf8;
  static const char* const k1252[] = {"windows-1252", "cp1252",   "x-cp1252", "iso-8859-1", "iso8859-1",
                                      "iso_8859-1",   "latin1",   "l1",       "us-ascii",   "ascii",
                                      "iso-ir-100",   "ansi_x3.4-1968", "cp819", "ibm819",   nullptr};
  static const char* const kLatin9[] = {"iso-8859-15", "iso8859-15", "iso_8859-15", "latin9", "latin-9", "l9", nullptr};
  if (oneOf(name, k1252)) return Charset::Windows1252;
  if (oneOf(name, kLatin9)) return Charset::Latin9;
  known = false;
  return Charset::Utf8;
}

const char* charsetName(Charset c) {
  switch (c) {
    case Charset::Windows1252: return "windows-1252";
    case Charset::Latin9: return "iso-8859-15";
    default: return "utf-8";
  }
}

// --- Characters -------------------------------------------------------------------

constexpr uint32_t kDrop = 0xFFFFFFFF;

// What a character draws as, where the fonts lack it and something close
// reads better than the empty box; kDrop for one that shows as nothing.
uint32_t forTheFonts(uint32_t c) {
  if (c < 0x2000) {
    if (c == 0x34F || c == 0x61C || c == 0x180E) return kDrop;
    return c;
  }
  if (c <= 0x200A) return c == 0x2007 ? 0xA0 : ' ';  // the spaces; the figure space does not break
  if (c == 0x200E || c == 0x200F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x2064) ||
      (c >= 0x2066 && c <= 0x2069) || c == 0xFE0E || c == 0xFE0F)
    return kDrop;
  switch (c) {
    case 0x2010: case 0x2011: case 0x2043: return '-';
    case 0x2012: return 0x2013;
    case 0x2015: return 0x2014;
    case 0x201B: return 0x2019;
    case 0x201F: return 0x201D;
    case 0x2027: case 0x2219: return 0xB7;
    case 0x2028: case 0x2029: case 0x205F: case 0x3000: return ' ';
    case 0x202F: return 0xA0;
    case 0x2032: return '\'';
    case 0x2033: return '"';
    case 0x2039: return '<';
    case 0x203A: return '>';
    case 0x2044: case 0x2215: return '/';
    default: return c;
  }
}

template <class String>
void put(String& out, uint32_t c, bool collapse) {
  c = forTheFonts(c);
  if (c == kDrop) return;
  book::detail::appendChar(out, c, collapse);
}

// --- Entities ---------------------------------------------------------------------

struct Entity {
  const char* name;
  uint16_t code;
};

// Past book::entityCode()'s: HTML 4's Greek, mathematics and arrows, and
// the HTML 5 names pages use.
constexpr Entity kMoreEntities[] = {
    {"Alpha", 913},    {"Beta", 914},     {"Gamma", 915},    {"Delta", 916},    {"Epsilon", 917},  {"Zeta", 918},
    {"Eta", 919},      {"Theta", 920},    {"Iota", 921},     {"Kappa", 922},    {"Lambda", 923},   {"Mu", 924},
    {"Nu", 925},       {"Xi", 926},       {"Omicron", 927},  {"Pi", 928},       {"Rho", 929},      {"Sigma", 931},
    {"Tau", 932},      {"Upsilon", 933},  {"Phi", 934},      {"Chi", 935},      {"Psi", 936},      {"Omega", 937},
    {"alpha", 945},    {"beta", 946},     {"gamma", 947},    {"delta", 948},    {"epsilon", 949},  {"zeta", 950},
    {"eta", 951},      {"theta", 952},    {"iota", 953},     {"kappa", 954},    {"lambda", 955},   {"mu", 956},
    {"nu", 957},       {"xi", 958},       {"omicron", 959},  {"pi", 960},       {"rho", 961},      {"sigmaf", 962},
    {"sigma", 963},    {"tau", 964},      {"upsilon", 965},  {"phi", 966},      {"chi", 967},      {"psi", 968},
    {"omega", 969},    {"thetasym", 977}, {"upsih", 978},    {"piv", 982},      {"forall", 8704},  {"part", 8706},
    {"exist", 8707},   {"empty", 8709},   {"nabla", 8711},   {"isin", 8712},    {"notin", 8713},   {"ni", 8715},
    {"prod", 8719},    {"sum", 8721},     {"lowast", 8727},  {"radic", 8730},   {"prop", 8733},    {"infin", 8734},
    {"ang", 8736},     {"and", 8743},     {"or", 8744},      {"cap", 8745},     {"cup", 8746},     {"int", 8747},
    {"there4", 8756},  {"sim", 8764},     {"cong", 8773},    {"asymp", 8776},   {"ne", 8800},      {"equiv", 8801},
    {"le", 8804},      {"ge", 8805},      {"sub", 8834},     {"sup", 8835},     {"nsub", 8836},    {"sube", 8838},
    {"supe", 8839},    {"oplus", 8853},   {"otimes", 8855},  {"perp", 8869},    {"sdot", 8901},    {"lceil", 8968},
    {"rceil", 8969},   {"lfloor", 8970},  {"rfloor", 8971},  {"lang", 10216},   {"rang", 10217},   {"loz", 9674},
    {"spades", 9824},  {"clubs", 9827},   {"hearts", 9829},  {"diams", 9830},   {"uarr", 8593},    {"darr", 8595},
    {"harr", 8596},    {"crarr", 8629},   {"lArr", 8656},    {"uArr", 8657},    {"rArr", 8658},    {"dArr", 8659},
    {"hArr", 8660},    {"oline", 8254},   {"frasl", 8260},   {"weierp", 8472},  {"image", 8465},   {"real", 8476},
    {"alefsym", 8501}, {"lrm", 8206},     {"rlm", 8207},     {"hyphen", 8208},  {"dash", 8208},    {"hairsp", 8202},
    {"numsp", 8199},   {"puncsp", 8200},  {"emsp13", 8196},  {"emsp14", 8197},  {"MediumSpace", 8287},
    {"NoBreak", 8288}, {"ZeroWidthSpace", 8203}, {"NewLine", 10}, {"Tab", 9},   {"excl", 33},      {"num", 35},
    {"dollar", 36},    {"percnt", 37},    {"lpar", 40},      {"rpar", 41},      {"ast", 42},       {"plus", 43},
    {"comma", 44},     {"period", 46},    {"sol", 47},       {"colon", 58},     {"semi", 59},      {"equals", 61},
    {"quest", 63},     {"commat", 64},    {"lsqb", 91},      {"lbrack", 91},    {"bsol", 92},      {"rsqb", 93},
    {"rbrack", 93},    {"Hat", 94},       {"lowbar", 95},    {"grave", 96},     {"lcub", 123},     {"lbrace", 123},
    {"verbar", 124},   {"vert", 124},     {"rcub", 125},     {"rbrace", 125},   {"check", 10003},  {"cross", 10007},
    {"star", 9734},    {"starf", 9733},   {"bigstar", 9733}, {"rsquor", 8217},  {"lsquor", 8218},  {"rdquor", 8221},
    {"ldquor", 8222},  {"mldr", 8230},    {"nldr", 8229},    {"horbar", 8213},  {"bullet", 8226},  {"half", 189},
    {"centerdot", 183}, {"copysr", 8471}, {"TRADE", 8482},   {"COPY", 169},     {"REG", 174},      {"AMP", 38},
    {"LT", 60},        {"GT", 62},        {"QUOT", 34},      {"pm", 177},       {"div", 247},      {"mid", 8739},
    {"approx", 8776},  {"caret", 8257},   {"frac13", 8531},  {"frac23", 8532},  {"frac18", 8539},  {"ohm", 937},
    {"angst", 197},    {"female", 9792},  {"male", 9794},    {"phone", 9742},   {"sung", 9834},    {"flat", 9837},
    {"sharp", 9839},   {"nbsp", 160},     {"apos", 39},
};

bool moreEntity(std::string_view name, uint32_t& code) {
  for (const Entity& e : kMoreEntities)
    if (name == e.name) {
      code = e.code;
      return true;
    }
  return false;
}

// HTML 5 reads these without their ';', in text: XML's four (not &apos)
// and Latin-1's names.
bool legacyEntity(std::string_view name, uint32_t& code) {
  if (name == "apos") return false;
  return book::entityCode(name, code) && code <= 0xFF;
}

// Appends `raw` decoded: entities, and its bytes in charset `cs`. With
// `collapse`, runs of spaces are one, as in book::appendText.
// `inAttr`: an attribute's value, where an old name with no ';' before
// '=' or a letter or digit is left as written, as browsers do.
template <class String>
void decode(String& out, std::string_view raw, bool collapse, Charset cs, bool inAttr = false) {
  size_t i = 0;
  while (i < raw.size()) {
    const char ch = raw[i];
    if (ch == '&') {
      size_t j = i + 1;
      if (j < raw.size() && raw[j] == '#') {
        size_t k = j + 1;
        const bool hex = k < raw.size() && (raw[k] == 'x' || raw[k] == 'X');
        if (hex) ++k;
        const size_t digits = k;
        while (k < raw.size() && k - digits < 8 &&
               ((raw[k] >= '0' && raw[k] <= '9') ||
                (hex && ((raw[k] >= 'a' && raw[k] <= 'f') || (raw[k] >= 'A' && raw[k] <= 'F')))))
          ++k;
        if (k > digits) {
          uint32_t c = 0;
          for (size_t d = digits; d < k; ++d) {
            const char x = raw[d];
            const uint32_t v = x <= '9' ? static_cast<uint32_t>(x - '0')
                                        : static_cast<uint32_t>((x | 0x20) - 'a' + 10);
            c = c * (hex ? 16 : 10) + v;
          }
          // A reference to a C1 byte means Windows-1252's character, as
          // browsers read it; one past Unicode, a surrogate or 0 is U+FFFD.
          if (c >= 0x80 && c < 0xA0 && book::kCp1252High[c - 0x80]) c = book::kCp1252High[c - 0x80];
          if (c == 0 || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) c = 0xFFFD;
          put(out, c, collapse);
          i = k < raw.size() && raw[k] == ';' ? k + 1 : k;
          continue;
        }
      } else {
        while (j < raw.size() && j - i <= 32 && isAlnum(raw[j])) ++j;
        const std::string_view name = raw.substr(i + 1, j - i - 1);
        uint32_t code = 0;
        if (!name.empty() && j < raw.size() && raw[j] == ';' &&
            (book::entityCode(name, code) || moreEntity(name, code))) {
          put(out, code, collapse);
          i = j + 1;
          continue;
        }
        // Without its ';': the longest legacy name it starts with.
        bool found = false;
        for (size_t n = std::min<size_t>(name.size(), 6); n >= 2 && !found; --n) {
          const size_t after = i + 1 + n;
          if (inAttr && after < raw.size() && (raw[after] == '=' || isAlnum(raw[after]))) continue;
          if (legacyEntity(name.substr(0, n), code)) {
            put(out, code, collapse);
            i += 1 + n;
            found = true;
          }
        }
        if (found) continue;
      }
      out.push_back('&');
      ++i;
      continue;
    }
    if (collapse && isSpace(ch)) {
      book::detail::appendChar(out, ' ', true);
      ++i;
      continue;
    }
    const uint8_t b = static_cast<uint8_t>(ch);
    if (b < 0x80) {
      book::detail::appendChar(out, b, collapse);
      ++i;
      continue;
    }
    if (cs == Charset::Utf8) {
      uint32_t c;
      size_t n;
      if (book::detail::utf8At(raw, i, c, n)) {
        put(out, c, collapse);
        i += n;
        continue;
      }
    }
    const uint32_t c = cs == Charset::Latin9 ? latin9(b) : cp1252(b);
    if (c) put(out, c, collapse);
    ++i;
  }
}

// An attribute, decoded in charset `cs`, its spaces trimmed. False when it
// is not there.
bool attrText(std::string_view attrs, std::string_view name, Charset cs, std::string& out) {
  // book::attr() finds it; its value is decoded here again, from the raw.
  std::string raw;
  size_t i = 0;
  while (i < attrs.size()) {
    while (i < attrs.size() && (isSpace(attrs[i]) || attrs[i] == '/')) ++i;
    const size_t ks = i;
    while (i < attrs.size() && !isSpace(attrs[i]) && attrs[i] != '=' && attrs[i] != '/') ++i;
    const std::string_view key = attrs.substr(ks, i - ks);
    while (i < attrs.size() && isSpace(attrs[i])) ++i;
    std::string_view value;
    bool has = false;
    if (i < attrs.size() && attrs[i] == '=') {
      ++i;
      while (i < attrs.size() && isSpace(attrs[i])) ++i;
      has = true;
      if (i < attrs.size() && (attrs[i] == '"' || attrs[i] == '\'')) {
        const char q = attrs[i++];
        const size_t vs = i;
        while (i < attrs.size() && attrs[i] != q) ++i;
        value = attrs.substr(vs, i - vs);
        if (i < attrs.size()) ++i;
      } else {
        const size_t vs = i;
        while (i < attrs.size() && !isSpace(attrs[i]) && attrs[i] != '>') ++i;
        value = attrs.substr(vs, i - vs);
      }
    }
    if (key.empty()) {
      if (i < attrs.size()) ++i;
      continue;
    }
    if (sameName(key, name)) {
      out.clear();
      if (has) decode(out, value, false, cs, true);
      const std::string_view t = trimView(out);
      out = std::string(t);
      return true;
    }
  }
  return false;
}

// --- Tokens -----------------------------------------------------------------------

struct Tok {
  enum class Kind : uint8_t { Start, End, Text, Done };
  Kind kind = Kind::Done;
  std::string_view name, attrs, text;
  bool selfClosing = false;
  bool raw = false;      // a raw text element's content
  size_t at = 0, after = 0;  // its bytes in the page
};

// HTML read as browsers forgive it: a '<' that does not start a tag is
// text; comments, doctypes and processing instructions are skipped; a raw
// text element's content is one Text, to its end tag.
class HtmlReader {
 public:
  HtmlReader(std::string_view s, size_t from = 0, size_t to = std::string_view::npos)
      : s_(s.substr(0, std::min(to, s.size()))), p_(from) {}

  Tok next() {
    Tok t;
    if (!rawEnd_.empty()) {
      const size_t q = findEnd(p_);
      t.kind = Tok::Kind::Text;
      t.raw = true;
      t.at = p_;
      t.text = s_.substr(p_, q - p_);
      t.after = q;
      p_ = q;
      rawEnd_.clear();
      if (!t.text.empty()) return t;
    }
    const size_t n = s_.size();
    while (p_ < n) {
      if (s_[p_] != '<' || !tagStart(p_)) {
        size_t q = p_ + 1;
        for (;;) {
          q = s_.find('<', q);
          if (q == std::string_view::npos || tagStart(q)) break;
          ++q;
        }
        if (q == std::string_view::npos) q = n;
        t.kind = Tok::Kind::Text;
        t.at = p_;
        t.text = s_.substr(p_, q - p_);
        t.after = q;
        p_ = q;
        return t;
      }
      if (s_.compare(p_, 4, "<!--") == 0) {
        const size_t e = s_.find("-->", p_ + 4);
        p_ = e == std::string_view::npos ? n : e + 3;
        continue;
      }
      if (s_[p_ + 1] == '!' || s_[p_ + 1] == '?') {
        const size_t e = s_.find('>', p_ + 2);
        p_ = e == std::string_view::npos ? n : e + 1;
        continue;
      }
      // A tag, to its '>'; a quote counts only as an attribute's value.
      size_t q = p_ + 1;
      bool afterEquals = false;
      while (q < n && s_[q] != '>') {
        const char c = s_[q];
        if (afterEquals && (c == '"' || c == '\'')) {
          const size_t e = s_.find(c, q + 1);
          if (e == std::string_view::npos) break;
          q = e + 1;
          afterEquals = false;
          continue;
        }
        if (c == '=') {
          afterEquals = true;
        } else if (!isSpace(c)) {
          afterEquals = false;
        }
        ++q;
      }
      if (q >= n) {
        p_ = n;  // a tag cut off ends the page
        break;
      }
      size_t b = p_ + 1, e = q;
      t.at = p_;
      t.after = q + 1;
      p_ = q + 1;
      const bool end = s_[b] == '/';
      if (end) ++b;
      if (!end && e > b && s_[e - 1] == '/') {
        t.selfClosing = true;
        --e;
      }
      size_t m = b;
      while (m < e && !isSpace(s_[m]) && s_[m] != '/') ++m;
      t.kind = end ? Tok::Kind::End : Tok::Kind::Start;
      t.name = s_.substr(b, m - b);
      t.attrs = s_.substr(m, e - m);
      if (!end && !t.selfClosing && oneOf(t.name, kRawTags)) rawEnd_ = lowerText(t.name);
      return t;
    }
    t.kind = Tok::Kind::Done;
    t.at = t.after = n;
    return t;
  }

 private:
  bool tagStart(size_t q) const {
    if (q + 1 >= s_.size()) return false;
    const char c = s_[q + 1];
    if (isAlpha(c) || c == '!' || c == '?') return true;
    return c == '/' && q + 2 < s_.size() && isAlpha(s_[q + 2]);
  }
  // Where the raw element's end tag starts, or the end.
  size_t findEnd(size_t from) const {
    const size_t n = s_.size();
    for (size_t q = s_.find("</", from); q != std::string_view::npos; q = s_.find("</", q + 2)) {
      const size_t e = q + 2 + rawEnd_.size();
      if (e > n) break;
      if (!sameName(s_.substr(q + 2, rawEnd_.size()), rawEnd_)) continue;
      if (e == n || isSpace(s_[e]) || s_[e] == '>' || s_[e] == '/') return q;
    }
    return n;
  }

  std::string_view s_;
  size_t p_;
  std::string rawEnd_;
};

// An element skipped with what is in it: its name and how deep.
struct Skip {
  std::string name;
  int depth = 0;
  bool on() const { return depth > 0; }
  void start(std::string_view n) {
    name.assign(n);
    depth = 1;
  }
  // Follows a token while on.
  void follow(const Tok& t) {
    if (t.kind == Tok::Kind::Start && !t.selfClosing && sameName(t.name, name) && !oneOf(t.name, kVoidTags)) ++depth;
    if (t.kind == Tok::Kind::End && sameName(t.name, name)) --depth;
    // The head ends where the body starts, its end tag or not.
    if (sameName(name, "head") && t.kind == Tok::Kind::Start && sameName(t.name, "body")) depth = 0;
  }
};

bool hiddenElement(std::string_view attrs) {
  std::string v;
  if (attrText(attrs, "hidden", Charset::Utf8, v)) return true;
  return attrText(attrs, "aria-hidden", Charset::Utf8, v) && sameName(v, "true");
}

uint32_t visibleBytes(std::string_view text) {
  uint32_t n = 0;
  for (char c : text)
    if (!isSpace(c)) ++n;
  return n;
}

// --- The first pass: what the page is made of ----------------------------------------

struct Span {
  size_t from = 0, to = 0;
  uint32_t text = 0;
};

struct Scan {
  std::string title;  // raw
  std::string base;   // <base href>, decoded later
  std::string metaCharset;
  bool hasMain = false;
  Span main;
  std::vector<Span> articles;
  uint32_t text = 0;
};

// The charset a <meta> declares, lower case, or "".
std::string metaCharset(std::string_view attrs) {
  std::string v;
  if (attrText(attrs, "charset", Charset::Utf8, v)) return lowerText(v);
  if (attrText(attrs, "http-equiv", Charset::Utf8, v) && sameName(v, "content-type") &&
      attrText(attrs, "content", Charset::Utf8, v))
    return charsetOf(v);
  return {};
}

Scan scan(std::string_view html, size_t limit = std::string_view::npos) {
  Scan s;
  HtmlReader r(html, 0, limit);
  Skip skip;
  int mainDepth = 0, articleDepth = 0;
  std::string mainName;
  bool inTitle = false;
  for (Tok t = r.next(); t.kind != Tok::Kind::Done; t = r.next()) {
    if (t.kind == Tok::Kind::Text && t.raw && inTitle) {
      if (s.title.empty()) s.title.assign(t.text);
      inTitle = false;
      continue;
    }
    if (t.kind == Tok::Kind::Start && sameName(t.name, "title")) {
      inTitle = !t.selfClosing;
      continue;
    }
    if (t.kind == Tok::Kind::Start && sameName(t.name, "meta") && s.metaCharset.empty()) {
      s.metaCharset = metaCharset(t.attrs);
      continue;
    }
    if (t.kind == Tok::Kind::Start && sameName(t.name, "base") && s.base.empty()) {
      attrText(t.attrs, "href", Charset::Utf8, s.base);
      continue;
    }
    if (skip.on()) {
      skip.follow(t);
      continue;
    }
    if (t.kind == Tok::Kind::Start) {
      const bool isVoid = t.selfClosing || oneOf(t.name, kVoidTags);
      if (!isVoid && (oneOf(t.name, kAlwaysDrop) || hiddenElement(t.attrs))) {
        skip.start(t.name);
        continue;
      }
      if (isVoid) continue;
      std::string role;
      if (mainDepth > 0) {
        if (sameName(t.name, mainName)) ++mainDepth;
      } else if (!s.hasMain && (sameName(t.name, "main") ||
                                (attrText(t.attrs, "role", Charset::Utf8, role) && sameName(role, "main")))) {
        s.hasMain = true;
        mainName.assign(t.name);
        mainDepth = 1;
        s.main.from = t.at;
        s.main.to = html.size();
      }
      if (sameName(t.name, "article")) {
        if (articleDepth++ == 0) s.articles.push_back({t.at, html.size(), 0});
      }
      continue;
    }
    if (t.kind == Tok::Kind::End) {
      if (mainDepth > 0 && sameName(t.name, mainName) && --mainDepth == 0) s.main.to = t.after;
      if (articleDepth > 0 && sameName(t.name, "article") && --articleDepth == 0) s.articles.back().to = t.after;
      continue;
    }
    if (t.kind == Tok::Kind::Text && !t.raw) {
      const uint32_t n = visibleBytes(t.text);
      s.text += n;
      if (mainDepth > 0) s.main.text += n;
      if (articleDepth > 0) s.articles.back().text += n;
    }
  }
  return s;
}

// --- The second pass: blocks and links ------------------------------------------------

enum class Mode : uint8_t { Region, Body, All };

constexpr const char* kNoText = "(This page has no text to show.)";
constexpr const char* kCut = "(The rest of this page is not shown: it is longer than the Browser takes.)";

// Spaces and bytes past ASCII %-escaped, as a browser sends an address
// written with them.
std::string escapeHref(std::string_view href) {
  static const char kHex[] = "0123456789ABCDEF";
  std::string out;
  for (char c : href) {
    const uint8_t b = static_cast<uint8_t>(c);
    if (b == '\t' || b == '\n' || b == '\r') continue;
    if (b <= ' ' || b >= 0x7F) {
      out.push_back('%');
      out.push_back(kHex[b >> 4]);
      out.push_back(kHex[b & 15]);
    } else {
      out.push_back(c);
    }
  }
  return out;
}

class Emitter {
 public:
  Emitter(book::Chapter& out, PageLinks& links, PageInfo& info, Charset cs, const net::Url* base, Mode mode)
      : out_(out), links_(links), info_(info), cs_(cs), base_(base), mode_(mode) {}

  // Reads bytes [from, to) of `html`; the visible bytes it kept.
  uint32_t run(std::string_view html, size_t from, size_t to) {
    HtmlReader r(html, from, to);
    for (Tok t = r.next(); t.kind != Tok::Kind::Done && !done_; t = r.next()) take(t);
    closeLink();
    flush();
    return kept_;
  }

 private:
  bool dropped(const Tok& t) const {
    if (oneOf(t.name, kAlwaysDrop) || hiddenElement(t.attrs)) return true;
    if (mode_ == Mode::All) return false;
    if (oneOf(t.name, kChromeDrop)) return true;
    return mode_ == Mode::Body && sameName(t.name, "header");
  }

  void take(const Tok& t) {
    if (skip_.on()) {
      skip_.follow(t);
      return;
    }
    if (t.kind == Tok::Kind::Text) {
      if (!t.raw) text(t.text);
      return;
    }
    const std::string_view name = t.name;
    const bool start = t.kind == Tok::Kind::Start;
    const bool isVoid = t.selfClosing || oneOf(name, kVoidTags);
    if (start && !isVoid && dropped(t)) {
      skip_.start(name);
      return;
    }
    if (sameName(name, "a")) {
      closeLink();
      if (start && !t.selfClosing) openLink(t.attrs);
      return;
    }
    if (sameName(name, "br")) {
      if (start && out_.text.size() > blockStart_) {
        while (out_.text.size() > blockStart_ && out_.text.back() == ' ') out_.text.pop_back();
        out_.text.push_back('\n');
      }
      return;
    }
    if (sameName(name, "td") || sameName(name, "th")) {
      if (out_.text.size() > blockStart_ && out_.text.back() != ' ' && out_.text.back() != '\n') out_.text.push_back(' ');
      return;
    }
    if (!oneOf(name, kBlockTags)) return;  // inline: its text flows on
    if (linkOpen_ && oneOf(name, kLinkInline)) {
      // Part of the link's run: a space, not a new block.
      if (out_.text.size() > blockStart_ && out_.text.back() != ' ' && out_.text.back() != '\n') out_.text.push_back(' ');
      return;
    }
    if (linkOpen_ && oneOf(name, kLinkEnders)) closeLink();
    flush();
    const int level = headingLevel(name);
    if (level) heading_ = start && !t.selfClosing ? level : 0;
    // A heading left open ends at the next paragraph, item or row.
    if (!level && start && oneOf(name, kHeadingEnders)) heading_ = 0;
    if (sameName(name, "pre") && !t.selfClosing) {
      pre_ = start ? pre_ + 1 : std::max(0, pre_ - 1);
      preOpened_ = start;  // a line break right after <pre> is not its text
    }
    if (sameName(name, "blockquote") && !t.selfClosing) quote_ = start ? quote_ + 1 : std::max(0, quote_ - 1);
    if (sameName(name, "ul") || sameName(name, "ol") || sameName(name, "menu") || sameName(name, "dir")) {
      if (start && !t.selfClosing) {
        lists_.push_back({sameName(name, "ol"), 1});
        std::string v;
        if (lists_.back().ordered && attrText(t.attrs, "start", cs_, v)) lists_.back().next = std::atoi(v.c_str());
      } else if (!start && !lists_.empty()) {
        lists_.pop_back();
      }
    }
    if (sameName(name, "li")) {
      if (start && !t.selfClosing) {
        marker_ = !lists_.empty() && lists_.back().ordered ? std::to_string(lists_.back().next++) + ". " : "• ";
      } else {
        marker_.clear();
      }
    }
  }

  void text(std::string_view raw) {
    piece_.assign("x");  // so a leading space is kept, then dropped below
    decode(piece_, raw, pre_ == 0, cs_);
    piece_.erase(0, 1);
    for (char& c : piece_)
      if (c == '\t') c = ' ';
    if (preOpened_) {
      if (!piece_.empty() && piece_[0] == '\r') piece_.erase(0, 1);
      if (!piece_.empty() && piece_[0] == '\n') piece_.erase(0, 1);
      preOpened_ = false;
    }
    const bool empty = out_.text.size() == blockStart_;
    size_t from = 0;
    if (pre_ == 0 && (empty || out_.text.back() == ' ' || out_.text.back() == '\n'))
      while (from < piece_.size() && piece_[from] == ' ') ++from;
    if (from >= piece_.size()) return;
    if (out_.text.size() + piece_.size() - from > kMaxPageText) {
      info_.cut = done_ = true;
      return;
    }
    if (empty && !marker_.empty()) {
      out_.text.append(marker_);
      marker_.clear();
      item_ = true;
    }
    if (linkPending_) {
      linkStart_ = static_cast<uint32_t>(out_.text.size());
      linkPending_ = false;
    }
    out_.text.append(piece_, from, std::string::npos);
    kept_ += visibleBytes(std::string_view(piece_).substr(from));
  }

  void openLink(std::string_view attrs) {
    std::string href;
    if (!attrText(attrs, "href", cs_, href)) return;  // a name, not a link
    net::Url to;
    const std::string escaped = escapeHref(href);
    const bool ok = !href.empty() && href[0] != '#' &&
                    (base_ ? net::resolveUrl(*base_, escaped, to) : net::parseUrl(escaped, to));
    const std::string text = ok ? to.text() : std::string();
    if (!ok || text.size() > net::kWebMaxUrlBytes || links_.size() >= kMaxPageLinks) {
      ++info_.linksDropped;
      return;
    }
    linkUrl_ = text;
    linkOpen_ = linkPending_ = true;
  }

  void closeLink() {
    if (linkOpen_ && !linkPending_) {
      size_t end = out_.text.size();
      while (end > linkStart_ && (out_.text[end - 1] == ' ' || out_.text[end - 1] == '\n')) --end;
      if (end > linkStart_) {
        PageLink l;
        l.start = linkStart_;
        l.len = static_cast<uint32_t>(end - linkStart_);
        l.url = static_cast<uint32_t>(links_.urls.size());
        l.urlLen = static_cast<uint16_t>(linkUrl_.size());
        links_.urls.append(linkUrl_);
        links_.list.push_back(l);
      }
    } else if (linkOpen_) {
      ++info_.linksDropped;  // a link with no text: a picture's
    }
    linkOpen_ = linkPending_ = false;
  }

  void flush() {
    while (out_.text.size() > blockStart_ && (out_.text.back() == ' ' || out_.text.back() == '\n')) out_.text.pop_back();
    // A block of only no-break spaces (a spacer) is no block.
    bool blank = true;
    for (size_t i = blockStart_; i < out_.text.size() && blank; ++i) {
      const char c = out_.text[i];
      if (c == ' ' || c == '\n') continue;
      if (c == '\xC2' && i + 1 < out_.text.size() && out_.text[i + 1] == '\xA0') {
        ++i;
        continue;
      }
      blank = false;
    }
    if (blank) {
      out_.text.resize(blockStart_);
      while (!links_.list.empty() && links_.list.back().start >= blockStart_) {
        links_.urls.resize(links_.list.back().url);
        links_.list.pop_back();
      }
      if (linkOpen_ && !linkPending_ && linkStart_ >= blockStart_) linkPending_ = true;
    }
    if (out_.text.size() > blockStart_) {
      book::Block b;
      b.kind = heading_ ? book::BlockKind::Heading : item_ ? book::BlockKind::ListItem : book::BlockKind::Paragraph;
      b.level = static_cast<uint8_t>(heading_);
      b.quote = static_cast<uint8_t>(std::min(quote_, 255));
      b.start = static_cast<uint32_t>(blockStart_);
      b.len = static_cast<uint32_t>(out_.text.size() - blockStart_);
      out_.blocks.push_back(b);
    }
    blockStart_ = out_.text.size();
    item_ = false;
  }

  struct List {
    bool ordered;
    int next;
  };

  book::Chapter& out_;
  PageLinks& links_;
  PageInfo& info_;
  Charset cs_;
  const net::Url* base_;
  Mode mode_;
  Skip skip_;
  size_t blockStart_ = 0;
  int heading_ = 0, pre_ = 0, quote_ = 0;
  bool item_ = false, done_ = false, preOpened_ = false;
  std::string marker_, piece_;
  std::vector<List> lists_;
  bool linkOpen_ = false, linkPending_ = false;
  uint32_t linkStart_ = 0;
  std::string linkUrl_;
  uint32_t kept_ = 0;
};

Charset pick(std::string_view html, std::string_view contentType, const std::string& meta, PageInfo& info) {
  info.charset = charsetOf(contentType);
  if (info.charset.empty()) info.charset = meta;
  // A UTF-8 byte order mark says so whatever is declared.
  if (html.size() >= 3 && html.compare(0, 3, "\xEF\xBB\xBF") == 0) {
    info.charsetKnown = true;
    info.decodedAs = "utf-8";
    return Charset::Utf8;
  }
  bool known = true;
  const Charset cs = charsetFor(info.charset, known);
  info.charsetKnown = known;
  info.decodedAs = charsetName(cs);
  return cs;
}

std::string decodedTitle(std::string_view raw, Charset cs) {
  std::string out;
  decode(out, raw, true, cs);
  return std::string(trimView(out));
}

}  // namespace

std::string charsetOf(std::string_view contentType) {
  std::string lowered = lowerText(contentType);
  const size_t at = lowered.find("charset");
  if (at == std::string::npos) return {};
  size_t i = at + 7;
  while (i < lowered.size() && isSpace(lowered[i])) ++i;
  if (i >= lowered.size() || lowered[i] != '=') return {};
  ++i;
  while (i < lowered.size() && (isSpace(lowered[i]) || lowered[i] == '"' || lowered[i] == '\'')) ++i;
  size_t e = i;
  while (e < lowered.size() && !isSpace(lowered[e]) && lowered[e] != ';' && lowered[e] != '"' && lowered[e] != '\'') ++e;
  return lowered.substr(i, e - i);
}

std::string pageTitle(std::string_view html, std::string_view contentType) {
  const Scan s = scan(html, 64 * 1024);
  PageInfo info;
  const Charset cs = pick(html, contentType, s.metaCharset, info);
  return decodedTitle(s.title, cs);
}

void parsePage(std::string_view html, std::string_view pageUrl, std::string_view contentType, book::Chapter& out,
               PageLinks& links, PageInfo& info) {
  out.clear();
  links.clear();
  info = PageInfo();
  const Scan s = scan(html);
  const Charset cs = pick(html, contentType, s.metaCharset, info);
  info.title = decodedTitle(s.title, cs);
  info.textBytes = s.text;

  // The base for relative links: <base href> read against the page's URL.
  net::Url page, base;
  const bool hasPage = net::parseUrl(pageUrl, page);
  bool hasBase = hasPage;
  if (hasPage) base = page;
  if (!s.base.empty()) {
    net::Url b;
    const std::string escaped = escapeHref(s.base);
    if (hasPage ? net::resolveUrl(page, escaped, b) : net::parseUrl(escaped, b)) {
      base = b;
      hasBase = true;
    }
  }

  // Where to read: the main, an article, or the body.
  Mode mode = Mode::Body;
  size_t from = 0, to = html.size();
  uint32_t walked = s.text;
  const uint32_t fifth = s.text / 5;
  if (s.hasMain && s.main.text > 0 && s.main.text >= fifth) {
    mode = Mode::Region;
    from = s.main.from;
    to = s.main.to;
    walked = s.main.text;
    info.extract = "main";
  } else if (!s.articles.empty()) {
    uint32_t all = 0;
    const Span* best = &s.articles[0];
    for (const Span& a : s.articles) {
      all += a.text;
      if (a.text > best->text) best = &a;
    }
    if (best->text > 0 && best->text * 2 >= all && best->text >= fifth) {
      mode = Mode::Region;
      from = best->from;
      to = best->to;
      walked = best->text;
      info.extract = "article";
    }
  }
  const uint32_t kept = Emitter(out, links, info, cs, hasBase ? &base : nullptr, mode).run(html, from, to);
  // Most of it dropped: read it all again, with only what is never text left out.
  if (kept * 4 < walked && s.text >= 400) {
    out.clear();
    links.clear();
    info.linksDropped = 0;
    info.cut = false;
    info.extract = "all";
    Emitter(out, links, info, cs, hasBase ? &base : nullptr, Mode::All).run(html, 0, html.size());
  }
  if (info.title.empty()) {
    for (const book::Block& b : out.blocks)
      if (b.kind == book::BlockKind::Heading) {
        info.title.assign(out.text.data() + b.start, std::min<uint32_t>(b.len, 200));
        for (char& c : info.title)
          if (c == '\n') c = ' ';
        break;
      }
  }
  if (info.cut) {
    book::Block b;
    b.start = static_cast<uint32_t>(out.text.size());
    out.text.append(kCut);
    b.len = static_cast<uint32_t>(out.text.size() - b.start);
    out.blocks.push_back(b);
  }
  if (out.blocks.empty()) {
    out.text.assign(kNoText);
    book::Block b;
    b.len = static_cast<uint32_t>(out.text.size());
    out.blocks.push_back(b);
  }
}

}  // namespace web
