// A web fetch to the card, one at a time, off the main loop (docs/web.md):
// the serial command `web fetch URL` asks; a worker joins the network if
// the radio is off, fetches (web_fetch.h), saves the body to the card, turns
// the radio off again if it turned it on, and logs what each part took.
// Pure C++: the radio, the transport, the card and the heap probe come in
// as functions, so the host tests run it with fakes and the simulator with
// its models.
//
// Who runs what: the main loop calls start(), then pollWebWorker() each
// pass (the simulator runs the job there); on the device startWebWorker()
// gives the job a FreeRTOS task of its own, which ends with it. The worker
// logs as it goes (serial_log's print takes a lock, as the card copy's
// worker's lines do). The main loop reads busy() to keep the radio to one
// user: Preferences > Wi-Fi's jobs wait, a sync refuses, and sleep waits.
//
// The password is never logged: the join's line is the same as a sync's,
// and the URL's path and query are never logged either (a link may carry a
// token); only the host and the file the body went to.
//
// An API's call (docs/instapaper.md) goes the same way, with a bearer
// token for its header and its answer kept in memory for the main loop
// (WebRequest::toMemory, takeBody()) in place of a page on the card. The
// token is overwritten once the fetch ends.
#pragma once

#include <atomic>
#include <cstdint>
#include <string>

#include "web_fetch.h"
#include "wifi.h"

namespace net {

// Where fetched pages go on the card. Inside storage::kCardFolder.
constexpr const char* kWebFolder = "/pxos/web";

struct WebFns {
  JoinReport (*join)(const Credentials& c) = nullptr;
  void (*off)() = nullptr;
  bool (*isOn)() = nullptr;
  Credentials (*credentials)() = nullptr;
  // Saves `len` bytes as kWebFolder/<name>, and `meta` beside it as its
  // sidecar, <name>.meta (web/web_pages.h), replacing any files of those
  // names: "none", or why not ("no_card", "card_full", "card_write").
  const char* (*save)(const std::string& name, const uint8_t* data, size_t len, const std::string& meta) = nullptr;
  // "ui: heap when=..." for `when` (web_before, web_joined, web_connected,
  // web_body, web_after). Null: none.
  void (*heap)(const char* when) = nullptr;
  void (*log)(const char* line) = nullptr;
  uint32_t (*nowMs)() = nullptr;
};

// What to fetch, and how (WebService::start).
struct WebRequest {
  std::string url;
  bool gzip = true;  // ask for gzip, else identity
  // A radio this fetch turns on is left on after it (the Browser's, which
  // turns it off itself, docs/browser.md); else it is turned off again.
  bool keepRadio = false;
  // The device's clock now, read by the main loop, for the certificates'
  // dates (WebTransport::open); kNoClock checks none.
  int64_t clockSeconds = kNoClock;
  // An API's token (WebFetchOptions::bearer): https only. The service
  // overwrites its copy when the fetch ends; the caller wipes its own.
  std::string bearer;
  const char* accept = nullptr;  // WebFetchOptions::accept
  // The body kept in memory for takeBody(), not written to the card.
  bool toMemory = false;
  // To the card, under this file name in kWebFolder rather than the one
  // webFileName() gives the URL, and with `pageUrl` as its sidecar's
  // address (an API's answer that is a page from elsewhere: an Instapaper
  // article, whose links are read against the article's own address).
  std::string saveAs;
  std::string pageUrl;
  // Run on the worker before the card: the body made into the page to
  // keep, body[start, start + len), its title for the sidecar. "none", or
  // why not, which ends the fetch. Its Content-Type is HTML, UTF-8.
  const char* (*shape)(WebBody& body, size_t& start, size_t& len, std::string& title) = nullptr;
};

class WebService {
 public:
  WebService(WebFns fns, WebTransport& transport) : fns_(fns), transport_(transport) {}

  // The main loop: asks for a fetch of `url` (gzip, or identity). False,
  // with `refused` set ("busy", "url"), when it cannot start; the caller
  // checks the card, the network and the radio's other users first.
  // `keepRadio`: a radio this fetch turns on is left on after it (the
  // Browser's, which turns it off itself, docs/browser.md); else it is
  // turned off again, as it always was for `web fetch`. `clockSeconds`: the
  // device's clock now, read by the main loop, for the certificates' dates
  // (WebTransport::open); kNoClock checks none.
  bool start(const std::string& url, bool gzip, const char*& refused, bool keepRadio = false,
             int64_t clockSeconds = kNoClock);
  // The same for any request. Refused ("url") as well for a bearer token
  // with a URL that is not https.
  bool start(WebRequest&& request, const char*& refused);
  // The main loop, after a fetch toMemory ended well: its body, once.
  // False when there is none.
  bool takeBody(WebBody& out);
  // The main loop: the fetch running, or waiting, stops as soon as it can
  // (before the next connection or read; a join at its next wait), and
  // ends with the reason "cancelled".
  void cancel() {
    if (busy()) cancel_ = true;
  }
  bool cancelled() const { return cancel_.load(); }
  // Where the fetch is, for a status line.
  enum class Step : uint8_t { Idle, Joining, Loading };
  Step step() const { return step_.load(); }
  // The main loop: forgets a fetch start() took that no worker will run.
  void drop() {
    State waiting = State::Waiting;
    state_.compare_exchange_strong(waiting, State::Idle);
  }
  // A fetch waiting or running.
  bool busy() const { return state_.load() != State::Idle; }
  // The worker: runs the waiting fetch, if any. True when it ran one.
  bool work();
  // The main loop, after a fetch whose card write failed: true once, so
  // the caller can have the card looked at again.
  bool takeCardFailed() { return cardFailed_.exchange(false); }

  // What the last finished fetch did, for the tests.
  struct Done {
    bool ok = false;
    const char* reason = "none";
    std::string file;  // where the body went, kWebFolder/<name>; empty for one kept in memory
    size_t written = 0;
    WebFetchReport fetch;
    JoinReport join;
    bool joined = false;  // this fetch turned the radio on
    bool radioKept = false;  // and left it on (keepRadio)
  };
  const Done& last() const { return last_; }

 private:
  enum class State : uint8_t { Idle, Waiting, Running };
  void log(const char* fmt, ...) const __attribute__((format(printf, 2, 3)));

  WebFns fns_;
  WebTransport& transport_;
  std::atomic<State> state_{State::Idle};
  std::atomic<bool> cardFailed_{false};
  std::atomic<bool> cancel_{false};
  std::atomic<Step> step_{Step::Idle};
  // Set by start() before the job is handed over; read by the worker.
  WebRequest request_;
  Done last_;
  // A body kept in memory: written by the worker before the service goes
  // idle, taken by the main loop after.
  WebBody body_;
  bool hasBody_ = false;
};

}  // namespace net
