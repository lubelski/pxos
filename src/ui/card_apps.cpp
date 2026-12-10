#include "card_apps.h"

#include <algorithm>
#include <cstring>

#include "icons.h"

namespace ui {

namespace {

constexpr size_t kMaxName = 24;  // characters

std::string_view trimmed(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

// The next line of `s`, taken off it.
std::string_view takeLine(std::string_view& s) {
  const size_t nl = s.find('\n');
  const std::string_view line = s.substr(0, nl);
  s.remove_prefix(nl == std::string_view::npos ? s.size() : nl + 1);
  return line;
}

// The first kMaxName characters, control characters left out.
std::string shortText(std::string_view s) {
  std::string out;
  size_t n = 0;
  for (const char c : s) {
    const auto u = static_cast<unsigned char>(c);
    if (u < ' ' || u == 0x7F) continue;
    if ((u & 0xC0) != 0x80 && ++n > kMaxName) break;
    out += c;
  }
  return std::string(trimmed(out));
}

std::string capital(std::string s) {
  if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
  return s;
}

// "step "Step" 1, 5, 10". Empty, or what is wrong.
const char* parsePref(std::string_view v, const std::vector<CardAppPref>& before, CardAppPref& out) {
  const size_t end = v.find_first_of(" \t");
  out.key = std::string(v.substr(0, end));
  v = end == std::string_view::npos ? std::string_view() : trimmed(v.substr(end));
  const bool letters = !out.key.empty() && out.key.size() <= 20 && out.key[0] >= 'a' && out.key[0] <= 'z' &&
                       out.key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") == std::string::npos;
  if (!letters) return "A preference's key is small letters and figures.";
  for (const CardAppPref& p : before)
    if (p.key == out.key) return "Two preferences have the same key.";
  out.label = capital(out.key);
  if (!v.empty() && v[0] == '"') {
    const size_t close = v.find('"', 1);
    if (close == std::string_view::npos) return "The label's second quote is missing.";
    out.label = shortText(v.substr(1, close - 1));
    v = trimmed(v.substr(close + 1));
  }
  if (out.label.empty() || out.label.back() != ':') out.label += ":";
  while (!v.empty()) {
    const size_t comma = v.find(',');
    const std::string word = shortText(trimmed(v.substr(0, comma)));
    if (!word.empty()) out.choices.push_back(word);
    v = comma == std::string_view::npos ? std::string_view() : v.substr(comma + 1);
  }
  if (out.choices.size() < 2) return "A preference has two choices or more.";
  return out.choices.size() > kMaxCardAppChoices ? "A preference has eight choices at most." : "";
}

// The icons kept (cardIconsBytes): this, then a record for each, the app's
// key and a 0 after it for each byte it is short of kIconKeyBytes, and its
// icon.
constexpr std::string_view kIconsMagic = "PXOSICO1";
constexpr size_t kIconKeyBytes = 16;

std::string folderOf(const std::string& key) { return std::string(kCardAppsFolder) + "/" + key; }

}  // namespace

AppText parseAppText(std::string_view text) {
  AppText out;
  int line = 1;
  const auto wrong = [&out, &line](const std::string& what) {
    if (!out.error.empty()) return;
    out.error = what;
    out.errorLine = line;
  };
  if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
  constexpr std::string_view kFirst = "pxos-app:";
  const std::string_view first = trimmed(takeLine(text));
  const std::string_view format = first.substr(0, kFirst.size()) == kFirst ? trimmed(first.substr(kFirst.size())) : "";
  if (format.empty() || format.size() > 4 || format.find_first_not_of("0123456789") != std::string_view::npos) {
    wrong("The first line has to be \"pxos-app: 1\".");
  } else if (std::stoi(std::string(format)) > kCardAppFormat) {
    wrong("This app needs a newer PxOS.");
    out.errorLine = 0;
  }
  CardFieldsReader fields(out.fields);
  bool ofFields = false;
  while (!text.empty()) {
    ++line;
    std::string what;
    const std::string_view l = trimmed(takeLine(text));
    if (l.empty() || l[0] == '#') continue;
    const size_t colon = l.find(':');
    const std::string_view key = trimmed(l.substr(0, colon));
    const std::string_view value = colon == std::string_view::npos ? std::string_view() : trimmed(l.substr(colon + 1));
    if (key == "name") {
      out.name = shortText(value);
    } else if (key == "category") {
      out.category = shortText(value);
    } else if (key == "preference") {
      CardAppPref p;
      const char* bad = parsePref(value, out.prefs, p);
      if (*bad) {
        wrong(bad);
      } else if (out.prefs.size() == kMaxCardAppPrefs) {
        wrong("An app has eight preferences at most.");
      } else {
        out.prefs.push_back(std::move(p));
      }
    } else if (fields.take(key, value, line, what)) {
      ofFields = true;
      if (!what.empty()) wrong(what);
    } else {
      wrong("PxOS does not know \"" + shortText(key) + "\". The app may need a newer one.");
    }
  }
  if (std::string what; ofFields && out.error.empty()) {
    line = fields.finish(what);
    if (!what.empty()) wrong(what);
  }
  return out;
}

IconText parseIconText(std::string_view text) {
  IconText out;
  const auto wrong = [&out](int line, const std::string& what) {
    out.icon.clear();
    out.error = what;
    out.errorLine = line;
    return out;
  };
  if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
  while (!text.empty() && std::strchr(" \t\r\n", text.back())) text.remove_suffix(1);
  out.icon.assign(kIconBytes, 0);
  int line = 0;
  while (!text.empty()) {
    const std::string_view l = trimmed(takeLine(text));
    ++line;
    if (l.find_first_not_of("#.") != l.npos) return wrong(line, "An icon has only # and . in it.");
    if (l.size() != static_cast<size_t>(kIconSize))
      return wrong(line, "This line is " + std::to_string(l.size()) + " long. An icon's lines are " +
                             std::to_string(kIconSize) + ".");
    for (int x = 0; line <= kIconSize && x < kIconSize; ++x) {
      const int bit = (line - 1) * kIconSize + x;
      if (l[static_cast<size_t>(x)] == '#') out.icon[static_cast<size_t>(bit / 8)] |= 0x80 >> bit % 8;
    }
  }
  if (line != kIconSize)
    return wrong(0, "It has " + std::to_string(line) + " lines. An icon has " + std::to_string(kIconSize) + ".");
  return out;
}

std::string cardAppsText(const std::vector<CardApp>& apps) {
  std::string out;
  for (const CardApp& a : apps) out += a.key + "\t" + a.name + "\t" + a.category + "\n";
  return out;
}

std::vector<CardApp> parseCardAppsText(std::string_view text) {
  std::vector<CardApp> out;
  while (!text.empty() && out.size() < static_cast<size_t>(kMaxCardApps)) {
    const std::string_view l = takeLine(text);
    const size_t a = l.find('\t'), b = a == l.npos ? a : l.find('\t', a + 1);
    if (b == l.npos || !validCardAppKey(l.substr(0, a))) continue;
    out.push_back({std::string(l.substr(0, a)), std::string(l.substr(a + 1, b - a - 1)), std::string(l.substr(b + 1))});
  }
  return out;
}

std::vector<uint8_t> cardIconsBytes(const std::vector<CardApp>& apps) {
  std::vector<uint8_t> out;
  for (const CardApp& a : apps) {
    if (a.icon.size() != kIconBytes) continue;
    if (out.empty()) out.assign(kIconsMagic.begin(), kIconsMagic.end());
    out.insert(out.end(), a.key.begin(), a.key.end());
    out.insert(out.end(), kIconKeyBytes - a.key.size(), 0);
    out.insert(out.end(), a.icon.begin(), a.icon.end());
  }
  return out;
}

void giveCardIcons(std::vector<CardApp>& apps, const std::vector<uint8_t>& bytes) {
  constexpr size_t kEach = kIconKeyBytes + kIconBytes;
  if (bytes.size() < kIconsMagic.size() || std::memcmp(bytes.data(), kIconsMagic.data(), kIconsMagic.size()) != 0)
    return;
  for (size_t at = kIconsMagic.size(); at + kEach <= bytes.size(); at += kEach) {
    const auto* p = reinterpret_cast<const char*>(&bytes[at]);
    const std::string_view key = std::string_view(p, kIconKeyBytes).substr(0, strnlen(p, kIconKeyBytes));
    for (CardApp& a : apps)
      if (a.key == key) a.icon.assign(&bytes[at] + kIconKeyBytes, &bytes[at] + kEach);
  }
}

bool cardAppFile(std::string_view name) {
  return name == kCardAppText || name == kCardAppScript || name == kCardAppIcon;
}

std::vector<std::string> CardAppSource::list() {
  std::vector<std::string> names, keys;
  {
    std::lock_guard<std::mutex> g(lock_);
    if (can()) d_.listFolder(kCardAppsFolder, names);  // a folder that is not there: none
  }
  for (std::string& n : names)
    if (validCardAppKey(n)) keys.push_back(std::move(n));
  std::sort(keys.begin(), keys.end());
  if (keys.size() > static_cast<size_t>(kMaxCardApps)) keys.resize(kMaxCardApps);
  return keys;
}

bool CardAppSource::look(const std::string& key, CardApp& out) {
  std::string text;
  {
    std::lock_guard<std::mutex> g(lock_);
    size_t bytes;
    if (readLocked(key, kCardAppText, text) == CardRead::Missing &&
        !d_.fileSize((folderOf(key) + "/" + kCardAppScript).c_str(), bytes))
      return false;
  }
  AppText t = parseAppText(text);
  out = {key, t.name.empty() ? capital(key) : std::move(t.name), std::move(t.category)};
  return true;
}

IconText CardAppSource::icon(const std::string& key) {
  std::string text;
  const CardRead r = read(key, kCardAppIcon, text);
  if (r == CardRead::Read) return parseIconText(text);
  IconText out;
  if (r == CardRead::TooLarge) out.error = "This file is larger than " + std::to_string(kMaxCardAppFile / 1024) + " KB.";
  return out;
}

CardRead CardAppSource::read(const std::string& key, std::string& text, std::string& script, const char*& file) {
  std::lock_guard<std::mutex> g(lock_);
  file = kCardAppText;
  CardRead r = readLocked(key, file, text);
  if (r == CardRead::Read) r = readLocked(key, file = kCardAppScript, script);
  if (r == CardRead::Missing && std::strcmp(file, kCardAppScript) == 0 && parseAppText(text).fields.any()) r = CardRead::Read;
  // A card pulled out says the same as a file that was never there.
  if (r == CardRead::Missing || r == CardRead::NoCard) readFailed();
  return r;
}

CardRead CardAppSource::read(const std::string& key, const char* file, std::string& out) {
  std::lock_guard<std::mutex> g(lock_);
  return readLocked(key, file, out);
}

CardRead CardAppSource::readLocked(const std::string& key, const char* file, std::string& out) {
  out.clear();
  if (!validCardAppKey(key)) return CardRead::Missing;
  if (!can()) return CardRead::NoCard;
  const std::string path = folderOf(key) + "/" + file;
  size_t bytes = 0;
  std::vector<uint8_t> data;
  if (!d_.fileSize(path.c_str(), bytes)) return CardRead::Missing;
  if (bytes > kMaxCardAppFile) return CardRead::TooLarge;
  if (!d_.readWhole(path.c_str(), data, kMaxCardAppFile)) return CardRead::NoCard;
  out.assign(data.begin(), data.end());
  return CardRead::Read;
}

bool CardAppSource::write(const std::string& key, const std::string& file, const std::string& text) {
  if (!validCardAppKey(key) || !cardAppFile(file)) return false;
  std::lock_guard<std::mutex> g(lock_);
  return can() && d_.makeFolder(storage::kCardFolder) && d_.makeFolder(kCardAppsFolder) &&
         d_.makeFolder(folderOf(key).c_str()) &&
         d_.writeFile((folderOf(key) + "/" + file).c_str(), reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

bool CardAppSource::remove(const std::string& key) {
  if (!validCardAppKey(key)) return false;
  std::lock_guard<std::mutex> g(lock_);
  if (!can()) return false;
  for (const char* file : {kCardAppText, kCardAppScript, kCardAppIcon}) d_.removeFile((folderOf(key) + "/" + file).c_str());
  return d_.removeFolder(folderOf(key).c_str());  // refused while it holds anything else
}

}  // namespace ui
