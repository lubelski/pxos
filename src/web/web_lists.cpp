#include "web_lists.h"

#include <cstdlib>

namespace web {

namespace {

constexpr const char* kListHeader = "pxos-web-list 1";

// A field on one line, with no tab in it: tabs and line ends as spaces.
std::string field(const std::string& v) {
  std::string out = v;
  for (char& c : out)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return out;
}

bool same(const ListEntry& a, const ListEntry& b) {
  return !a.name.empty() || !b.name.empty() ? a.name == b.name : a.url == b.url;
}

}  // namespace

std::string listText(const std::vector<ListEntry>& entries) {
  std::string out = kListHeader;
  out += '\n';
  for (const ListEntry& e : entries) {
    out += field(e.name);
    out += '\t';
    out += std::to_string(e.place);
    out += '\t';
    out += field(e.url);
    out += '\t';
    out += field(e.title);
    out += '\n';
  }
  return out;
}

bool parseList(std::string_view text, std::vector<ListEntry>& out) {
  out.clear();
  size_t at = 0;
  bool first = true;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (first) {
      if (line != kListHeader) return false;
      first = false;
      continue;
    }
    std::string_view parts[4];
    int n = 0;
    while (n < 3) {
      const size_t tab = line.find('\t');
      if (tab == std::string_view::npos) break;
      parts[n++] = line.substr(0, tab);
      line.remove_prefix(tab + 1);
    }
    if (n < 3) continue;
    parts[3] = line;
    ListEntry e;
    e.name = parts[0];
    e.place = static_cast<uint32_t>(std::strtoul(std::string(parts[1]).c_str(), nullptr, 10));
    e.url = parts[2];
    e.title = parts[3];
    if (e.name.empty() && e.url.empty()) continue;
    out.push_back(std::move(e));
  }
  return !first;
}

int findPage(const std::vector<ListEntry>& list, const std::string& name) {
  for (size_t i = 0; i < list.size(); ++i)
    if (list[i].name == name) return static_cast<int>(i);
  return -1;
}

int findUrl(const std::vector<ListEntry>& list, std::string_view url) {
  for (size_t i = 0; i < list.size(); ++i)
    if (list[i].url == url) return static_cast<int>(i);
  return -1;
}

void putFirst(std::vector<ListEntry>& list, const ListEntry& e, size_t cap, std::vector<ListEntry>* dropped) {
  for (size_t i = 0; i < list.size();) {
    if (same(list[i], e)) {
      list.erase(list.begin() + static_cast<long>(i));
    } else {
      ++i;
    }
  }
  list.insert(list.begin(), e);
  while (list.size() > cap) {
    if (dropped) dropped->push_back(std::move(list.back()));
    list.pop_back();
  }
}

std::string entryLabel(const ListEntry& e) {
  if (!e.title.empty()) return e.title;
  std::string_view u = e.url;
  for (const char* scheme : {"https://", "http://"})
    if (u.substr(0, std::char_traits<char>::length(scheme)) == scheme) u.remove_prefix(std::char_traits<char>::length(scheme));
  if (!u.empty() && u.back() == '/') u.remove_suffix(1);
  return u.empty() ? e.name : std::string(u);
}

}  // namespace web
