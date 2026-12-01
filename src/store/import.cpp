#include "import.h"

#include <algorithm>
#include <cstring>

namespace store {

namespace {

// Windows-1252's 0x80 to 0x9F; 0 where it has none (read as Latin-1).
constexpr uint16_t kCp1252[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                  0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
                                  0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                  0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

void putUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | cp >> 6);
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | cp >> 12);
    out += static_cast<char>(0x80 | (cp >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | cp >> 18);
    out += static_cast<char>(0x80 | (cp >> 12 & 0x3F));
    out += static_cast<char>(0x80 | (cp >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

bool validUtf8(const uint8_t* p, size_t n) {
  for (size_t i = 0; i < n;) {
    const uint8_t c = p[i];
    size_t len;
    uint32_t cp, min;
    if (c < 0x80) {
      ++i;
      continue;
    } else if ((c & 0xE0) == 0xC0) {
      len = 2, cp = c & 0x1F, min = 0x80;
    } else if ((c & 0xF0) == 0xE0) {
      len = 3, cp = c & 0x0F, min = 0x800;
    } else if ((c & 0xF8) == 0xF0) {
      len = 4, cp = c & 0x07, min = 0x10000;
    } else {
      return false;
    }
    if (i + len > n) return false;
    for (size_t k = 1; k < len; ++k) {
      if ((p[i + k] & 0xC0) != 0x80) return false;
      cp = cp << 6 | (p[i + k] & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    i += len;
  }
  return true;
}

bool fromUtf16(const uint8_t* p, size_t n, bool little, std::string& out) {
  if (n % 2) return false;
  for (size_t i = 0; i < n; i += 2) {
    uint32_t u = little ? (p[i] | p[i + 1] << 8) : (p[i] << 8 | p[i + 1]);
    if (u >= 0xD800 && u <= 0xDBFF) {
      if (i + 3 >= n) return false;
      const uint32_t lo = little ? (p[i + 2] | p[i + 3] << 8) : (p[i + 2] << 8 | p[i + 3]);
      if (lo < 0xDC00 || lo > 0xDFFF) return false;
      u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
      i += 2;
    } else if (u >= 0xDC00 && u <= 0xDFFF) {
      return false;
    }
    putUtf8(out, u);
  }
  return true;
}

bool endsWithTxt(const std::string& name) {
  if (name.size() < 5) return false;
  std::string ext = name.substr(name.size() - 4);
  for (char& c : ext)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return ext == ".txt";
}

// "<8 hex>.tmp": a card copy's temp file.
bool ourTemp(const std::string& name) {
  uint32_t id;
  return name.size() == 12 && name.compare(8, 4, ".tmp") == 0 && parseId(name.c_str(), 8, id);
}

}  // namespace

const char* skipName(Skip s) {
  static const char* const k[] = {"not_txt",   "too_large", "not_text", "unreadable",
                                  "damaged_header", "bad_field", "duplicate", "empty"};
  return k[static_cast<int>(s)];
}

const char* skipWords(Skip s) {
  static const char* const k[] = {"not a .txt file", "too large", "not text", "unreadable",
                                  "damaged header",  "bad header line", "duplicate", "empty"};
  return k[static_cast<int>(s)];
}

std::string_view trimEnd(std::string_view s) {
  while (!s.empty() && s.back() == '\n') s.remove_suffix(1);
  return s;
}

bool normaliseText(const uint8_t* p, size_t n, std::string& out) {
  out.clear();
  std::string text;
  if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) {
    p += 3;
    n -= 3;
  }
  if (n >= 2 && ((p[0] == 0xFF && p[1] == 0xFE) || (p[0] == 0xFE && p[1] == 0xFF))) {
    if (!fromUtf16(p + 2, n - 2, p[0] == 0xFF, text)) return false;
  } else if (validUtf8(p, n)) {
    text.assign(reinterpret_cast<const char*>(p), n);
  } else {
    text.reserve(n + n / 4);
    for (size_t i = 0; i < n; ++i) {
      const uint8_t c = p[i];
      if (c >= 0x80 && c < 0xA0 && kCp1252[c - 0x80]) {
        putUtf8(text, kCp1252[c - 0x80]);
      } else {
        putUtf8(text, c);
      }
    }
  }
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c == '\r') {
      out += '\n';
      if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
      continue;
    }
    const auto u = static_cast<uint8_t>(c);
    if ((u < 0x20 && c != '\n' && c != '\t') || u == 0x7F) return false;
    out += c;
  }
  return true;
}

int ImportPlan::skippedBy(Skip s) const {
  int n = 0;
  for (const auto& k : skipped) n += k.second == s ? 1 : 0;
  return n;
}

ImportPlan planImport(const Collection& c, const AppRules& rules, const std::vector<ScannedFile>& files) {
  ImportPlan plan;
  plan.app = c.name();
  std::vector<const ScannedFile*> order;
  for (const ScannedFile& f : files) order.push_back(&f);
  std::sort(order.begin(), order.end(), [](const ScannedFile* a, const ScannedFile* b) { return a->name < b->name; });
  const auto skip = [&](const std::string& name, Skip why) { plan.skipped.push_back({name, why}); };
  const auto make = [&](uint32_t id, const Fields& fields, std::string_view body) {
    Incoming in;
    in.id = id;
    in.v = rules.v;
    in.fields = fields;
    in.body = Text(body);
    if (rules.title) in.title = Text(rules.title(body));
    // In the stored form as far as can be now (a category's name its
    // number); a name not known yet is resolved when the import is run.
    if (c.cardForm()) c.cardForm()->fromCard(in.fields);
    if (rules.normalise) rules.normalise(in);
    return in;
  };
  for (const ScannedFile* f : order) {
    const std::string& name = f->name;
    if (name.empty() || name[0] == '.' || ourTemp(name)) continue;
    if (!endsWithTxt(name)) {
      skip(name, Skip::NotTxt);
      continue;
    }
    if (f->status == ScannedFile::Status::TooLarge) {
      skip(name, Skip::TooLarge);
      continue;
    }
    if (f->status == ScannedFile::Status::Unreadable) {
      skip(name, Skip::Unreadable);
      continue;
    }
    std::string text;
    if (!normaliseText(f->bytes.data(), f->bytes.size(), text)) {
      skip(name, Skip::NotText);
      continue;
    }
    const auto* bytes = reinterpret_cast<const uint8_t*>(text.data());
    const CardHeader h = parseCardFile(bytes, text.size());
    ImportItem item;
    item.file = name;
    if (h.ours) {
      CardRecord r;
      if (!parseCardRecord(bytes, text.size(), r)) {
        skip(name, Skip::BadField);
        continue;
      }
      const std::string_view body = trimEnd(r.body);
      const int i = c.indexOf(r.id);
      if (i >= 0) {
        if (r.contentHash == r.hash) continue;  // a copy, as written
        const Record& now = c.at(i);
        if (body == trimEnd(now.body) && r.fields == c.cardFields(now)) continue;  // says what the store holds
        item.added = false;
      } else if (c.knows(r.id)) {
        // Deleted here. Changed on the computer since: brought back.
        if (r.contentHash == r.hash) continue;
        item.added = true;
      } else {
        item.added = true;
      }
      if (body.size() > rules.maxBody) {
        skip(name, Skip::TooLarge);
        continue;
      }
      item.rec = make(r.id, r.fields, body);
    } else if (h.idLine) {
      skip(name, Skip::DamagedHeader);
      continue;
    } else {
      const std::string_view body = trimEnd(text);
      if (body.empty()) {
        skip(name, Skip::Empty);
        continue;
      }
      if (body.size() > rules.maxBody) {
        skip(name, Skip::TooLarge);
        continue;
      }
      item.added = true;
      item.rec = make(0, Fields(), body);
    }
    // Two files for one id: the one named for it wins.
    if (item.rec.id != 0) {
      auto dup = std::find_if(plan.items.begin(), plan.items.end(),
                              [&](const ImportItem& o) { return o.rec.id == item.rec.id; });
      if (dup != plan.items.end()) {
        if (name == cardName(item.rec.id)) {
          skip(dup->file, Skip::Duplicate);
          *dup = std::move(item);
        } else {
          skip(name, Skip::Duplicate);
        }
        continue;
      }
    }
    plan.items.push_back(std::move(item));
  }
  for (const ImportItem& it : plan.items) (it.added ? plan.added : plan.changed)++;
  return plan;
}

}  // namespace store
