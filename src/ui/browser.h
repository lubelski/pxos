// The Browser app's state (app_browser.cpp, docs/browser.md): its lists as
// last read from the card, which one shows, the pages gone through this
// session for Back, and the fetch under way. The page open is a
// ReaderData of its own (reader.h), read and drawn by the Reader's page
// code. The App holds one, made the first time the Browser opens. Not for
// use outside the App. Pure C++.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../web/web_lists.h"
#include "app_prefs.h"

namespace ui {

// The lists, in the picker's order; the state (as-browser) stores the number.
// Instapaper's (docs/instapaper.md) is in the picker only while a token is
// kept.
enum class BrowserList : uint8_t { Recent, Saved, Bookmarks, Instapaper };
constexpr int kBrowserLists = 4;

// What a fetch the Browser asked for is: a page at an address, Instapaper's
// list of unread articles, or one article's text (main.cpp makes the
// request, with the token, for the last two).
enum class BrowserFetch : uint8_t { Page, InstapaperList, InstapaperArticle };

// An Instapaper fetch, as main.cpp takes it (App::takeInstapaperFetch()).
struct InstapaperAsk {
  bool article = false;  // else the list
  int64_t id = 0;        // the article's bookmark
  std::string pageUrl;   // its own address, for its page's sidecar
};

// Where a fetch is, as main.cpp says (App::webFetchStep()).
enum class WebStep : uint8_t { Asked, Joining, Loading, Stopping };

// How a fetch the Browser asked for ended (App::webFetchEnded()). `reason`
// is web_service.h's ("none", "no_network", "join", "dns", "status", ...)
// or a refusal before it started ("wifi_off", "radio_busy", "no_card").
struct WebFetchEnd {
  bool ok = false;
  std::string reason = "none";
  int status = 0;     // the last response's, for "status"
  std::string name;   // the page's file in /pxos/web/, when ok
  std::string network;  // the network joined, or that would not join
  bool certOutOfDate = false;  // "tls" for the certificate's dates alone (net::certOnlyOutOfDate)
};

// A fetch that failed, in plain words: its alert's headline and body
// (docs/browser.md, "Fetching"), `site` the host it was for.
void fetchFailureWords(const WebFetchEnd& e, const std::string& site, std::string& headline, std::string& body);

struct BrowserData {
  std::vector<web::ListEntry> entries[kBrowserLists];
  bool listsRead = false;   // read since the Browser opened
  bool cardReady = false;   // and the card could be read then
  BrowserList shown = BrowserList::Recent;
  int listPage = 0;
  bool page = false;  // the page view shows (webRd_ holds the page)
  // The page open's entry: its file, address and title, as Recent has it.
  web::ListEntry open;
  // The pages before it this session, the last the one Back goes to.
  std::vector<web::ListEntry> back;
  // The fetch: none, or the address asked for and where it is.
  bool fetching = false;
  std::string fetchUrl;
  WebStep step = WebStep::Asked;
  std::string network;
  bool fetchTaken = false;  // main.cpp took it (takeWebFetch())
  bool cancelWanted = false;
  // Back to push when the fetch ends well: the page open when it began.
  bool fetchFromPage = false;
  // Reload: the page open fetched again, opened again at its place.
  bool fetchReload = false;
  uint32_t reloadPlace = 0;
  // What the fetch is, and for an Instapaper article which.
  BrowserFetch fetchKind = BrowserFetch::Page;
  InstapaperAsk instapaper;
  // Whether each list's file was on the card when read: Instapaper's list
  // fetches by itself only the first time, when it has none.
  bool listThere[kBrowserLists] = {};
  // An article Instapaper has no text for: its own address, offered.
  std::string unavailableUrl;
  // The Go to… dialog's field.
  std::string address;
};

// Browser > Options > Instapaper… (app_instapaper.cpp, docs/instapaper.md):
// what its dialog says, the check main.cpp runs for it, and the token's
// field while it is typed. The token itself is web::InstapaperAccount's;
// nothing here holds it but the field, wiped when its dialog closes.
struct InstapaperData {
  // What the status lines say: the last thing that happened.
  enum class Note : uint8_t {
    None, Saved, Cleared, FileTaken, FileTakenNotRemoved, FileProblem, TypedProblem, Checking, Checked
  };
  Note note = Note::None;
  uint8_t file = 0;   // web::FileResult, for FileProblem
  uint8_t typed = 0;  // web::TokenResult, for TypedProblem
  uint8_t check = 0;  // web::Check, for Checked
  std::string username;  // the account's, when accepted: shown, never logged
  WebFetchEnd failure;   // why a check got no answer (web::Check::Failed)
  // The check: asked for, and taken by main.cpp (takeInstapaperCheck()).
  bool checkWanted = false;
  bool checkTaken = false;
  // The token's field, while its dialog is open.
  std::string field;
};

// The Browser's preferences, the Reader's list with its own values
// (app_reader.cpp), and its state (app_browser.cpp).
extern const AppPrefsSpec kBrowserPrefs;
extern const AppPrefsSpec kBrowserState;

}  // namespace ui
