#include "dev_apps.h"

#include <cstdio>

#include "dev_command.h"

namespace dev {

namespace {

std::string_view takeWord(std::string_view& s) {
  while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
  const std::string_view w = s.substr(0, s.find(' '));
  s.remove_prefix(w.size());
  return w;
}

int hexDigit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }

bool addHex(std::string_view hex, std::string& out) {
  if (hex.size() % 2 != 0) return false;
  for (size_t i = 0; i < hex.size(); i += 2) {
    const int hi = hexDigit(hex[i]), lo = hexDigit(hex[i + 1]);
    if (hi < 0 || lo < 0) return false;
    out.push_back(static_cast<char>(hi << 4 | lo));
  }
  return out.size() <= ui::kMaxCardAppFile;
}

}  // namespace

bool AppFiles::run(std::string_view text, std::string& answer, bool& changed) {
  const std::string_view verb = takeWord(text);
  const std::string key(takeWord(text));
  changed = false;
  char line[128];
  if (verb == "remove" && !key.empty() && text.empty()) {
    changed = card_.remove(key);
    std::snprintf(line, sizeof(line), "ui: dev apps removed app=%.16s ok=%d", key.c_str(), changed ? 1 : 0);
    answer = line;
    return true;
  }
  const std::string file(takeWord(text));
  const std::string_view piece = takeWord(text);
  if (verb != "put" || piece.empty() || !text.empty()) return false;
  const std::string path = key + "/" + file;
  if (piece == "end") {
    std::string back;
    const bool ok = path == of_ && card_.write(key, file, bytes_) &&
                    card_.read(key, file.c_str(), back) == ui::CardRead::Read && back == bytes_;
    std::snprintf(line, sizeof(line), "ui: dev apps put app=%.16s file=%.8s bytes=%u crc32=%08lx written=%d",
                  key.c_str(), file.c_str(), static_cast<unsigned>(back.size()),
                  static_cast<unsigned long>(crc32(reinterpret_cast<const uint8_t*>(back.data()), back.size())),
                  ok ? 1 : 0);
    changed = ok;
    of_.clear();
    std::string().swap(bytes_);
  } else {
    bool ok;
    if (piece == "start") {
      ok = ui::validCardAppKey(key) && (file == ui::kCardAppText || file == ui::kCardAppScript);
      bytes_.clear();
      of_ = path;
    } else {
      ok = path == of_ && addHex(piece, bytes_);
    }
    if (!ok) of_.clear();  // and so `end` refuses it
    std::snprintf(line, sizeof(line), "ui: dev apps put app=%.16s file=%.8s so_far=%u ok=%d", key.c_str(),
                  file.c_str(), static_cast<unsigned>(bytes_.size()), ok ? 1 : 0);
  }
  answer = line;
  return true;
}

}  // namespace dev
