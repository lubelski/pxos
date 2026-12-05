// The text decoding behind xml.h, as templates over the string appended to
// (std::string, or store::Text in bulk memory). Included by xml.h.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace book {

// The code point of an entity's name ("amp", "eacute"), or false.
bool entityCode(std::string_view name, uint32_t& code);
// Windows-1252's characters for bytes 0x80 to 0x9F (0 where it has none).
extern const uint16_t kCp1252High[32];

template <class String>
void appendUtf8(String& out, uint32_t c) {
  if (c < 0x80) {
    out.push_back(static_cast<char>(c));
  } else if (c < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (c >> 6)));
    out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else if (c < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (c >> 12)));
    out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (c >> 18)));
    out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
  }
}

namespace detail {

// The UTF-8 sequence at `s[i]`: its code point and length, or false.
inline bool utf8At(std::string_view s, size_t i, uint32_t& c, size_t& n) {
  const unsigned char b = static_cast<unsigned char>(s[i]);
  if (b < 0x80) {
    c = b;
    n = 1;
    return true;
  }
  int more;
  uint32_t min;
  if ((b & 0xE0) == 0xC0) {
    more = 1, c = b & 0x1F, min = 0x80;
  } else if ((b & 0xF0) == 0xE0) {
    more = 2, c = b & 0x0F, min = 0x800;
  } else if ((b & 0xF8) == 0xF0) {
    more = 3, c = b & 0x07, min = 0x10000;
  } else {
    return false;
  }
  if (i + static_cast<size_t>(more) >= s.size()) return false;
  for (int k = 1; k <= more; ++k) {
    const unsigned char t = static_cast<unsigned char>(s[i + static_cast<size_t>(k)]);
    if ((t & 0xC0) != 0x80) return false;
    c = (c << 6) | (t & 0x3F);
  }
  if (c < min || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) return false;
  n = static_cast<size_t>(more) + 1;
  return true;
}

inline bool isSpace(char ch) { return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f'; }

template <class String>
void appendChar(String& out, uint32_t c, bool collapse) {
  // Characters that show as nothing go: the soft hyphen (no hyphenation
  // here), the zero-width space and joiners, the byte order mark.
  if (c == 0xAD || c == 0x200B || c == 0x200C || c == 0x200D || c == 0xFEFF) return;
  if (collapse && (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f')) {
    if (!out.empty() && out.back() != ' ' && out.back() != '\n') out.push_back(' ');
    return;
  }
  if (c < 0x20 && c != '\n' && c != '\t') return;  // other control characters
  appendUtf8(out, c);
}

}  // namespace detail

template <class String>
void appendText(String& out, std::string_view raw, bool collapse, bool entities) {
  size_t i = 0;
  while (i < raw.size()) {
    const char ch = raw[i];
    if (ch == '&' && entities) {
      // An entity, up to its ';' within a short distance; anything else is
      // an ampersand.
      const size_t semi = raw.find(';', i + 1);
      if (semi != std::string_view::npos && semi - i <= 10) {
        const std::string_view body = raw.substr(i + 1, semi - i - 1);
        uint32_t c = 0;
        bool ok = false;
        if (!body.empty() && body[0] == '#') {
          const bool hex = body.size() > 1 && (body[1] == 'x' || body[1] == 'X');
          ok = body.size() > (hex ? 2u : 1u);
          for (size_t k = hex ? 2 : 1; k < body.size() && ok; ++k) {
            const char d = body[k];
            int v = -1;
            if (d >= '0' && d <= '9') v = d - '0';
            if (hex && d >= 'a' && d <= 'f') v = d - 'a' + 10;
            if (hex && d >= 'A' && d <= 'F') v = d - 'A' + 10;
            if (v < 0) ok = false;
            c = c * (hex ? 16 : 10) + static_cast<uint32_t>(v);
            if (c > 0x10FFFF) ok = false;
          }
          // A reference to a C1 byte means Windows-1252's character, as
          // browsers read it.
          if (ok && c >= 0x80 && c < 0xA0 && kCp1252High[c - 0x80]) c = kCp1252High[c - 0x80];
          if (ok && (c == 0 || (c >= 0xD800 && c <= 0xDFFF))) ok = false;
        } else {
          ok = entityCode(body, c);
        }
        if (ok) {
          detail::appendChar(out, c, collapse);
          i = semi + 1;
          continue;
        }
      }
      out.push_back('&');
      ++i;
      continue;
    }
    if (collapse && detail::isSpace(ch)) {
      detail::appendChar(out, ' ', true);
      ++i;
      continue;
    }
    uint32_t c;
    size_t n;
    if (detail::utf8At(raw, i, c, n)) {
      detail::appendChar(out, c, collapse);
      i += n;
      continue;
    }
    // Not UTF-8: the byte as Latin-1, or Windows-1252 in its C1 range.
    const unsigned char b = static_cast<unsigned char>(ch);
    c = b >= 0x80 && b < 0xA0 ? kCp1252High[b - 0x80] : b;
    if (c) detail::appendChar(out, c, collapse);
    ++i;
  }
}

}  // namespace book
