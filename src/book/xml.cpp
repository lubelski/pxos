#include "xml.h"

#include <cstring>

namespace book {

const uint16_t kCp1252High[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                  0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
                                  0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                  0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

namespace {

struct Entity {
  const char* name;
  uint16_t code;
};

// XML's five, Latin-1's (HTML 4's, 160 to 255), and the punctuation and
// symbols books use. HTML has more; a name not here stays as written.
constexpr Entity kEntities[] = {
    {"amp", '&'},       {"lt", '<'},        {"gt", '>'},        {"quot", '"'},      {"apos", '\''},
    {"nbsp", 160},      {"iexcl", 161},     {"cent", 162},      {"pound", 163},     {"curren", 164},
    {"yen", 165},       {"brvbar", 166},    {"sect", 167},      {"uml", 168},       {"copy", 169},
    {"ordf", 170},      {"laquo", 171},     {"not", 172},       {"shy", 173},       {"reg", 174},
    {"macr", 175},      {"deg", 176},       {"plusmn", 177},    {"sup2", 178},      {"sup3", 179},
    {"acute", 180},     {"micro", 181},     {"para", 182},      {"middot", 183},    {"cedil", 184},
    {"sup1", 185},      {"ordm", 186},      {"raquo", 187},     {"frac14", 188},    {"frac12", 189},
    {"frac34", 190},    {"iquest", 191},    {"Agrave", 192},    {"Aacute", 193},    {"Acirc", 194},
    {"Atilde", 195},    {"Auml", 196},      {"Aring", 197},     {"AElig", 198},     {"Ccedil", 199},
    {"Egrave", 200},    {"Eacute", 201},    {"Ecirc", 202},     {"Euml", 203},      {"Igrave", 204},
    {"Iacute", 205},    {"Icirc", 206},     {"Iuml", 207},      {"ETH", 208},       {"Ntilde", 209},
    {"Ograve", 210},    {"Oacute", 211},    {"Ocirc", 212},     {"Otilde", 213},    {"Ouml", 214},
    {"times", 215},     {"Oslash", 216},    {"Ugrave", 217},    {"Uacute", 218},    {"Ucirc", 219},
    {"Uuml", 220},      {"Yacute", 221},    {"THORN", 222},     {"szlig", 223},     {"agrave", 224},
    {"aacute", 225},    {"acirc", 226},     {"atilde", 227},    {"auml", 228},      {"aring", 229},
    {"aelig", 230},     {"ccedil", 231},    {"egrave", 232},    {"eacute", 233},    {"ecirc", 234},
    {"euml", 235},      {"igrave", 236},    {"iacute", 237},    {"icirc", 238},     {"iuml", 239},
    {"eth", 240},       {"ntilde", 241},    {"ograve", 242},    {"oacute", 243},    {"ocirc", 244},
    {"otilde", 245},    {"ouml", 246},      {"divide", 247},    {"oslash", 248},    {"ugrave", 249},
    {"uacute", 250},    {"ucirc", 251},     {"uuml", 252},      {"yacute", 253},    {"thorn", 254},
    {"yuml", 255},      {"OElig", 0x152},   {"oelig", 0x153},   {"Scaron", 0x160},  {"scaron", 0x161},
    {"Yuml", 0x178},    {"fnof", 0x192},    {"circ", 0x2C6},    {"tilde", 0x2DC},   {"ensp", 0x2002},
    {"emsp", 0x2003},   {"thinsp", 0x2009}, {"zwnj", 0x200C},   {"zwj", 0x200D},    {"ndash", 0x2013},
    {"mdash", 0x2014},  {"lsquo", 0x2018},  {"rsquo", 0x2019},  {"sbquo", 0x201A},  {"ldquo", 0x201C},
    {"rdquo", 0x201D},  {"bdquo", 0x201E},  {"dagger", 0x2020}, {"Dagger", 0x2021}, {"bull", 0x2022},
    {"hellip", 0x2026}, {"permil", 0x2030}, {"prime", 0x2032}, {"Prime", 0x2033},  {"lsaquo", 0x2039},
    {"rsaquo", 0x203A}, {"euro", 0x20AC},   {"trade", 0x2122},  {"larr", 0x2190},   {"rarr", 0x2192},
    {"minus", 0x2212},
};

bool space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

const char* findText(const char* from, const char* end, const char* what) {
  const size_t n = std::strlen(what);
  for (const char* p = from; p + n <= end; ++p)
    if (std::memcmp(p, what, n) == 0) return p;
  return nullptr;
}

}  // namespace

bool entityCode(std::string_view name, uint32_t& code) {
  for (const Entity& e : kEntities)
    if (name == e.name) {
      code = e.code;
      return true;
    }
  return false;
}

XmlToken XmlReader::next() {
  XmlToken t;
  while (p_ < end_) {
    if (*p_ != '<') {
      const char* lt = static_cast<const char*>(std::memchr(p_, '<', static_cast<size_t>(end_ - p_)));
      const char* stop = lt ? lt : end_;
      t.kind = XmlToken::Kind::Text;
      t.text = std::string_view(p_, static_cast<size_t>(stop - p_));
      p_ = stop;
      return t;
    }
    // A comment, CDATA, a doctype or a processing instruction.
    const size_t left = static_cast<size_t>(end_ - p_);
    if (left >= 4 && std::memcmp(p_, "<!--", 4) == 0) {
      const char* e = findText(p_ + 4, end_, "-->");
      p_ = e ? e + 3 : end_;
      continue;
    }
    if (left >= 9 && std::memcmp(p_, "<![CDATA[", 9) == 0) {
      const char* e = findText(p_ + 9, end_, "]]>");
      const char* stop = e ? e : end_;
      t.kind = XmlToken::Kind::Text;
      t.text = std::string_view(p_ + 9, static_cast<size_t>(stop - p_ - 9));
      t.cdata = true;
      p_ = e ? e + 3 : end_;
      return t;
    }
    if (left >= 2 && (p_[1] == '!' || p_[1] == '?')) {
      // To its '>', past a bracketed internal subset in a doctype.
      const char* q = p_ + 2;
      int depth = 0;
      while (q < end_ && (*q != '>' || depth > 0)) {
        if (*q == '[') ++depth;
        if (*q == ']' && depth > 0) --depth;
        ++q;
      }
      p_ = q < end_ ? q + 1 : end_;
      continue;
    }
    // A tag: to its '>', past any '>' inside a quoted attribute value.
    const char* q = p_ + 1;
    char quote = 0;
    while (q < end_ && (quote || *q != '>')) {
      if (quote) {
        if (*q == quote) quote = 0;
      } else if (*q == '"' || *q == '\'') {
        quote = *q;
      }
      ++q;
    }
    if (q >= end_) {
      p_ = end_;  // an unclosed tag ends the input
      break;
    }
    const char* body = p_ + 1;
    const char* bodyEnd = q;
    p_ = q + 1;
    bool endTag = false;
    if (body < bodyEnd && *body == '/') {
      endTag = true;
      ++body;
    }
    if (!endTag && bodyEnd > body && bodyEnd[-1] == '/') {
      t.selfClosing = true;
      --bodyEnd;
    }
    const char* n = body;
    while (n < bodyEnd && !space(*n) && *n != '/') ++n;
    if (n == body) continue;  // "<>" or "< x": not a tag
    t.kind = endTag ? XmlToken::Kind::EndTag : XmlToken::Kind::StartTag;
    t.name = std::string_view(body, static_cast<size_t>(n - body));
    t.attrs = std::string_view(n, static_cast<size_t>(bodyEnd - n));
    return t;
  }
  t.kind = XmlToken::Kind::End;
  return t;
}

std::string_view localName(std::string_view name) {
  const size_t colon = name.rfind(':');
  return colon == std::string_view::npos ? name : name.substr(colon + 1);
}

bool sameName(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (lower(a[i]) != lower(b[i])) return false;
  return true;
}

bool attr(std::string_view attrs, std::string_view name, std::string& out) {
  size_t i = 0;
  while (i < attrs.size()) {
    while (i < attrs.size() && (space(attrs[i]) || attrs[i] == '/')) ++i;
    const size_t ns = i;
    while (i < attrs.size() && !space(attrs[i]) && attrs[i] != '=') ++i;
    const std::string_view key = attrs.substr(ns, i - ns);
    while (i < attrs.size() && space(attrs[i])) ++i;
    std::string_view value;
    if (i < attrs.size() && attrs[i] == '=') {
      ++i;
      while (i < attrs.size() && space(attrs[i])) ++i;
      if (i < attrs.size() && (attrs[i] == '"' || attrs[i] == '\'')) {
        const char q = attrs[i++];
        const size_t vs = i;
        while (i < attrs.size() && attrs[i] != q) ++i;
        value = attrs.substr(vs, i - vs);
        if (i < attrs.size()) ++i;
      } else {
        const size_t vs = i;
        while (i < attrs.size() && !space(attrs[i])) ++i;
        value = attrs.substr(vs, i - vs);
      }
    }
    if (key.empty()) {
      ++i;
      continue;
    }
    // "epub:type" is asked for whole; "href" matches "xlink:href" too.
    if (sameName(key, name) || (name.find(':') == std::string_view::npos && sameName(localName(key), name))) {
      out.clear();
      appendText(out, value, false);
      return true;
    }
  }
  return false;
}

std::string plainText(std::string_view raw) {
  std::string out;
  appendText(out, raw, true);
  while (!out.empty() && out.front() == ' ') out.erase(out.begin());
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}

}  // namespace book
