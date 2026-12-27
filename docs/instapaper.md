# Instapaper

PxOS is to read the articles saved in an Instapaper account, fetched
straight from Instapaper's API (version 2) over the device's own Wi-Fi
and TLS, with no computer in between. This page covers the first part,
the plumbing: the account's access token kept on the device, the fetch
that carries it, the JSON reader for the API's answers, and a check that
Instapaper takes the token. The list of articles and reading one come
next ([What comes next](#what-comes-next)).

**It has not run on the device yet.** Everything here has run in the host
tests and the simulator, against a model of the API that takes a
placeholder token. The checklist is at the end.

## The API

Instapaper's API v2 takes a bearer token: each request carries
`Authorization: Bearer <token>`, over HTTPS, to `www.instapaper.com`.
The token comes from Instapaper, for the account; how to get one is
Instapaper's to say (its developer pages). PxOS uses:

| Request | Answers | Used for |
|---|---|---|
| `GET /api/2/me` | `{"id": 42, "username": "...", "premium": true}` | the check, here |
| `GET /api/2/bookmarks?limit=&offset=` | `{"bookmarks": [...], "total": N}` | the list, next |
| `GET /api/2/bookmarks/{id}/parse` | `{"metadata": {...}, "content": {"body": "<p>...", "words": N, ...}}` | an article, next |

An error is JSON too, `{"error": {"code": 401, "message": "..."}}`, with
the HTTP status the same: 401 for a token not accepted, 403 for an app
not approved or suspended (or an account without the premium a call
needs), 429 for too many requests. An unauthenticated `curl` of
`/api/2/me` answers 401 with `content-type: application/json` and
`{"error": {"code": 401, "message": "Authentication failed"}}`
(checked 2026-12-26).

## The token

One token, kept in NVS as the Wi-Fi password is (key `ip-token`), read
once at boot. `web::InstapaperAccount` (`src/web/instapaper.h`) is the one
way in: every route to the device hands it the text, and `set()` trims
it, checks it and keeps it. A token is 1 to 256 bytes of printable ASCII
with no spaces. Whitespace round it, and a byte-order mark before it, are
dropped. Anything else leaves the token kept as it was, so a bad entry
never half replaces a good one.

There are two routes today, and a third planned:

1. **A file on the card.** Save the token as `pxos/instapaper-token.txt`
   on the card (Drive mode shows the card to a computer, see
   [drive.md](drive.md)), as plain text, a line end after it or not.
   PxOS looks for it at boot (a return from Drive mode is a restart, so
   that covers it), not on a wake from sleep, and again each time the
   Instapaper dialog opens. A file that holds a token: the token is kept,
   then the file removed. A file that does not (empty, more than 256
   bytes of token or 4 KB of file, spaces or other characters): left on
   the card, the token kept as it was, and the dialog says what was wrong.
   If the file cannot be removed the token is kept all the same and the
   dialog asks for the file to be removed on a computer.
2. **Typed on the device,** in Browser > Options > Instapaper… > Set
   Token…, with the on-screen keyboard.
3. **From the desktop app over sync**, planned, not built: the sync
   server would hand the text to `InstapaperAccount::set()` like the
   others, and no other way in is needed.

The token is never shown once kept, never logged, and no serial or
developer command takes it or prints it.

## The dialog

Browser > Options (on its lists) > Instapaper…. It lives in the Browser
because the Browser is the only thing that uses the token, and the
article list will be one of the Browser's lists. It says whether a token
is kept ("Token: Set" or "None"), never the token, and a few words on
what happened last:

| Button | Does |
|---|---|
| Set Token… | the Instapaper Token dialog: "The account's access token:", the field (shown as typed, as the Wi-Fi password is), Save and Cancel. Save keeps it and checks it at once |
| Check | asks Instapaper (`/api/2/me`) whether it takes the token: "Checking with Instapaper…", then "Instapaper accepts the token: <name>." or why not |
| Clear | forgets the token |
| Done | closes the dialog |

Check and Clear are there only with a token kept, and keep their places
either way. The status has three lines of room in every state, so nothing
under it moves.

How a check can end:

| Instapaper answers | The dialog says |
|---|---|
| 200 with an account | "Instapaper accepts the token: <name>." (the name is shown, never logged) |
| 401 | "Instapaper did not accept the token. Set a new one." |
| 403 | "Instapaper refused PxOS: the app is not approved, or is suspended." |
| 429 | "Instapaper asked PxOS to wait. Try again later." |
| 200 that is not an account | "Instapaper's answer could not be read." |
| another status, or no answer | in the Browser's words, for Instapaper ("Wi-Fi is off. …", "Instapaper not found. …", "Instapaper answered with error 500. …") |

A check is one fetch like the Browser's (the radio joined, and kept on
for 3 minutes after), refused while another fetch runs. It runs on the
web task, and its answer is read on the main loop.

## How the token is kept to Instapaper

`net::webFetch()` takes the token as `WebFetchOptions::bearer`
(`docs/web.md`, [A bearer token](web.md#a-bearer-token)):

- **Only over TLS.** A fetch with a token and an `http://` URL is refused
  before it connects (`reason=auth`), as is a token a header line cannot
  carry (a space, a control character, more than 512 bytes).
- **Only to the host asked for.** The header goes on each hop to the same
  scheme, host and port as the URL asked for. A redirect anywhere else,
  another host, another port, or `http`, drops it for that hop and every
  hop after, even one that comes back.
- **Never logged.** Not in any log line, error, alert or dialog. A fetch
  with one adds only `auth=1` to its start line, and `auth=sent` or
  `auth=dropped` to each hop line. The request's bytes are wiped after
  they are written, and the service's copy of the token after the fetch.
  The host tests' and `sim_test.sh`'s checks fail if the placeholder
  token, the account's name or the API's path is in any log line.

## The JSON reader

`json::Reader` (`src/web/json.h`) is written for PxOS, no library. It
reads JSON as it goes, a pull reader with no recursion and no tree:
`enterObject()` / `member(key)`, `enterArray()` / `element()`,
`readString`, `readInt`, `readNumber`, `readBool`, `readNull`, and
`skip()` for anything not wanted, so a field Instapaper adds later is
passed over. Strings take every escape, `\uXXXX` as UTF-8, a surrogate
pair as one character, and a lone half or `\u0000` as U+FFFD. Nesting is
held to 64 levels, in two bit sets, so a frame stays small. Text that is
not JSON stops the reader, and every read after returns false.

A string comes out three ways: copied, up to a limit cut on a character's
edge (titles, URLs); in pieces to a function, runs of plain text straight
from the source; or **in place**, decoded over its own escaped text in a
writable buffer, which is how an article's body is to be read. The body
of `/parse` can be hundreds of KB. The fetch already holds the whole
answer in PSRAM (`WebRequest::toMemory`, taken with
`WebService::takeBody()`), and `web::parseArticleInPlace()` decodes the
body in that same buffer and gives its offset and length. There is no
second copy, and nothing of it in internal RAM.

## Logs

| Line | When |
|---|---|
| `ui: instapaper token file result=taken\|taken_not_removed\|empty\|too_long\|bad_character\|too_large\|unreadable\|not_saved why=boot\|dialog` | a token file was on the card |
| `ui: dialog open name=instapaper set=0\|1` | the dialog, and whether a token is kept |
| `ui: dialog open name=instapaper_token`, `ui: dialog ok name=instapaper_token result=saved\|empty\|too_long\|bad_character\|not_saved`, `ui: dialog cancel name=instapaper_token` | Set Token… |
| `ui: instapaper token cleared` | Clear |
| `ui: instapaper check asked why=button\|saved` | a check asked for |
| `ui: instapaper check refused reason=` | refused at once (`busy`, or `web fetch`'s reasons) |
| `ui: instapaper check ended result=accepted\|not_accepted\|refused\|rate_limited\|unreadable\|failed reason= status=` | its end |
| `ui: dialog ok name=instapaper` | Done |

The fetch logs as any other (web.md), with `auth=` and `file=memory`.
Each key typed logs `ui: kb key=*` and each touch on the keyboard `kb=1`,
as for the Wi-Fi password ([serial-log.md](serial-log.md)).

## Where the code is

| File | What |
|---|---|
| `src/web/instapaper.h`, `.cpp` | the token's rules, `InstapaperAccount`, the card file, the API's URLs, and its answers read: `parseAccount`, `parseBookmarks`, `parseArticleInPlace`, `checkOf` |
| `src/web/json.h`, `.cpp` | the JSON reader |
| `src/net/web_fetch.h`, `.cpp` | the bearer header, kept to the origin and to TLS |
| `src/net/web_service.h`, `.cpp` | `WebRequest`: a token, an `Accept`, and an answer kept in memory |
| `src/ui/app_instapaper.cpp` | the two dialogs |
| `src/main.cpp` | `NvsTokenStore`, `CardTokenFile`, `serviceInstapaper()` (the check) |
| `sim/web_model.cpp` | the model's `www.instapaper.com/api/2/me` |
| `test/host/test_instapaper.cpp` | the JSON reader, the token, the answers |
| `test/host/test_web.cpp` (`test_fetch_bearer`, `test_service_memory`) | the header's rules, an answer in memory |
| `test/host/test_ui_instapaper.h` | the dialogs |

## In the simulator

`sim/web_model.cpp` answers `https://www.instapaper.com/api/2/me` as the
API does: 200 and a placeholder account for the placeholder token
`test-token-not-real`, 401 for any other or none. `ui-instapaper` boots
with that token in `pxos/instapaper-token.txt` (put there by
`sim_test.sh`), checks it (accepted), types another, saves it (not
accepted), clears it and goes Home. `sim_test.sh` checks the file was
removed and that neither token, the account's name, `Bearer` nor the
API's path is in the log.

## What to try on the device

With a network set, and an access token for the account from Instapaper:

1. Save the token as `pxos/instapaper-token.txt` on the card in Drive
   mode, then leave Drive mode. At boot: `instapaper token file
   result=taken why=boot`, and the file gone from the card.
2. Browser > Options > Instapaper…: "Token: Set", "Token taken from the
   card, and its file removed."
3. Check: "Checking with Instapaper…", then the account's name. Note the
   fetch's lines: one hop, `status=200`, `auth=sent`, `file=memory`.
4. Search the serial log for the token and the account's name: neither is
   there.
5. Set Token…, type a wrong token, Save: "did not accept". Then set the
   real one again by typing it (a token is long; note how long it takes).
6. Clear, then Done, then open the dialog again: "Token: None".
7. A file that is not a token (a word with a space): left on the card, the
   dialog says why. A wake from sleep with a token file on the card leaves
   it until the dialog opens.
8. Wi-Fi off in Preferences, then Check: "Wi-Fi is off. …".

What only the device can show: whether the API answers the device's TLS
1.2 handshake, the time a check takes, and whether Instapaper ever
redirects `/api/2/` (a redirect off `www.instapaper.com` drops the token,
and the check would end `not_accepted`).

## What comes next

The article list and reading, in a later change:

- **Instapaper as a list in the Browser,** beside Recent, Saved and
  Bookmarks, in the title row's picker, shown only with a token kept. Its
  rows come from `/api/2/bookmarks` (`parseBookmarks`), each a title and
  its site, read when the list is picked and kept on the card as
  `instapaper.list` in the lists' own format, so the list opens with
  Wi-Fi off.
- **A row fetches its article** from `/api/2/bookmarks/{id}/parse` into
  memory. `parseArticleInPlace` gives the body's span in that buffer,
  which is written to the card as a page, `/pxos/web/instapaper-<id>.html`,
  wrapped in a small `<html>` head with the title, with a sidecar like a
  fetched page's. Then it opens as any page does, through the page code
  the Browser already uses, and lands in Recent. A second tap opens the
  copy.
- Progress back to Instapaper (`/progress`) and archiving can follow.
