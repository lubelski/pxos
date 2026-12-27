# Browser

The Browser reads web pages on the device, a page at a time, as
Books reads a book. It fetches a page straight from the site over the
device's own Wi-Fi and TLS, keeps it on the card, and reads it from there,
so a page read twice costs one fetch. No proxy is involved. It is for
reading articles. Layout, pictures, scripts and forms are left out.

The fetch, the card's files and how a page's HTML is read are in
[web.md](web.md). This page is about the app.

Books stays the books app. Until this app, `web open` showed a page in
Books. Now Books' library lists books only, and a page opens in
the Browser, drawn by the same page code (`src/ui/app_reader.cpp`), from a
page state of its own.

The screens are written by the host tests as `ui-mono-browser-*.png` and
their Gray4 versions (`./scripts/host_test.sh dist/screens`).

## The lists

The Browser opens on a list. The title row's right end picks which, as
Books' library picks its order:

| List | Holds | A row opens |
|---|---|---|
| Recent | every page opened, the newest first, up to 50 | the copy on the card, at its place |
| Saved | each page chosen with Save Page, until it is removed | the copy on the card, at its place |
| Bookmarks | each address chosen with Add Bookmark | a fresh fetch of the address |
| Instapaper | the account's unread articles, newest first, up to 50; there only with a token kept | the copy on the card, or the article fetched from Instapaper |

Each list holds one kind of thing. Recent and Saved hold pages, which
open at once with no Wi-Fi. Bookmarks hold addresses, which are fetched.
Instapaper holds articles, kept on the card as they are read. When a page
falls off the end of Recent, its file goes too, unless Saved or
Instapaper's list holds it. Nothing is shipped in any list.

Instapaper's list is kept on the card and opens with Wi-Fi off. Picking
it fetches nothing once a copy is on the card; Refresh, beside Go to… on
that list only, fetches it again. [instapaper.md](instapaper.md#the-list-and-its-articles)
has the whole of it.

An empty list says what it is and how to fill it ("No pages yet", "Tap Go
to… and type an address."). Without a card, the lists say what Files and
Books say. The pages live on the card, and the Browser has nothing to
show without it.

Go to… sits at the foot of the lists, as New does in Memos, and in the
Options menu, with Font…, Preferences…, Instapaper… (the Instapaper
account's token, [instapaper.md](instapaper.md)) and About. On a page it
is in the Page menu.

## A page

A page fills the screen under the title row. The row holds Back, a
chevron at its left end, then the page's title (else its site's name),
then Save, a ribbon, then its place, "1 of 4". A tap on the rest of the
title row opens the menus, as everywhere.

- **Links** are underlined. A tap on a link's text follows it. So does a
  tap within 20 px of it, about half a fingertip, and between two links
  the nearer one takes it. A link to a page that Saved or Recent holds
  opens that copy at once, at its place, with no Wi-Fi. Reload in the
  Page menu fetches it again. Any other link is fetched, with the page
  left up under the status line until the new one opens.
- **Turning.** A flick turns a page: up or left goes on, down or right
  goes back. So do the side buttons. A tap away from every link turns a
  page as well: in the left third it goes back, anywhere else it goes on.
  On an article, most of the page is plain text, so taps turn pages as in
  Books. On a list of links, such as a news site's front page, nearly
  every line is a link, and a tap follows one. The gaps that remain turn
  pages: the words that are not links ("top 10"), the space right of a
  short line, and the page's foot. Flicks and the side buttons are how
  such a page is turned.
- **Preferences.** The Browser has its own Preferences… and Font…:
  Books' list (lines, margins, paragraphs, turned, page, titles), kept
  apart from Books'. It has no full screen and no side keys. Taps
  follow links on a web page, so the side keys' strips would only take room.
- **Back** goes to the page before, at the place it was left, and from the
  first page to the lists. The history lasts while the Browser is open. Going
  back to the lists starts it again.
- **Place.** Every page in a list keeps its place. Leaving a page, going
  Home, or sleeping writes it, and the page opens there again.
- **Save**, the ribbon in the title row, puts the page in Saved, and
  the ribbon fills. A tap on it again takes the page out. It stays put
  as the place's number grows.
- **The Page menu**: Save Page or Remove from Saved (as the ribbon does),
  Add Bookmark or Remove Bookmark, Reload, and Go to…. Reload fetches the
  page again and opens it at the place it was read to. Options has Font…,
  Preferences… and About.

Home and back to the Browser shows the page as it was left. After a
restart, the Browser opens on the page it was left on (Recent's first),
or on the list.

## Go to…

A dialog with the keyboard open under it, "The page's address:", Go and
Cancel. Return is Go. An address typed without `https://` or `http://`
gets `https://`, so `example.com` works. One that still does not read
says "Not an address". The address is never logged, only its host.

## Fetching

Go, a bookmark, a link, or Reload starts a fetch. The screen stays as it was, and a status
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
| `tls`, for the certificate's dates alone | Certificate out of date. <host>'s certificate is not valid on this device's date. Check the date in Preferences > Date and Time. |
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
| `instapaper.list` | Instapaper's list as last fetched, at most 50 |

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
| `ui: browser open name= place= back= why=` | a page opened (`fetch`, `list`, `link`, `back`, `reopen`, `serial`) |
| `ui: browser back to name= left=` | Back to a page |
| `ui: browser lists list= why=` | Back to the lists |
| `ui: browser fetch host= why=` | a fetch asked for (`address`, `bookmark`, `link`, `reload`; from Instapaper `first`, `refresh`, `row`, and `instapaper_page` for an article's own page) |
| `ui: browser instapaper list entries= total= left=` | Instapaper's list read |
| `ui: browser link n= host= kept=0\|1 [list=]` | a link tapped: its number on the page, and whether a copy opened |
| `ui: browser fetch step=joining\|loading` | its status line changed |
| `ui: browser fetch cancel taken=0\|1` | Cancel |
| `ui: browser fetch refused reason=` | main.cpp refused it at once (as `web fetch`'s reasons) |
| `ui: browser fetch ended ok= reason= status=` | its end |
| `ui: browser failed reason= status=` | the alert (`what=list\|article` for Instapaper's) |
| `ui: browser saved\|unsaved name= saved=`, `ui: browser bookmarked\|unbookmarked bookmarks=` | Save, and the Page menu |
| `ui: browser page removed name= ok=` | a page fallen off Recent, or an article off Instapaper's list, its file gone |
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
| `src/ui/reader_links.h`, `.cpp` | where a page's links are, and which one a tap takes |
| `src/ui/app_scroll.cpp` (`contentFlicksHere()`) | flicks on a page |
| `src/net/web_service.h`, `.cpp`, `web_fetch.cpp` | Cancel, the steps, the radio kept |
| `src/main.cpp` (`serviceBrowser()`) | the fetch started, its steps and end told to the app, the radio's time |
| `src/ui/icons.cpp` | its icon, a globe: a circle, a meridian and the equator |
| `src/ui/app_instapaper.cpp` | Options > Instapaper… ([instapaper.md](instapaper.md)) |
| `test/host/test_ui_browser.h`, `test_web_page.cpp`, `test_web.cpp` | the host tests |

## In the simulator

`ui-browser` opens the Browser from the launcher and types
`pages.example.test` into Go to…. The model site's front page redirects to
its list of links. The scenario turns the page, goes Back to Recent, and
opens the copy at its place. It taps the list's first link, which is
fetched, goes Back, and taps the link again, which opens the copy with no
fetch. Home then turns off the radio. `sim_test.sh` checks `recent.list`,
that there were two fetches, and that no path, query, password or network
name is in the log. `ui-web-open` fetches the list and the article with
`web fetch` and opens them with `web open`. The model sites are web.md's.

## What to try on the device

With the card in and a network set:

1. Open the Browser from the launcher (second, A to Z): "No pages yet".
2. Go to…, type `hckrnews.com`, Go. The status line: "Joining <network>…",
   then "Loading hckrnews.com…". The page opens, its title in the title
   row. Note how long each step takes, and whether anything above the
   status line moves.
3. Turn its pages with flicks (up and down, left and right) and the side
   buttons. Tap a story's title: its article loads under the status line,
   then opens. Back: the list, where it was. Tap the same title: the copy
   opens at once. Note whether a finger lands on the link meant, and how
   often a tap meant to turn the page follows a link. Back again: the
   lists, Recent holding both.
4. Go to… an article's address. Then Back, and Back: the lists. Recent's
   rows open the copies with Wi-Fi off. Check `web status` shows the radio
   still on, and `radio=off` about 3 minutes after the last fetch
   (`browser radio off why=idle`).
5. Go Home right after a fetch: `browser radio off why=left`.
6. Save (the ribbon), Add Bookmark. Saved and Bookmarks each show one
   row. A bookmark's row fetches again. Reload on a kept page: the page
   again, at its place.
7. Cancel during the join, then during the load: "Stopping…", then the
   screen as it was. Cancelled during the join, the radio is off at once.
8. Failures: a made-up host (`nosuch.invalid`, "Site not found"),
   `expired.badssl.com` ("Certificate out of date", with the clock set;
   docs/web.md), `untrusted-root.badssl.com` ("Certificate not accepted"),
   Wi-Fi off in
   Preferences ("Wi-Fi is off").
9. Sleep on a page and wake: the page, at its place. Restart: the same.

What only the device can show: how long a join and a fetch take behind
the status line, whether keeping the radio on for 3 minutes is about
right, how quickly Cancel stops a join, whether 20 px of reach round a
link suits a finger on the panel, and how the lists and the ribbon read.

## What comes next

- Instapaper's saved articles as a list here ([instapaper.md](instapaper.md#what-comes-next)).
- Pictures on web pages: a page shows none yet. A book's pictures are
  drawn by the Reader's page code (`reader_pictures.h`), which a web page
  could use once its pictures are fetched with it.
- Forms, such as a site's search, are not read.
