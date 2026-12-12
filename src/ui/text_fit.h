// Text fitted to a width, for lines that must not run over: cut with an
// ellipsis, the end of what was typed, or wrapped at spaces into a fixed
// number of lines. Shared by Preferences > Wi-Fi and the Sync app.
#pragma once

#include <string>
#include <vector>

#include "gfx.h"

namespace ui {

// Takes the last character off `text`, all of its bytes (UTF-8: those after
// its first are 10xxxxxx).
inline void dropLastCharacter(std::string& text) {
  while (!text.empty()) {
    const bool first = (static_cast<unsigned char>(text.back()) & 0xC0) != 0x80;
    text.pop_back();
    if (first) return;
  }
}

// `text` cut to `width` with an ellipsis.
inline std::string fitted(const Font& f, std::string text, int width) {
  if (Surface::textWidth(f, text.c_str()) <= width) return text;
  while (!text.empty() && Surface::textWidth(f, (text + "…").c_str()) > width) dropLastCharacter(text);
  return text + "…";
}

// The end of `text` that fits `width`: a field shows what was typed last.
inline std::string tail(const Font& f, const std::string& text, int width) {
  size_t start = 0;
  while (start < text.size() && Surface::textWidth(f, text.c_str() + start) > width) {
    ++start;
    while (start < text.size() && (static_cast<unsigned char>(text[start]) & 0xC0) == 0x80) ++start;
  }
  return text.substr(start);
}

// `text` in at most `maxLines` lines of `width`, broken at spaces; the
// last cut with an ellipsis when it is longer still.
inline std::vector<std::string> wrapLines(const Font& f, const std::string& text, int width, int maxLines) {
  std::vector<std::string> out;
  std::string rest = text;
  while (!rest.empty() && static_cast<int>(out.size()) < maxLines) {
    if (Surface::textWidth(f, rest.c_str()) <= width || static_cast<int>(out.size()) + 1 == maxLines) {
      out.push_back(fitted(f, rest, width));
      break;
    }
    size_t cut = 0;
    for (size_t i = 0; i < rest.size(); ++i) {
      if (rest[i] != ' ') continue;
      if (Surface::textWidth(f, rest.substr(0, i).c_str()) > width) break;
      cut = i;
    }
    if (cut == 0) {
      out.push_back(fitted(f, rest, width));
      break;
    }
    out.push_back(rest.substr(0, cut));
    rest = rest.substr(cut + 1);
  }
  return out;
}

// Two lines of wrapLines(), as separate strings (empty when unused).
inline void wrapTwo(const Font& f, const std::string& text, int width, std::string& a, std::string& b) {
  const std::vector<std::string> l = wrapLines(f, text, width, 2);
  a = l.size() > 0 ? l[0] : "";
  b = l.size() > 1 ? l[1] : "";
}

// `text` in at most `maxLines` lines of `width`, by words, with nothing to
// mark a cut: text to glance at, whole a tap away (Datebook's week bars).
// A word wider than a line shows the characters that fit, at least one,
// and the rest of it is not shown. Lines past `maxLines` are not shown;
// a line cut short does not end on a joining mark ("Book club &").
inline std::vector<std::string> wrapWordsUnmarked(const Font& f, const std::string& text, int width, int maxLines) {
  std::vector<std::string> words;
  size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && text[i] == ' ') ++i;
    size_t j = i;
    while (j < text.size() && text[j] != ' ') ++j;
    if (j > i) words.push_back(text.substr(i, j - i));
    i = j;
  }
  auto fits = [&](const std::string& t) { return Surface::textWidth(f, t.c_str()) <= width; };
  std::vector<std::string> lines;
  size_t k = 0;
  while (k < words.size() && static_cast<int>(lines.size()) < maxLines) {
    std::string line;
    while (k < words.size()) {
      const std::string next = line.empty() ? words[k] : line + " " + words[k];
      if (!fits(next)) break;
      line = next;
      ++k;
    }
    if (line.empty()) {
      line = words[k++];
      while (!fits(line)) {
        std::string shorter = line;
        dropLastCharacter(shorter);
        if (shorter.empty()) break;
        line = shorter;
      }
    }
    lines.push_back(line);
  }
  if (k < words.size() && !lines.empty()) {
    std::string& last = lines.back();
    for (;;) {
      const size_t sp = last.rfind(' ');
      if (sp == std::string::npos || last.find_first_not_of("&/-", sp + 1) != std::string::npos) break;
      last.erase(sp);
    }
  }
  return lines;
}

}  // namespace ui
