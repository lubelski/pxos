// The Browser's lists (docs/browser.md): Recent, every page opened, the
// newest first, the oldest falling out past kRecentCap; Saved, the pages
// kept until they are removed; and Bookmarks, addresses. Each is a small
// text file in /pxos/web/ beside the pages: "recent.list", "saved.list"
// and "bookmarks.list" (a name webFileName() never gives, since a page's
// ends in .html, .txt or .bin). Pure C++.
//
// A list's text: a first line "pxos-web-list 1", then an entry a line, its
// fields split by tabs: the page's file name (empty for a bookmark), where
// reading stopped (a byte offset in the page's text), the address, and
// the title. A line that does not read is passed over.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace web {

constexpr const char* kRecentList = "recent.list";
constexpr const char* kSavedList = "saved.list";
constexpr const char* kBookmarksList = "bookmarks.list";
// Instapaper's unread articles (docs/instapaper.md), as last fetched: each
// entry's name is its article's page, which is on the card only once read.
constexpr const char* kInstapaperList = "instapaper.list";
constexpr const char* kListSuffix = ".list";

// The most pages Recent keeps. Past it the oldest falls out, and its file
// goes from the card unless Saved holds it.
constexpr size_t kRecentCap = 50;
// The most entries Saved or Bookmarks hold.
constexpr size_t kListMax = 500;

struct ListEntry {
  std::string name;   // the page's file in /pxos/web/; empty for a bookmark
  uint32_t place = 0;  // where reading stopped
  std::string url;
  std::string title;
};

std::string listText(const std::vector<ListEntry>& entries);
// False for text that is not a list; `out` holds the entries that read.
bool parseList(std::string_view text, std::vector<ListEntry>& out);

// Where the entry for page `name` is (or, for a bookmark, address `url`),
// -1 for none.
int findPage(const std::vector<ListEntry>& list, const std::string& name);
int findUrl(const std::vector<ListEntry>& list, std::string_view url);

// `e` put at the head of `list`, any entry for the same page (or address)
// taken out first, so that one page is in a list once. Entries past `cap`
// fall out of the end into `dropped`.
void putFirst(std::vector<ListEntry>& list, const ListEntry& e, size_t cap, std::vector<ListEntry>* dropped = nullptr);

// What a list row shows: the title, else the address without its scheme.
std::string entryLabel(const ListEntry& e);

}  // namespace web
