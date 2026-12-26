// The web pages kept on the card (docs/web.md): each fetched page's file in
// /pxos/web/, as `web fetch` writes it, and beside it a small sidecar,
// "<file>.meta", with what the page's file does not say: the URL asked
// for, the one it came from after redirects (what its links are read
// against), its Content-Type (its charset), its title and its size. The
// Reader opens a page through this; a later list of kept pages reads the
// sidecars. Pure C++.
//
// The card has one user at a time: every call takes the card's lock, and a
// page is read a piece at a time, the lock let go between pieces, so the
// card copy's worker waits at most for one piece.
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "../storage/card.h"
#include "../store/memory.h"

namespace web {

constexpr const char* kPagesFolder = "/pxos/web";  // net::kWebFolder
constexpr const char* kMetaSuffix = ".meta";

// What a sidecar holds. Text, a "key: value" line each, after a first line
// "pxos-web-page 1"; a key it does not know is passed over, so later
// fields can be added.
struct PageMeta {
  std::string url;          // as asked for
  std::string finalUrl;     // after redirects
  std::string contentType;  // as sent, charset and all
  std::string title;        // <title>, decoded; may be empty
  uint64_t bytes = 0;       // the page's file
};
std::string metaText(const PageMeta& m);
// False for text that is not a sidecar.
bool parseMeta(std::string_view text, PageMeta& out);
// The sidecar's name for page file `name`.
inline std::string metaName(const std::string& name) { return name + kMetaSuffix; }
// True for a page's file name: not a sidecar, not a write in progress
// (".tmp"), not one of the Browser's lists (".list", web_lists.h), not
// hidden (".*"), and no folder in it.
bool isPageName(const std::string& name);
// True for one of the Browser's list files: "*.list", no folder in it.
bool isListName(const std::string& name);

struct PageFile {
  std::string name;
  uint64_t size = 0;
};

// What the Reader asks of the card for pages. The firmware's (and the
// simulator's) is CardPages; the host tests use it over a model card.
class Pages {
 public:
  virtual ~Pages() = default;
  virtual bool ready() const = 0;
  // The pages, A to Z by name. False when the card is not ready or the
  // folder does not read; no folder is no pages.
  virtual bool list(std::vector<PageFile>& out) = 0;
  // A page's size; false when it is not there.
  virtual bool size(const std::string& name, uint64_t& bytes) = 0;
  // Page `name`, whole, into `out`: "none", or why not: "no_card",
  // "missing", "too_large" (past `max`), "no_memory", "read".
  virtual const char* read(const std::string& name, store::Text& out, size_t max) = 0;
  // Its sidecar; false when it has none, or it does not read.
  virtual bool readMeta(const std::string& name, PageMeta& out) = 0;
  // The Browser's lists (web_lists.h): list `file` ("recent.list"), whole.
  // False when the card is not ready or it does not read; `there` says
  // whether it was there at all (none yet is an empty list).
  virtual bool readList(const char* file, std::string& out, bool& there) = 0;
  // Writes it whole, as a temporary file renamed over the old, so a write
  // cut short leaves the old list. False when it did not write.
  virtual bool writeList(const char* file, const std::string& text) = 0;
  // Page `name` and its sidecar gone from the card. False when the card is
  // not ready or the page is still there.
  virtual bool remove(const std::string& name) = 0;
  virtual uint32_t nowMs() const { return 0; }
};

class CardPages : public Pages {
 public:
  CardPages(storage::CardDriver& driver, std::mutex& lock, std::function<bool()> ready)
      : d_(driver), lock_(lock), ready_(std::move(ready)) {}
  bool ready() const override { return ready_(); }
  bool list(std::vector<PageFile>& out) override;
  bool size(const std::string& name, uint64_t& bytes) override;
  const char* read(const std::string& name, store::Text& out, size_t max) override;
  bool readMeta(const std::string& name, PageMeta& out) override;
  bool readList(const char* file, std::string& out, bool& there) override;
  bool writeList(const char* file, const std::string& text) override;
  bool remove(const std::string& name) override;
  uint32_t nowMs() const override { return d_.nowMs(); }

 private:
  storage::CardDriver& d_;
  std::mutex& lock_;
  std::function<bool()> ready_;
};

}  // namespace web
