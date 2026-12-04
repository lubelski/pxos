#include "app_prefs.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "records.h"
#include "settings.h"

namespace ui {

namespace {

constexpr uint8_t kMagic[4] = {'X', '4', 'A', 'P'};

size_t valueBytes(const AppPref& p) { return isNumber(p) ? 4 : 1; }

}  // namespace

std::string appPrefsKey(const AppPrefsSpec& spec) {
  return std::string(spec.kind == AppPrefsKind::Saved ? "ap-" : "as-") + spec.app;
}

const char* appPrefsLoadName(AppPrefsLoad l) {
  switch (l) {
    case AppPrefsLoad::Loaded:
      return "loaded";
    case AppPrefsLoad::None:
      return "none";
    case AppPrefsLoad::Damaged:
      return "damaged";
    case AppPrefsLoad::OldVersion:
      return "version";
  }
  return "?";
}

AppPrefs::AppPrefs(const AppPrefsSpec* const* specs, int count) {
  for (int i = 0; i < count; ++i) {
    specs_.push_back(specs[i]);
    values_.emplace_back(specs[i]->count, 0);
    setDefaults(i);
  }
}

int AppPrefs::find(const char* name, AppPrefsKind kind) const {
  for (size_t i = 0; i < specs_.size(); ++i)
    if (specs_[i]->kind == kind && std::strcmp(specs_[i]->app, name) == 0) return static_cast<int>(i);
  return -1;
}

bool AppPrefs::set(int app, int pref, uint32_t value) {
  const AppPref& p = spec(app).prefs[pref];
  if (!isNumber(p) && value >= p.count) return false;
  uint32_t& v = values_[static_cast<size_t>(app)][static_cast<size_t>(pref)];
  if (v == value) return false;
  v = value;
  return true;
}

void AppPrefs::setDefaults(int app) {
  const AppPrefsSpec& s = spec(app);
  for (int i = 0; i < s.count; ++i) values_[static_cast<size_t>(app)][static_cast<size_t>(i)] = s.prefs[i].initial;
}

void AppPrefs::encode(int app, std::vector<uint8_t>& out) const {
  const AppPrefsSpec& s = spec(app);
  out.assign(kMagic, kMagic + 4);
  out.push_back(s.version);
  out.push_back(s.count);
  for (int i = 0; i < s.count; ++i) {
    if (isNumber(s.prefs[i])) {
      putU32(out, get(app, i));
    } else {
      out.push_back(static_cast<uint8_t>(get(app, i)));
    }
  }
  putU32(out, crc32(out.data(), out.size()));
}

AppPrefsLoad AppPrefs::decode(int app, const uint8_t* in, size_t len) {
  setDefaults(app);
  if (len == 0) return AppPrefsLoad::None;
  if (len < kAppPrefsHeaderBytes + 4 || std::memcmp(in, kMagic, 4) != 0 || getU32(in + len - 4) != crc32(in, len - 4))
    return AppPrefsLoad::Damaged;
  const AppPrefsSpec& s = spec(app);
  const bool older = in[4] < s.version && s.upgrade != nullptr;
  if (in[4] != s.version && !older) return AppPrefsLoad::OldVersion;
  // The values this spec knows must all be there; values past its end (a
  // later build's) are left; ones the record lacks stay at their
  // defaults.
  const size_t n = std::min<size_t>(in[5], s.count);
  size_t need = kAppPrefsHeaderBytes + 4;
  for (size_t i = 0; i < n; ++i) need += valueBytes(s.prefs[i]);
  if (len < need) {
    setDefaults(app);
    return AppPrefsLoad::Damaged;
  }
  const uint8_t* p = in + kAppPrefsHeaderBytes;
  uint32_t values[kMaxAppPrefs];
  for (int i = 0; i < s.count; ++i) values[i] = s.prefs[i].initial;
  for (size_t i = 0; i < n; ++i) {
    values[i] = isNumber(s.prefs[i]) ? getU32(p) : *p;
    p += valueBytes(s.prefs[i]);
  }
  if (older && !s.upgrade(in[4], values, s.count)) return AppPrefsLoad::OldVersion;
  // A choice out of range keeps its default.
  for (size_t i = 0; i < n; ++i) set(app, static_cast<int>(i), values[i]);
  return AppPrefsLoad::Loaded;
}

std::string appPrefsText(const AppPrefs& p) {
  std::string out;
  for (int a = 0; a < p.apps(); ++a) {
    const AppPrefsSpec& s = p.spec(a);
    if (s.kind != AppPrefsKind::Saved) continue;
    for (int i = 0; i < s.count; ++i) {
      if (s.prefs[i].retired) continue;
      out += s.app;
      out += '-';
      out += s.prefs[i].key;
      out += ": ";
      if (isNumber(s.prefs[i])) {
        out += std::to_string(p.get(a, i));
      } else {
        out += s.prefs[i].choices[p.get(a, i)];
      }
      out += '\n';
    }
  }
  return out;
}

bool applyAppPrefsText(const char* text, size_t n, AppPrefs& p) {
  const std::string_view t(text, n);
  const size_t first = t.find('\n');
  if (!settingsFirstLine(t.substr(0, first))) return false;
  AppPrefs out = p;
  size_t pos = first == std::string_view::npos ? t.size() : first + 1;
  while (pos < t.size()) {
    size_t end = t.find('\n', pos);
    if (end == std::string_view::npos) end = t.size();
    std::string_view l = t.substr(pos, end - pos);
    pos = end + 1;
    if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
    const size_t colon = l.find(": ");
    if (colon == std::string_view::npos) continue;
    const std::string_view key = l.substr(0, colon), value = l.substr(colon + 2);
    for (int a = 0; a < out.apps(); ++a) {
      const AppPrefsSpec& s = out.spec(a);
      if (s.kind != AppPrefsKind::Saved) continue;
      const size_t an = std::strlen(s.app);
      if (key.size() <= an + 1 || key.substr(0, an) != s.app || key[an] != '-') continue;
      const std::string_view k = key.substr(an + 1);
      for (int i = 0; i < s.count; ++i) {
        const AppPref& pref = s.prefs[i];
        if (k != pref.key || pref.retired) continue;
        if (isNumber(pref)) {
          // Decimal digits only, up to 2^32 - 1.
          uint64_t v = 0;
          bool ok = !value.empty() && value.size() <= 10;
          for (char c : value) {
            ok = ok && c >= '0' && c <= '9';
            v = v * 10 + static_cast<uint64_t>(c - '0');
          }
          if (ok && v <= 0xFFFFFFFFull) out.set(a, i, static_cast<uint32_t>(v));
          continue;
        }
        for (int c = 0; c < pref.count; ++c)
          if (value == pref.choices[c]) out.set(a, i, static_cast<uint32_t>(c));
        for (int c = 0; c < pref.aliasCount; ++c)
          if (value == pref.aliases[c].word) out.set(a, i, pref.aliases[c].choice);
      }
    }
  }
  p = out;
  return true;
}

}  // namespace ui
