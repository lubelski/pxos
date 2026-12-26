# Browser

The Browser reads web pages on the device, a page at a time, as the
Reader reads a book. It fetches a page straight from the site over the
device's own Wi-Fi and TLS, keeps it on the card, and reads it from there,
so a page read twice costs one fetch. No proxy is involved. It is for
reading articles. Layout, pictures, scripts and forms are left out.

The fetch, the card's files and how a page's HTML is read are in
[web.md](web.md). This page is about the app.

The Reader stays the books app. Until this app, `web open` showed a page in
the Reader. Now the Reader's library lists books only, and a page opens in
the Browser, drawn by the same page code (`src/ui/app_reader.cpp`), from a
page state of its own.

This first part has the lists, Go to…, the fetch and Back. Tapping a link
on a page comes next ([What comes next](#what-comes-next)).

The screens are written by the host tests as `ui-mono-browser-*.png` and
their Gray4 versions (`./scripts/host_test.sh dist/screens`).

## The lists

The Browser opens on a list. The title row's right end picks which, as the
Reader's library picks its order:

| List | Holds | A row opens |
|---|---|---|
| Recent | every page opened, the newest first, up to 50 | the copy on the card, at its place |
| Saved | each page chosen with Save Page, until it is removed | the copy on the card, at its place |
| Bookmarks | each address chosen with Add Bookmark | a fresh fetch of the address |

Each list holds one kind of thing. Recent and Saved hold pages, which
open at once with no Wi-Fi. Bookmarks hold addresses, which are fetched.
When a page falls off the end of Recent, its file goes too, unless it is
Saved. Nothing is shipped in any list.

An empty list says what it is and how to fill it ("No pages yet", "Tap Go
to… and type an address."). Without a card, the lists say what Files and
the Reader say. The pages live on the card, and the Browser has nothing to
show without it.

Go to… sits at the foot of the lists, as New does in Memos, and in the
Options menu. On a page it is in the Page menu.

## A page

A page fills the screen under the title row. The row holds Back, a
chevron at its left end, then the page's title (else its site's name),
then its place, "1 of 4". A tap on the rest of the title row opens the
menus, as everywhere.

- **Turning.** A tap in the page's left third goes back a page. A tap
  anywhere else goes on. The side buttons turn pages too. The Browser has
  its own Preferences… and Font…: the Reader's list (lines, margins,
  paragraphs, turned, page, titles), kept apart from the Reader's. It has
  no full screen and no side keys. On a page a tap away from the edges
  turns it, so the side keys' strips would only take room.
- **Back** goes to the page before, at the place it was left, and from the
  first page to the lists. The history lasts while the Browser is open. Going
  back to the lists starts it again.
- **Place.** Every page in a list keeps its place. Leaving a page, going
  Home, or sleeping writes it, and the page opens there again.
- **The Page menu**: Save Page or Remove from Saved, Add Bookmark or Remove
  Bookmark, and Go to…. Options has Font…, Preferences… and About.

Home and back to the Browser shows the page as it was left. After a
restart, the Browser opens on the page it was left on (Recent's first),
or on the list.

## Go to…

A dialog with the keyboard open under it, "The page's address:", Go and
Cancel. Return is Go. An address typed without `https://` or `http://`
gets `https://`, so `example.com` works. One that still does not read
says "Not an address". The address is never logged, only its host.

## Fetching

Go, or a bookmark, starts a fetch. The screen stays as it was, and a status
line takes the foot: "Joining <network>…", then "Loading <host>…", with
Cancel at its right. Nothing above it moves. A tap on the status line
other than Cancel does nothing. Taps above it work as before, and a page
can still be turned while its next page loads.

When it ends, the page opens. It opens in place of the lists, or after the
page shown, on the history, when it began from a page. It goes into Recent.
Cancel stops the fetch at its next step: before the join, during it (the
join's wait is ended, as Sync's Stop ends it), between hops or between
reads. A fetch cancelled leaves the screen as it was, with nothing said.

Going Home during a fetch does not stop it. The page goes into Recent and
is not opened. One fetch runs at a time: Go to… from the Page menu while
one runs closes and does nothing (`browser fetch refused reason=busy`).

A fetch that fails says why in plain words, in an alert:

| Reason | Says |
|---|---|
| `no_network` | No Wi-Fi network. Choose one in Preferences > Wi-Fi. |
| `wifi_off` | Wi-Fi is off. Turn it on in Preferences > Wi-Fi. |
| `join` | Could not join Wi-Fi. Check that <network> is in range and its password is right. |
| `radio_busy`, `busy` | Wi-Fi is busy. Wait for it to finish, then try again. |
| `dns` | Site not found. No site answers to <host>. Check the address. |
| `connect` | Connection refused. <host> did not let PxOS connect. |
| `tls` | Certificate not accepted. <host>'s certificate could not be checked, so the page was not loaded. |
| `timeout`, `closed` | No answer. <host> stopped answering. Try again. |
| `status` 404 | Page not found. <host> has no page at this address. |
| `status`, other | The site said no. <host> answered with error <n>. |
| `too_large` | Page too large. PxOS loads pages of up to 2 MB. |
| `no_memory` | Not enough memory. |
| `no_card`, `card_full`, `card_write` | No card; Card full; Can't write to the card. |
| `not_html` | Not a web page. This address is a file PxOS can't show. The file is removed. |
| `redirects`, `location` | Too many redirects. |

## Wi-Fi

A fetch joins the saved network when the radio is off, as `web fetch`
does. A Browser fetch then leaves the radio on, so the pages read in one
sitting cost one join. The radio goes off:

- 3 minutes after the last fetch ended,
- at once when the Browser is left (Home, another app, Preferences),
- at once when the device goes to sleep,
- at once when Sync or Preferences > Wi-Fi needs the radio.

A radio someone else turned on is used and left alone, as before. While a
fetch runs the device does not sleep, and Sync and Wi-Fi's own jobs wait
or are refused, as for `web fetch`.

## What it keeps

On the card, in `/pxos/web/`, beside the pages ([web.md](web.md)):

| File | Holds |
|---|---|
| `recent.list` | Recent, at most 50 |
| `saved.list` | Saved, at most 500 |
| `bookmarks.list` | Bookmarks, at most 500 |

Each is text: a first line `pxos-web-list 1`, then a line an entry, its
fields split by tabs: the page's file name (none for a bookmark), its
place (a byte offset into its text), its address, and its title. Each is
written whole, as `<name>.tmp` renamed, so a write cut short leaves the
list it replaced. `src/web/web_lists.h` reads and writes them.

In internal flash, with the other apps' state (`as-browser`): the list
shown, and whether a page was open. The Browser's preferences are
`ap-browser`.

## Logs

| Line | When |
|---|---|
| `ui: browser list <list> entries= there= ok=` | a list read from the card |
| `ui: browser list write <list> entries= ok=` | a list written |
| `ui: browser list shown=<list> entries=` | the picker |
| `ui: browser row list= row=` | a row tapped |
| `ui: browser open name= place= back= why=` | a page opened (`fetch`, `list`, `back`, `reopen`, `serial`) |
| `ui: browser back to name= left=` | Back to a page |
| `ui: browser lists list= why=` | Back to the lists |
| `ui: browser fetch host= why=` | a fetch asked for (`address`, `bookmark`) |
| `ui: browser fetch step=joining\|loading` | its status line changed |
| `ui: browser fetch cancel taken=0\|1` | Cancel |
| `ui: browser fetch refused reason=` | main.cpp refused it at once (as `web fetch`'s reasons) |
| `ui: browser fetch ended ok= reason= status=` | its end |
| `ui: browser failed reason= status=` | the alert |
| `ui: browser saved\|unsaved name= saved=`, `ui: browser bookmarked\|unbookmarked bookmarks=` | the Page menu |
| `ui: browser page removed name= ok=` | a page fallen off Recent, its file gone |
| `ui: browser radio off why=idle\|left\|sleep\|sync\|wifi ms=` | the kept radio turned off |
| `ui: app state save app=browser list= view=` | as the other apps |

No line holds an address's path or query, a page's title, or the
network's name.

## Where the code is

| File | What |
|---|---|
| `src/ui/app_browser.cpp`, `browser.h` | the app: lists, a page, Back, Go to…, the status line, the alerts |
| `src/web/web_lists.h`, `.cpp` | the lists' text |
| `src/web/web_pages.h`, `.cpp` | the card: pages, sidecars, lists, removal |
| `src/ui/app_reader.cpp`, `app_reader_web.cpp` | the page code, shared with the Reader |
| `src/net/web_service.h`, `.cpp`, `web_fetch.cpp` | Cancel, the steps, the radio kept |
| `src/main.cpp` (`serviceBrowser()`) | the fetch started, its steps and end told to the app, the radio's time |
| `src/ui/icons.cpp` | its icon, a globe: a circle, a meridian and the equator |
| `test/host/test_ui_browser.h`, `test_web_page.cpp`, `test_web.cpp` | the host tests |

## In the simulator

`ui-web-open` fetches the list and the article with `web fetch` and opens
them in the Browser with `web open`. The model sites are web.md's.

## What to try on the device

With the card in and a network set:

1. Open the Browser from the launcher (first, A to Z): "No pages yet".
2. Go to…, type `hckrnews.com`, Go. The status line: "Joining <network>…",
   then "Loading hckrnews.com…". The page opens, its title in the title
   row. Note how long each step takes, and whether anything above the
   status line moves.
3. Turn its pages with taps and the side buttons. Back: the lists, Recent
   holding it.
4. Go to… an article's address. Then Back, and Back: the lists. Recent's
   rows open the copies with Wi-Fi off. Check `web status` shows the radio
   still on, and `radio=off` about 3 minutes after the last fetch
   (`browser radio off why=idle`).
5. Go Home right after a fetch: `browser radio off why=left`.
6. Save Page, Add Bookmark. Saved and Bookmarks each show one row. A
   bookmark's row fetches again.
7. Cancel during the join, then during the load: "Stopping…", then the
   screen as it was. Cancelled during the join, the radio is off at once.
8. Failures: a made-up host (`nosuch.invalid`, "Site not found"),
   `expired.badssl.com` ("Certificate not accepted"), Wi-Fi off in
   Preferences ("Wi-Fi is off").
9. Sleep on a page and wake: the page, at its place. Restart: the same.

What only the device can show: how long a join and a fetch take behind
the status line, whether keeping the radio on for 3 minutes is about
right, how quickly Cancel stops a join, and how the lists read on the
panel.

## What comes next

- Tapping a link on a page: it follows, with a generous touch area, the
  nearest link when a tap falls between two. A link to a page already kept
  opens the copy, with Reload in the Page menu.
- A flick turns a page.
