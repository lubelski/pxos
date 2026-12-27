# Instapaper

PxOS reads the articles saved in an Instapaper account, fetched straight
from Instapaper's API (version 2) over the device's own Wi-Fi and TLS,
with no computer in between: the account's access token kept on the
device, the fetch that carries it, the JSON reader for the API's
answers, a check that Instapaper takes the token, and the unread list as
one of the Browser's lists, each article read as a page
([The list and its articles](#the-list-and-its-articles)).

The token and the check have run on the device against the real API (a
made-up token answered 401). The list and reading have run only in the
host tests and the simulator, against a model of the API that takes a
placeholder token. The checklist is at the end.

## The API

Instapaper's API v2 takes a bearer token: each request carries
`Authorization: Bearer <token>`, over HTTPS, to `www.instapaper.com`.
The token comes from Instapaper, for the account; how to get one is
Instapaper's to say (its developer pages). PxOS uses:

| Request | Answers | Used for |
|---|---|---|
| `GET /api/2/me` | `{"id": 42, "username": "...", "premium": true}` | the check, here |
| `GET /api/2/bookmarks?limit=&offset=` | `{"bookmarks": [...], "total": N}` | the list (the unread folder, its default) |
| `GET /api/2/bookmarks/{id}/parse` | `{"metadata": {...}, "content": {"body": "<p>...", "words": N, ...}}` | an article |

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
article list is one of the Browser's lists. It says whether a token
is kept ("Token: Set" or "None"), never the token, and a few words on
what happened last:

| Button | Does |
|---|---|
| Set Token… | the Instapaper Token dialog: "The account's access token:", the field (shown as typed, as the Wi-Fi password is), Save and Cancel. Save keeps it and checks it at once |
| Check | asks Instapaper (`/api/2/me`) whether it takes the token: "Checking with Instapaper…", then "Instapaper accepts the token: <name>." or why not |
| Clear | forgets the token |
| Done | closes the dialog |

Check and Clear are there only with a token kept, and keep their places
either way. Set Token…, Check and Clear are each as wide as their label
plus the same room either side (20 at Classic's line, less on a narrow
dialog, never under the other buttons' 4 each side), so the row fits the
dialog in all four fonts. They are the dialog's content, left-aligned and
outlined; Done is its row of buttons, along the foot under a rule, at the
right and filled, as every dialog's default action is
([layout.md](layout.md#dialogs)). Clear with Instapaper's list shown puts the
Browser on Recent, since the list leaves the picker with the token. The status has three lines of room in every state, so nothing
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
writable buffer, which is how an article's body is read. The body
of `/parse` can be hundreds of KB. The fetch already holds the whole
answer in PSRAM (`WebRequest::toMemory`, taken with
`WebService::takeBody()`), and `web::parseArticleInPlace()` decodes the
body in that same buffer and gives its offset and length. There is no
second copy, and nothing of it in internal RAM.

## The list and its articles

**The list.** With a token kept, the Browser's list picker (the title
row's right end) has a fourth list, Instapaper, after Recent, Saved and
Bookmarks. Without one it is not there, and a Browser left on it opens on
Recent. The list is the account's unread folder, newest first, at most
`kInstapaperListLimit` (50, in `src/web/instapaper.h`; the API takes up
to 500, and a bigger list costs a bigger answer in PSRAM and more lines
on the card) bookmarks. Each row is a title; the row's place in the page
is kept as any list's is.

It is kept on the card, as `/pxos/web/instapaper.list` in the lists' own
format (web_lists.h), so it opens with Wi-Fi off. Picking the list shows
that copy at once and fetches nothing: Wi-Fi joins only when asked. The
first time, with no copy on the card, picking it fetches once by itself.
After that **Refresh**, beside Go to… on this list only (Go to… keeps its
place), fetches it again. An empty list says "No unread articles. Tap
Refresh to get them from Instapaper."

**An article.** A row whose article is on the card opens it at once, at
its place. One that is not fetches `/api/2/bookmarks/{id}/parse` with the
token. The fetch's worker (the web task, off the main loop on the
device) reads the JSON in the answer's own buffer (`parseArticleInPlace`)
and makes it a page around the body in that same buffer
(`instapaperArticlePage`): an `<html>` head with the title, then
`<main>` holding the title as `<h1>`, the author, and the body. It is
written to the card as `/pxos/web/instapaper_<id>.html` with a sidecar
like a fetched page's, whose address is the bookmark's own URL, so the
article's links are read against it. Then it opens through the page code
the Browser already uses and lands in Recent like any page. The
underscore keeps these names apart from fetched pages', which never have
one. Reload, in the Page menu, fetches it from Instapaper again. Pictures
are as for any page: the page code draws no `<img>` today.

**What is kept.** An article stays on the card while Instapaper's list,
Recent or Saved holds it, so one read from the list is not lost when it
falls off the end of Recent. A Refresh that no longer lists an article
removes its copy, sidecar and all, unless Recent or Saved still holds it.

**When it goes wrong.** In an alert titled Instapaper:

| What | Says |
|---|---|
| 401 | "Token not accepted. Instapaper did not accept the token. Set a new one in Options > Instapaper…." |
| no token (cleared meanwhile) | "No Instapaper token. Set one in Options > Instapaper…." |
| 403 | "Instapaper refused PxOS. The app is not approved, or is suspended." |
| 429 | "Instapaper is busy. Instapaper asked PxOS to wait. Try again later." |
| 5xx | "Instapaper is not answering. It answered with error 503. Try again later." |
| an answer that is not the list or an article | "Not read. Instapaper's answer could not be read. Try again later." |
| no Wi-Fi, no answer, and the rest | in the Browser's words, for Instapaper |

An article Instapaper has no text for (400, "Parsed content
unavailable") asks instead: "Instapaper has no text for this article.
Open its own page instead?", Open Page or Cancel. Open Page fetches the
bookmark's URL as Go to… would. A failed Refresh leaves the list on the
card as it was. Nothing here archives, moves or marks an article, and
nothing tells Instapaper how far it was read.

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
| `ui: browser fetch host=www.instapaper.com why=first\|refresh\|row\|reload` | the list (first, refresh) or an article (row, reload) asked for |
| `ui: browser instapaper list entries= total= left=` | a list read: its rows, Instapaper's count, and how many left it |
| `ui: browser list write instapaper entries= ok=` | the list kept on the card |
| `ui: web shape ok= reason=none\|unreadable\|no_memory bytes= ms=` | an article made into its page, on the web task |
| `ui: browser failed reason= status= what=list\|article` | a fetch from Instapaper failed |
| `ui: dialog open name=instapaper_unavailable host=`, `ui: dialog ok\|cancel name=instapaper_unavailable` | an article with no text; the host only |
| `ui: browser page removed name=instapaper_<id>.html ok=` | an article's copy removed |

The fetch logs as any other (web.md), with `auth=` and `file=memory` (the
list) or `file=/pxos/web/instapaper_<id>.html` (an article). No title,
author, article address or path is logged, only hosts and file names.
Each key typed logs `ui: kb key=*` and each touch on the keyboard `kb=1`,
as for the Wi-Fi password ([serial-log.md](serial-log.md)).

## Where the code is

| File | What |
|---|---|
| `src/web/instapaper.h`, `.cpp` | the token's rules, `InstapaperAccount`, the card file, the API's URLs, and its answers read: `parseAccount`, `parseBookmarks`, `parseArticleInPlace`, `checkOf`; the list's rows (`instapaperEntries`), the article's page (`instapaperArticlePage`) and its file name |
| `src/web/json.h`, `.cpp` | the JSON reader |
| `src/net/web_fetch.h`, `.cpp` | the bearer header, kept to the origin and to TLS |
| `src/net/web_service.h`, `.cpp` | `WebRequest`: a token, an `Accept`, an answer kept in memory, and a page shaped on the worker and saved under a name (`shape`, `saveAs`, `pageUrl`) |
| `src/ui/app_browser.cpp` | the list in the Browser, Refresh, a row's article, what is kept, the failures |
| `src/ui/app_instapaper.cpp` | the two dialogs |
| `src/main.cpp` | `NvsTokenStore`, `CardTokenFile`, `serviceInstapaper()` (the check), `serviceBrowser()` (the list's and an article's fetch) |
| `sim/web_model.cpp` | the model's `www.instapaper.com/api/2/` |
| `test/host/instapaper_answers.h` | the model's and the tests' answers, placeholders |
| `test/host/test_instapaper.cpp` | the JSON reader, the token, the answers, the list's rows, the article's page |
| `test/host/test_web.cpp` (`test_fetch_bearer`, `test_service_memory`, `test_service_shape`) | the header's rules, an answer in memory, a page shaped on the worker |
| `test/host/test_ui_instapaper.h` | the dialogs (`test_instapaper`, `test_instapaper_buttons`), the list and its articles (`test_instapaper_list`, `test_instapaper_keeping`) |

## In the simulator

`sim/web_model.cpp` answers `https://www.instapaper.com/api/2/` as the
API does, for the placeholder token `test-token-not-real` only (401 for
any other or none): `/me` a placeholder account, `/bookmarks` three
placeholder articles, `/bookmarks/1001/parse` and `/1003/parse` their
text, `/1002/parse` the 400 of an article with no text. `ui-instapaper` boots
with that token in `pxos/instapaper-token.txt` (put there by
`sim_test.sh`), checks it (accepted), types another, saves it (not
accepted), clears it and goes Home. `sim_test.sh` checks the file was
removed and that neither token, the account's name, `Bearer` nor the
API's path is in the log. `ui-instapaper-list` picks the list (fetched by
itself the first time), opens the first article (fetched, made into its
page, kept), goes Back and opens it again (no fetch), taps the second
(no text: its own page offered and opened), refreshes and goes Home.
`sim_test.sh` checks the list, the article's page and sidecar on the
card, Recent, and that no token, title, author, article address or
`/api/2` is in the log.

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

### The list and reading, on the device

With a token Instapaper accepts, and a few unread articles in the account:

1. Browser, the picker: four lists, Instapaper last. Pick it: "Loading
   from Instapaper…", then the unread articles, newest first. Note the
   fetch's lines (`auth=sent`, `file=memory`, the `ms=`) and the heap.
2. Turn Wi-Fi off in Preferences, leave the Browser and come back, pick
   Instapaper again: the same list at once, and no fetch line.
3. Wi-Fi on. Tap an article: fetched, its title as a heading, the author,
   the text. Note the `ui: web shape` line's `ms=` (the page made on the
   web task) and the page's `ms=`, for a long article too. Links open as
   any page's do.
4. Back, then the same row: it opens at once, no fetch. It is in Recent.
5. An article that is a PDF, a video or a page Instapaper could not read,
   if one is in the account: the "Open its own page instead?" question,
   and Open Page loads the site's page.
6. Save an article to Instapaper from a phone, then Refresh: it appears
   at the top. Archive one on the phone, then Refresh: it leaves the list.
7. Search the serial log for the token, the account's name and an
   article's title: none is there.
8. Options > Instapaper… > Clear: the Browser goes to Recent, and the
   picker has three lists.
