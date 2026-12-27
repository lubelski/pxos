#include "instapaper.h"

#include <algorithm>
#include <cstring>

#include "json.h"

namespace web {

std::string instapaperBookmarksUrl(int limit, int offset) {
  limit = std::clamp(limit, 1, 500);
  std::string url = "https://www.instapaper.com/api/2/bookmarks?limit=" + std::to_string(limit);
  if (offset > 0) url += "&offset=" + std::to_string(offset);
  return url;
}

std::string instapaperParseUrl(int64_t id) {
  return "https://www.instapaper.com/api/2/bookmarks/" + std::to_string(id) + "/parse";
}

// --- The token ------------------------------------------------------------------

TokenResult tokenOf(std::string_view text, std::string& token) {
  token.clear();
  if (text.size() >= 3 && std::memcmp(text.data(), "\xEF\xBB\xBF", 3) == 0) text.remove_prefix(3);
  auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  while (!text.empty() && blank(text.front())) text.remove_prefix(1);
  while (!text.empty() && blank(text.back())) text.remove_suffix(1);
  if (text.empty()) return TokenResult::Empty;
  if (text.size() > kTokenMaxBytes) return TokenResult::TooLong;
  for (char c : text)
    if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7F)
      return TokenResult::BadCharacter;
  token.assign(text.data(), text.size());
  return TokenResult::Saved;
}

const char* tokenResultWord(TokenResult r) {
  switch (r) {
    case TokenResult::Saved:
      return "saved";
    case TokenResult::Empty:
      return "empty";
    case TokenResult::TooLong:
      return "too_long";
    case TokenResult::BadCharacter:
      return "bad_character";
    case TokenResult::NotSaved:
      return "not_saved";
  }
  return "?";
}

const char* fileResultWord(FileResult r) {
  switch (r) {
    case FileResult::None:
      return "none";
    case FileResult::Taken:
      return "taken";
    case FileResult::TakenNotRemoved:
      return "taken_not_removed";
    case FileResult::Empty:
      return "empty";
    case FileResult::TooLong:
      return "too_long";
    case FileResult::BadCharacter:
      return "bad_character";
    case FileResult::TooLarge:
      return "too_large";
    case FileResult::Unreadable:
      return "unreadable";
    case FileResult::NotSaved:
      return "not_saved";
  }
  return "?";
}

void wipe(std::string& s) {
  // Through a volatile pointer, so the stores are not left out as dead.
  volatile char* p = s.data();
  for (size_t i = 0; i < s.size(); ++i) p[i] = '\0';
  s.clear();
}

void InstapaperAccount::load() {
  std::string t;
  set_ = store_.load(t) && !t.empty();
  wipe(t);
}

TokenResult InstapaperAccount::set(std::string_view text) {
  std::string token;
  TokenResult r = tokenOf(text, token);
  if (r == TokenResult::Saved) {
    if (store_.save(token)) {
      set_ = true;
    } else {
      r = TokenResult::NotSaved;
    }
  }
  wipe(token);
  return r;
}

void InstapaperAccount::clear() {
  store_.clear();
  set_ = false;
}

FileResult InstapaperAccount::takeFile(TokenFile& file) {
  std::string text;
  const TokenFile::Read read = file.read(text, kTokenFileMaxBytes);
  FileResult out = FileResult::None;
  switch (read) {
    case TokenFile::Read::Missing:
      out = FileResult::None;
      break;
    case TokenFile::Read::TooLarge:
      out = FileResult::TooLarge;
      break;
    case TokenFile::Read::Failed:
      out = FileResult::Unreadable;
      break;
    case TokenFile::Read::Ok:
      switch (set(text)) {
        case TokenResult::Saved:
          out = file.remove() ? FileResult::Taken : FileResult::TakenNotRemoved;
          break;
        case TokenResult::Empty:
          out = FileResult::Empty;
          break;
        case TokenResult::TooLong:
          out = FileResult::TooLong;
          break;
        case TokenResult::BadCharacter:
          out = FileResult::BadCharacter;
          break;
        case TokenResult::NotSaved:
          out = FileResult::NotSaved;
          break;
      }
      break;
  }
  wipe(text);
  return out;
}

std::string InstapaperAccount::token() {
  std::string t;
  if (!store_.load(t)) t.clear();
  return t;
}

// --- The answers ------------------------------------------------------------------

bool parseAccount(std::string_view text, Account& out) {
  json::Reader r(text);
  Account a;
  bool gotId = false;
  std::string_view key;
  if (!r.enterObject()) return false;
  while (r.member(key)) {
    if (key == "id" && r.readInt(a.id)) {
      gotId = true;
    } else if (key == "username" && r.readString(a.username, kFieldMaxBytes)) {
    } else if (key == "premium" && r.readBool(a.premium)) {
    } else if (!r.skip()) {
      return false;
    }
  }
  if (!r.ok() || !gotId) return false;
  out = std::move(a);
  return true;
}

namespace {

// One bookmark's object, the reader at its '{'.
bool readBookmark(json::Reader& r, Bookmark& b) {
  std::string_view key;
  if (!r.enterObject()) {
    r.skip();  // not an object: passed over
    return false;
  }
  while (r.member(key)) {
    if (key == "id" && r.readInt(b.id)) {
    } else if (key == "url" && r.readString(b.url, kFieldMaxBytes)) {
    } else if (key == "title" && r.readString(b.title, kFieldMaxBytes)) {
    } else if (key == "liked" && r.readBool(b.liked)) {
    } else if (key == "archived" && r.readBool(b.archived)) {
    } else if (key == "time" && r.readInt(b.time)) {
    } else if (key == "progress" && r.enterObject()) {
      std::string_view k;
      while (r.member(k)) {
        if (k == "percentage" && r.readNumber(b.progress)) {
        } else if (k == "timestamp" && r.readInt(b.progressTime)) {
        } else if (!r.skip()) {
          return false;
        }
      }
    } else if (!r.skip()) {
      return false;
    }
  }
  return r.ok();
}

}  // namespace

bool parseBookmarks(std::string_view text, BookmarkPage& out, size_t maxBookmarks) {
  json::Reader r(text);
  BookmarkPage page;
  bool gotList = false;
  std::string_view key;
  if (!r.enterObject()) return false;
  while (r.member(key)) {
    if (key == "total" && r.readInt(page.total)) {
    } else if (key == "bookmarks" && r.enterArray()) {
      gotList = true;
      while (r.element()) {
        if (page.bookmarks.size() >= maxBookmarks) {
          if (!r.skip()) return false;
          continue;
        }
        Bookmark b;
        if (!readBookmark(r, b)) {
          if (!r.ok()) return false;
          continue;  // not an object: passed over
        }
        page.bookmarks.push_back(std::move(b));
      }
    } else if (!r.skip()) {
      return false;
    }
  }
  if (!r.ok() || !gotList) return false;
  out = std::move(page);
  return true;
}

bool parseArticleInPlace(char* text, size_t len, Article& out) {
  json::Reader r(text, len);
  Article a;
  std::string_view key;
  if (!r.enterObject()) return false;
  while (r.member(key)) {
    if (key == "metadata" && r.enterObject()) {
      std::string_view k;
      while (r.member(k)) {
        if (k == "title" && r.readString(a.title, kFieldMaxBytes)) {
        } else if (k == "author" && r.enterObject()) {
          std::string_view ak;
          while (r.member(ak)) {
            if (ak == "name" && r.readString(a.author, kFieldMaxBytes)) {
            } else if (!r.skip()) {
              return false;
            }
          }
        } else if (!r.skip()) {
          return false;
        }
      }
    } else if (key == "content" && r.enterObject()) {
      std::string_view k;
      while (r.member(k)) {
        char* body = nullptr;
        size_t bytes = 0;
        if (k == "body" && r.readStringInPlace(body, bytes)) {
          a.hasBody = true;
          a.bodyAt = static_cast<size_t>(body - text);
          a.bodyBytes = bytes;
        } else if (k == "words" && r.readInt(a.words)) {
        } else if (k == "paywalled" && r.readBool(a.paywalled)) {
        } else if (k == "direction" && r.readString(a.direction, 16)) {
        } else if (!r.skip()) {
          return false;
        }
      }
    } else if (!r.skip()) {
      return false;
    }
  }
  if (!r.ok()) return false;
  out = std::move(a);
  return true;
}

Check checkOf(bool ok, std::string_view reason, int status, std::string_view body, Account& account) {
  if (status == 401) return Check::NotAccepted;
  if (status == 403) return Check::Refused;
  if (status == 429) return Check::RateLimited;
  if (!ok || reason != "none") return Check::Failed;
  if (status < 200 || status > 299) return Check::Failed;
  return parseAccount(body, account) ? Check::Accepted : Check::Unreadable;
}

const char* checkWord(Check c) {
  switch (c) {
    case Check::Accepted:
      return "accepted";
    case Check::NotAccepted:
      return "not_accepted";
    case Check::Refused:
      return "refused";
    case Check::RateLimited:
      return "rate_limited";
    case Check::Unreadable:
      return "unreadable";
    case Check::Failed:
      return "failed";
  }
  return "?";
}

}  // namespace web
