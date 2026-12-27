// Instapaper, read straight from its API v2 (docs/instapaper.md): the
// account's access token, the one place it is kept and the one way in for
// every route, and the API's answers read (json.h). Pure C++: where the
// token is kept and the card's file come in as interfaces, so the host
// tests run it all in memory.
//
// The token is a secret. It is never logged, never shown once entered,
// never in the settings record, a snapshot, a backup or the card's copy of
// anything, and goes only into one request's Authorization header, over
// TLS, to Instapaper's host (net/web_fetch.h, WebFetchOptions::bearer).
//
// Every route in writes through InstapaperAccount::set():
//   - typed in Browser > Options > Instapaper… (app_instapaper.cpp);
//   - a file on the card, kTokenFile, taken by takeFile() at boot and when
//     that dialog opens, and removed once the token is kept;
//   - later, from a desktop over sync, which does not carry settings yet:
//     such a route calls set() and nothing else.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "../net/web_fetch.h"
#include "web_lists.h"

namespace web {

constexpr const char* kInstapaperHost = "www.instapaper.com";
// The account the token belongs to: 200 with the user, 401 for a token
// that is missing, unknown or revoked (Instapaper's Account reference).
constexpr const char* kInstapaperMeUrl = "https://www.instapaper.com/api/2/me";
// A page of the account's bookmarks, newest first: `limit` 1 to 500.
std::string instapaperBookmarksUrl(int limit, int offset);
// One bookmark's text, parsed by Instapaper: 400 when it has none.
std::string instapaperParseUrl(int64_t id);
// The most bookmarks the Browser's Instapaper list asks for (the API takes
// up to 500): the unread section, its default, newest first.
constexpr int kInstapaperListLimit = 50;

// The card's file a computer leaves the token in (through Drive mode).
constexpr const char* kTokenFile = "/pxos/instapaper-token.txt";
// The most a token may be, and the most of the file read: a file larger
// than kTokenFileMaxBytes is not a token saved as text.
constexpr size_t kTokenMaxBytes = 256;
constexpr size_t kTokenFileMaxBytes = 4096;

enum class TokenResult : uint8_t { Saved, Empty, TooLong, BadCharacter, NotSaved };
// The token in `text`: a UTF-8 byte order mark and white space (spaces,
// tabs, line ends) at its ends dropped. Refused when nothing is left, when
// longer than kTokenMaxBytes, or for any byte but printable ASCII other
// than space (what a header can carry). Saved means it reads.
TokenResult tokenOf(std::string_view text, std::string& token);
// For the log: "saved", "empty", "too_long", "bad_character", "not_saved".
const char* tokenResultWord(TokenResult r);

// Where the token is kept: NVS on the device, memory in the tests.
class TokenStore {
 public:
  virtual ~TokenStore() = default;
  // False when none is kept.
  virtual bool load(std::string& token) = 0;
  virtual bool save(std::string_view token) = 0;
  virtual void clear() = 0;
};

// The card's kTokenFile: the device's card driver, a map in the tests.
class TokenFile {
 public:
  virtual ~TokenFile() = default;
  enum class Read : uint8_t { Ok, Missing, TooLarge, Failed };
  // The whole file, when it is at most `max` bytes.
  virtual Read read(std::string& text, size_t max) = 0;
  virtual bool remove() = 0;
};

// How a look for the card's file went.
enum class FileResult : uint8_t {
  None,             // no file (or no card)
  Taken,            // kept, and the file removed
  TakenNotRemoved,  // kept, but the file is still on the card
  Empty, TooLong, BadCharacter,  // not a token: nothing kept, the file left
  TooLarge,         // past kTokenFileMaxBytes: not read
  Unreadable,       // there, but it did not read
  NotSaved,         // a token, but the store did not keep it: the file left
};
// For the log: "none", "taken", "taken_not_removed", "empty", "too_long",
// "bad_character", "too_large", "unreadable", "not_saved".
const char* fileResultWord(FileResult r);

// Overwrites a string's bytes before it is let go (a token's copies).
void wipe(std::string& s);

class InstapaperAccount {
 public:
  explicit InstapaperAccount(TokenStore& store) : store_(store) {}
  // Reads whether one is kept. Once, at boot.
  void load();
  bool isSet() const { return set_; }
  // The one way in: `text` read as tokenOf() reads it and kept, in place
  // of any other. Anything but Saved leaves what was kept as it was.
  TokenResult set(std::string_view text);
  void clear();
  // Looks for the card's file: a token in it goes through set(), and the
  // file is removed only once the token is kept. Anything else leaves both
  // the store and the file as they were.
  FileResult takeFile(TokenFile& file);
  // The token, for one request's header; empty when none. wipe() it after.
  std::string token();

 private:
  TokenStore& store_;
  bool set_ = false;
};

// --- The API's answers ------------------------------------------------------------

// GET /api/2/me.
struct Account {
  int64_t id = 0;
  std::string username;  // usually an email address: shown, never logged
  bool premium = false;
};
bool parseAccount(std::string_view json, Account& out);

// GET /api/2/bookmarks.
struct Bookmark {
  int64_t id = 0;
  std::string url, title;
  double progress = 0;  // 0 to 1
  int64_t progressTime = 0;
  bool liked = false, archived = false;
  int64_t time = 0;  // saved, in Unix seconds
};
struct BookmarkPage {
  std::vector<Bookmark> bookmarks;
  int64_t total = 0;
};
// Titles and URLs are cut at kFieldMaxBytes; past `maxBookmarks` the rest
// are skipped.
constexpr size_t kFieldMaxBytes = 1024;
bool parseBookmarks(std::string_view json, BookmarkPage& out, size_t maxBookmarks = 500);

// GET /api/2/bookmarks/{id}/parse. The body's HTML is decoded in place in
// the buffer given (json.h, readStringInPlace), so an article of hundreds
// of KB is not copied: it is json[bodyAt, bodyAt + bodyBytes) afterwards,
// ready for the page pipeline (html_page.h) or the card.
struct Article {
  std::string title, author, direction;
  int64_t words = 0;
  bool paywalled = false;
  bool hasBody = false;
  size_t bodyAt = 0, bodyBytes = 0;
};
bool parseArticleInPlace(char* json, size_t len, Article& out);

// How a check of the token went: GET /api/2/me's answer.
enum class Check : uint8_t {
  Accepted,     // 200, and the account read
  NotAccepted,  // 401: missing, unknown or revoked
  Refused,      // 403: the app not approved or suspended
  RateLimited,  // 429
  Unreadable,   // 200, but not the account
  Failed,       // no answer: the fetch's reason says why (net/web_fetch.h), or another status
};
// From a fetch's end: `ok` and `reason` as WebService says, `status` the
// last response's, `body` what it held (the account, when 200).
Check checkOf(bool ok, std::string_view reason, int status, std::string_view body, Account& account);
// For the log: "accepted", "not_accepted", "refused", "rate_limited",
// "unreadable", "failed".
const char* checkWord(Check c);

// --- The Browser's Instapaper list and its articles (docs/instapaper.md) ----------

// An article's page in /pxos/web/: "instapaper_<id>.html". The underscore
// is a character net::webFileName() never writes, so no fetched page's
// name is ever one of these.
std::string instapaperPageName(int64_t id);
// The bookmark's id from such a name; false for any other name.
bool instapaperIdOf(std::string_view name, int64_t& id);

// The list's entries (web_lists.h) from a page of bookmarks: newest first by
// the time each was saved, at most `limit`, each named for its article's
// page (instapaperPageName()), whether or not that is on the card yet, with
// the bookmark's own address and title. A bookmark with no id is passed
// over.
void instapaperEntries(const BookmarkPage& page, size_t limit, std::vector<ListEntry>& out);

// What the fetch's worker does with /parse's answer before the card
// (net::WebRequest::shape): the article as a page, in the same buffer. The
// body is decoded in place (parseArticleInPlace), a small head with the
// title and the author is written into the JSON before it, and the page's
// end after it, so the article is not copied (the buffer grows only when
// there is no room, rarely). The page is body[start, start + len), its
// title `title`. "none", or why not: "unreadable" (not the answer, or no
// body), "no_memory".
const char* instapaperArticlePage(net::WebBody& body, size_t& start, size_t& len, std::string& title);

}  // namespace web
