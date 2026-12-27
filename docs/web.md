# Web fetch and web pages

`web fetch <url>` over serial fetches one page over HTTPS or HTTP and
writes its body to the card, in `/pxos/web/`, with a small sidecar file
saying where it came from. `web open <name>` shows a page fetched that way
in the Browser, set as Books sets a book, its links underlined. The
Browser app ([browser.md](browser.md)) fetches the same way from an
address typed or a bookmark, and keeps its lists of pages beside them.
There is no proxy: the page comes straight from the site, over the
device's own Wi-Fi and TLS, and is read from the card after, so a page
read twice costs one fetch. This page is about the fetch and about
reading a page; the app is in browser.md. Books' library lists
books only.

**It has run on the device** (2026-12-26, one X4 Pro): fetches over
HTTPS, the certificate check, and the Browser's lists, links, flicks, Save
and bookmarks. The figures are in
[hardware-journal.md](hardware-journal.md#2026-12-26--web-fetch-the-browser-and-covers).
Not tried there yet: Cancel during a fetch, the radio going off 3 minutes
after the last fetch, and a page near the 2 MiB limit. The checklist is at
the end.

## The command

| Command | Does |
|---|---|
| `web fetch <url>` | fetches the page, asking for gzip, and writes it to `/pxos/web/` |
| `web fetch <url> identity` | the same, asking for the page uncompressed |
| `web status` | `ui: web status busy=0\|1 radio=on\|off` |
| `web list` | a line `ui: web page name= bytes= meta=0\|1` for each page in `/pxos/web/`, A to Z, then `ui: web list pages=` |
| `web open <name>` | the page of that file name in Books (see [Reading a page](#reading-a-page)) |
| `web open <url>` | the same, by the URL it was fetched from: its file's name worked out as the fetch did, as HTML |

The URL is `http://` or `https://`, a host name (no user name or
password, no IPv6 literal), an optional port, and a path, 512 bytes at
most. The line is never echoed: a link can carry a token. The log names
the host and the file, never the path or the query.

It is refused at once, with `ui: web fetch refused reason=...`, when:

| Reason | Why |
|---|---|
| `busy` | a fetch is running |
| `radio_busy` | Preferences > Wi-Fi is scanning or joining |
| `bench` | `bench` is running (both keep the heap's low-water mark) |
| `wifi_off` | Preferences > Wi-Fi is No: off means off, as for the Sync app |
| `no_network` | no network set (`wifi network`, or the panel) |
| `no_card` | no card mounted, or it was ejected |
| `url` | the URL is not one the fetch takes |
| `option` | something after the URL that is not `identity` |
| `task` | the fetch's task could not be made (no internal RAM for its stack) |

Otherwise it logs `ui: web fetch queued` and the rest happens on a task of
its own. The main loop, the screen and the buttons go on.

## What a fetch does

1. **Its own task.** `src/net/web_worker_esp32.cpp` makes a FreeRTOS task,
   "web", with 16 KB of stack on core 0, for the one fetch, and ends it
   after. The Wi-Fi worker's 6 KB is too small for a TLS handshake, and a
   task kept for the rare fetch would hold 16 KB of internal RAM all day.
2. **The radio.** When the radio is off it joins the saved network, as
   `wifi probe` does, and turns the radio off when it is done, whatever
   happened, a failed join included. When the radio is already on it is
   used and left on. While a fetch runs: a sync fails at once with
   `reason=radio_busy`, Preferences > Wi-Fi's scan or join waits (its
   status line says "Scanning…" until it runs), `bench` is refused, and the
   device does not go to sleep.
3. **The fetch** (`net::webFetch()` in `src/net/web_fetch.cpp`, the part
   later steps call): look up the name, connect, the TLS handshake for
   https, then `GET` with `Host`, `User-Agent: PxOS/1 (e-ink text reader;
   ESP32-S3)`, `Accept`, `Accept-Encoding: gzip` (or `identity`) and
   `Connection: close`. It follows up to 5 redirects (301, 302, 303, 307,
   308; a relative `Location` is taken against the URL it came from, and
   an https page may send it to http). The body is framed by
   `Content-Length`, by chunks, or by the server closing. Any other
   `Transfer-Encoding` fails.
4. **The body** goes to PSRAM, at most 2 MiB as sent. A gzipped body is
   inflated after it has all arrived, with the inflater the Reader uses for
   EPUBs, to at most 2 MiB too, its CRC checked. Any other
   `Content-Encoding` fails (`identity` asks for none).
5. **The card.** Under the card's lock, on the fetch's task: the body is
   written as `<name>.tmp`, any earlier file of that name removed, and the
   temporary one renamed, so a write cut short never leaves half a page
   under the page's name. Its sidecar, `<name>.meta`, is written the same
   way after it (below). Books and the card's copy wait for it, by
   estimate a fraction of a second for a 100 KB page and a few seconds for
   2 MiB (the device will say). A fetch that would leave less than 1 MB
   free on the card fails first.

The file's name comes from the URL asked for, not the one redirected to, so
the same link always maps to the same file: the host, then the path and
query with every run of other characters as one `-`, then `.html`, `.txt`
or `.bin` from the `Content-Type`. Longer than 96 characters, it is cut and
ends in a hash of the whole URL. `https://news.example.test/item?id=42`
gives `news.example.test-item-id-42.html`.

### The sidecar

Beside each page, `<name>.meta` keeps what the page's file does not say,
as text, a `key: value` line each after a first line `pxos-web-page 1`:

```
pxos-web-page 1
url: https://pages.example.test/story
final-url: https://pages.example.test/lamps
content-type: text/html; charset=utf-8
title: A short history of lighthouse lamps | Placeholder Notes
bytes: 2028
```

`final-url` is where the redirects ended, what the page's relative links
are read against. `content-type` gives its charset. `title` is the page's
`<title>`, read from its first 64 KB when it is HTML, for a later list of
kept pages. A reader passes over a key it does not know, so fields can be
added. A page with no sidecar (one fetched before there were sidecars, or
whose sidecar did not write) still opens, with no title and only its
absolute links. `src/web/web_pages.h` reads and writes it.

### Certificates

Every https connection checks the server's certificate chain against a set
of root certificates carried in the firmware, and its name against the
host. There is no way to skip the check.

The roots are Mozilla's, as curl publishes them
(`third_party/mozilla-ca/cacert.pem`, MPL-2.0). `scripts/make_root_bundle.py`
turns them into `src/net/root_bundle_data.cpp`, in the format ESP-IDF's
certificate bundle reads (`esp_crt_bundle`): each root's subject and public
key only, sorted by subject, 52,032 bytes for 113 roots.

At handshake time mbedTLS builds a chain from the certificates the server
sent, checking each one's signature with the key of the one above it and
the host name, then hands each certificate to this project's callback
(`src/net/root_bundle_mbedtls.cpp`). The callback checks the
certificate's dates (below), then asks `rootsVouchFor()`
(`src/net/root_bundle.h`, no mbedTLS in it) whether the roots settle it.
They do in one of two ways:

- **Signed by a root.** The chain's top certificate names a root as its
  issuer and verifies with that root's key. This is all ESP-IDF's own
  callback (`esp_crt_bundle`) does.
- **A root itself, in another form.** Some servers end the chain with a
  root's cross-signed copy: the same name and key, signed by an older root
  that has since left Mozilla's list (example.com sends SSL.com TLS ECC
  Root CA 2022 signed by AAA Certificate Services; Cloudflare's sites send
  GTS Root R4 signed by GlobalSign Root CA). Above the server's own
  certificate, a certificate whose subject name and public key are byte
  for byte a root's stands for that root, since mbedTLS has already
  checked that the certificate under it verifies with that key. Its own
  signature and dates are the older root's word and do not count, as a
  root's dates do not (the bundle carries none). A root's name with
  another key, or any other fault (the host name, an expired certificate
  under it, a signature that does not verify), still fails. ESP-IDF's
  callback looks up only the issuer of the top certificate, so it refused
  these chains (`tls_error=-12288 tls_flags=ffffffff`).

The older roots are not added to the bundle. A chain the roots do not
settle keeps mbedTLS's flags and the handshake fails with them
(`tls_error=-9984`, `tls_flags` as below). The bundle still goes to
`esp_crt_bundle` (`setCACertBundle`), whose stand-in root mbedTLS needs
before it checks a chain at all; the connection's own callback is used in
place of the one it sets. A server that sends the older root itself as
well, after the cross-signed copy, is still refused.

ESP-IDF's `esp_crt_bundle` has a bundle of its own, Mozilla's list as its
build embeds it (about 69 KB, `_binary_x509_crt_bundle_start` to `_end`),
which `esp_crt_bundle_attach()` reads only when no bundle was set. Every
connection here sets this one first, so that copy was never read. The
generated file gives those two names to this bundle (under `ESP_PLATFORM`),
so the linker no longer takes IDF's copy, and the fallback, were it ever
reached, would be this bundle too. `package.sh` checks the built image: the
two names on `net::kRootBundle` and its length, and IDF's object not in the
map.

**Dates.** The framework's mbedTLS checks no dates itself: its prebuilt
`sdkconfig` has `CONFIG_MBEDTLS_HAVE_TIME` but not
`CONFIG_MBEDTLS_HAVE_TIME_DATE`, so it never flags a certificate expired
or not yet valid. The callback does it: each certificate's notBefore and
notAfter (which mbedTLS reads either way) against the device's clock
(`certDateFlags()`), adding `0x1` (expired) or `0x200` (not yet valid). The
server's own certificate and every one under a root are checked; only a
root's own other form is let off, as above. The clock keeps the local time
the person set, with no time zone, so a certificate counts as expired
only a day after its notAfter, and as not yet valid until a day before
its notBefore.

The clock is read on the main loop when the fetch is asked for, never on
the fetch's task, and handed to it with the URL. It is used only when the
organizer vouches for it (`App::clockVouched()`): read well from the clock
chip, or set by Set Time or Set Date, at the boot or since. While the
clock is not set (the chip lost its time), or runs from the time last
saved because the chip did not answer at the boot, no dates are checked,
and the fetch's first line says `dates=unchecked`, so that a device with
no date can still load pages; an expired certificate is then not
refused. A Browser page refused for its dates alone says "Certificate out
of date" and to check the device's date ([browser.md](browser.md)).

`test_web` runs the
decisions on chains real servers sent (`test/host/fixtures/tls/`), the
dates by a pretend clock.

The Arduino core's `tools/gen_crt_bundle.py` writes an older format that
ESP-IDF 5.5 rejects, so this project has its own generator, whose output
is byte for byte what ESP-IDF 5.5.5's `gen_crt_bundle.py` makes.
`host_test.sh` checks the generated file matches the PEM
(`make_root_bundle.py --check`) and that the bundle reads as ESP-IDF's
code reads it.

To update the roots: download `https://curl.se/ca/cacert.pem` over
`third_party/mozilla-ca/cacert.pem`, note its date in that folder's
`README.md`, and run `python3 -I scripts/make_root_bundle.py`.

The framework's mbedTLS speaks TLS 1.2, not 1.3 (its `sdkconfig` turns
1.3 off), and keeps its record buffers in internal RAM, 16 KB each way.
Almost every site still takes 1.2.

### A bearer token

An API that takes a token, such as Instapaper's
([instapaper.md](instapaper.md)), is fetched with one in
`WebFetchOptions::bearer` (from `main.cpp`, `WebRequest::bearer`). The
fetch adds `Authorization: Bearer <token>`, and keeps it:

- **To TLS.** A token with an `http://` URL is refused before any
  connection, `reason=auth`, as is one a header line cannot carry (empty,
  a space or control character, more than 512 bytes).
- **To the origin.** It goes on each hop whose scheme, host and port are
  the URL's. The first redirect anywhere else (another host or port, or
  https to http) drops it, for that hop and every one after, even one that
  comes back to the host.
- **Out of every log.** The start line adds `auth=1`, each hop line
  `auth=sent` or `auth=dropped`, and nothing else says it. The request's
  bytes are wiped once written, and the service's copy after the fetch.

`WebFetchOptions::accept` replaces the `Accept` header (an API asks for
`application/json`). A fetch for an API keeps its answer in memory, not
on the card (`WebRequest::toMemory`): the done line says `file=memory`,
and the caller takes the body with `WebService::takeBody()`.

A fetch can also make its answer into a page on the web task before it is
saved, so the main loop never holds or copies it: `WebRequest::shape` is
a function given the whole body in PSRAM, which rewrites it in place and
gives the page's span and title. `WebRequest::saveAs` names the file in
place of the URL's name, and `WebRequest::pageUrl` is the address the
sidecar records (`url` and `final-url`), so the page's links are read
against it and not against the API's. Instapaper's articles are made
this way ([instapaper.md](instapaper.md#the-list-and-its-articles)). A
shape that fails ends the fetch with its reason, and nothing is saved.

### Limits

| | |
|---|---|
| Body, as sent | 2 MiB (`kWebMaxBodyBytes`), and 2 MiB inflated |
| Response head | 16 KB |
| Redirects | 5 |
| URL | 512 bytes |
| Connecting, and the handshake | 10 s each |
| Silence while reading | 15 s |
| Every hop's request and response, together | 90 s |

### Memory

The device has about 160 KB of internal RAM free when a fetch starts, and
8 MB of PSRAM with 7 MB free. A TLS fetch used to take most of the
internal RAM: on the device, a small page brought it down to 73 KB free
(65 KB with a bearer token), with the largest free block at 35 KB.
ESP-IDF's mbedTLS takes every block from internal RAM
(`CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC` in the framework's sdkconfig, which
this repository does not change). The two record buffers, about 16.7 KB
each way (`CONFIG_MBEDTLS_SSL_MAX_CONTENT_LEN` 16384 plus the record's
overhead), are a third of that on their own.

So PxOS gives mbedTLS an allocator of its own at boot
(`net::useTlsMemoryInPsram()`, `src/net/tls_memory.h`, through mbedTLS's
`mbedtls_platform_set_calloc_free()`, which the framework's
`libmbedcrypto.a` exports since its config has `MBEDTLS_PLATFORM_MEMORY`
without the compile-time macros):

- A block of 1 KB or more (`kTlsPsramFromBytes`) goes to PSRAM, or to
  internal RAM when PSRAM cannot give it (`tls_psram_misses` counts
  those). These are the record buffers, the certificates' copies and the
  handshake's state: most of the bytes.
- A smaller block goes to internal RAM, as before. These are the cipher
  and hash contexts, the big numbers' limbs (an RSA-4096 number is 512
  bytes) and the parsed names: many small blocks that the CPU and the
  hardware touch often.
- Freeing takes a block from either kind of RAM (`heap_caps_free()`, as
  ESP-IDF's own free does).
- The boot logs `ui: tls_memory psram_from=1024 on=1`.

The allocator is mbedTLS's, so it serves every user of mbedTLS on the
device: the web fetch's TLS, the Wi-Fi supplicant during a join, and a
sync session's Noise and J-PAKE. Sync's blocks are contexts and numbers,
under 1 KB, so they stay where they were.

**Why the hardware is safe with PSRAM.** The worry is the AES and SHA
accelerators, which read and write by DMA, and DMA cannot reach every
kind of memory. ESP-IDF 5.5.5's port does not rely on where mbedTLS's
blocks are. It checks each buffer it is handed, every time
(`components/mbedtls/port/aes/dma/esp_aes_dma_core.c`,
`components/mbedtls/port/sha/core/sha.c`):

- Its DMA descriptors and bounce buffers are its own allocations, with
  explicit `MALLOC_CAP_DMA` (internal) caps that the calloc hook never
  sees.
- A buffer in PSRAM is DMA-capable on the ESP32-S3
  (`SOC_PSRAM_DMA_CAPABLE`). Before DMA reads one, the driver writes the
  cache back to PSRAM (`esp_cache_msync`, C2M).
- An AES output buffer in PSRAM that is not cache-line aligned (a TLS
  record decrypted in place usually is not) is processed through internal
  DMA bounce buffers in 1,600-byte chunks
  (`esp_aes_process_dma_ext_ram`). An aligned one is cleaned from the
  cache before the DMA writes it.
- A SHA buffer DMA cannot reach is copied to internal DMA memory first.

The framework's sdkconfig has `CONFIG_MBEDTLS_HARDWARE_AES`,
`CONFIG_MBEDTLS_HARDWARE_SHA` and `CONFIG_MBEDTLS_HARDWARE_MPI` set. The
big-number accelerator copies limbs into its own registers by CPU, not by
DMA. No interrupt handler reads mbedTLS's blocks: AES's and MPI's only
signal completion. mbedTLS never runs with the cache disabled, since it
is not IRAM code.

**Speed.** PSRAM is slower than internal RAM, but most of the handshake's
time is spent elsewhere. It is about 1.7 s today, mostly the server's
signature checks, ECDHE and round trips. Those work on small numbers that
stay internal; the certificates are read from PSRAM once, in order. The
body is decrypted through the 1,600-byte bounce chunks, which costs a
copy each way, far faster than Wi-Fi delivers bytes. Expect `tls_ms` and
`body_ms` within their usual spread from one fetch to the next. A rise of
more than about 10% in `tls_ms` across several fetches of the same site
would be worth reporting. This is not measured yet.

**What stays as it was.** `malloc()` still puts a block of 4 KB or less
in internal RAM (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL`, set by Arduino's
`psramInit()` with `heap_caps_malloc_extmem_enable()`). Lowering that
limit would move every small block the whole system mallocs. That
includes the Wi-Fi driver and lwIP: with
`CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP` off, lwIP's pbufs (`mem_clib_malloc`)
and the Wi-Fi driver's `wifi_malloc` and `_malloc` are plain `malloc()`.
ESP-IDF keeps their move to PSRAM behind that option of its own, so
lowering the limit would be a Wi-Fi-in-PSRAM change through a side door,
along with every library's small blocks, some of which an interrupt or a
driver may reach. Wi-Fi's and lwIP's buffers stay in internal RAM.

## Logs

Every fetch logs, in order:

| Line | When |
|---|---|
| `ui: web fetch start host= tls=0\|1 encoding=gzip\|identity dates=checked\|unchecked [auth=1]` | the task starts; `dates` says whether certificates' dates are checked (the clock vouched for); `auth=1` with a token |
| `ui: heap when=web_before ...` | before the join |
| `ui: wifi join ok= reason= radio_ms= joined_ms= address_ms= rssi= disconnect_reason=` | a join of its own, then `ui: heap when=web_joined` |
| `ui: heap when=web_connected` | after each connection and its handshake: TLS's buffers are in use |
| `ui: web hop n= host= tls= status= reason= dns_ms= tcp_ms= tls_ms= first_byte_ms= body_ms= wire_bytes= [auth=sent\|dropped]` | each request, a redirect included; `auth=` with a token, whether this hop carried it |
| `ui: web hop n= host= tls= status=0 reason=dns\|connect\|tls dns_ms= tcp_ms= tls_ms= tls_error= tls_flags=` | a connection that failed |
| `ui: heap when=web_body` | the whole body in PSRAM |
| `ui: wifi off ms=` | after a join of its own |
| `ui: heap when=web_after` | |
| `ui: web shape ok= reason= bytes= ms=` | a `shape` run on the body, before it is saved: the page's size and the time it took |
| `ui: web fetch done ok= reason= status= redirects= encoding= chunked= join_ms= dns_ms= tcp_ms= tls_ms= first_byte_ms= body_ms= inflate_ms= wire_bytes= sent_bytes= written= tls_error= file= ms=` | the end |
| `ui: web heap start_free= low_free= most_used= stack_bytes= stack_min_free= tls_psram_most= tls_internal_most= tls_psram_misses=` | the device's task, last: internal heap before, its lowest during the fetch, and the deepest the task's stack went; then mbedTLS's own most in PSRAM and in internal RAM during the fetch, the join's included, and how many large blocks PSRAM could not give ([Memory](#memory)) |

`dns_ms`, `tcp_ms` and `tls_ms` in the done line are summed over the
hops; `first_byte_ms` is the last hop's, from the request sent to the
first byte back. `wire_bytes` counts everything received (heads, chunk
lines and the body as sent), `sent_bytes` the body as sent, and `written`
what went to the card. `file=` is the page's path, `memory` for an
answer kept in memory, or `none`. `ms` runs from the task's start, the join included.
The heap lines are the device's (`ui: heap when=` as elsewhere,
[sync.md](sync.md)); the simulator does not print them.

`reason` is `none`, or the first thing that went wrong:

| Reason | |
|---|---|
| `no_network`, `join` | no network set, or the join failed (its own line says why) |
| `url` | the URL did not parse |
| `auth` | a token with an `http://` URL, or one a header cannot carry ([A bearer token](#a-bearer-token)) |
| `dns`, `connect`, `tls` | the lookup, the TCP connection, or the handshake failed; `tls_error` is mbedTLS's code (`-1`: the handshake passed 10 s), `tls_flags` its certificate check's flags (`0x8` not trusted, `0x1` expired, `0x200` not yet valid, `0x4` the name does not match; the two dates only with `dates=checked`) |
| `send`, `timeout`, `closed` | the request could not be sent; nothing came for 15 s, or the hops passed 90 s; the server closed before the head or the body was whole |
| `head` | the response head did not parse or passed 16 KB |
| `status` | the last response was not 2xx |
| `redirects`, `location` | more than 5 redirects; a redirect with no usable `Location` |
| `chunked`, `encoding`, `gzip` | bad chunks; a transfer or content encoding the fetch does not take; a gzip body that did not inflate or failed its CRC |
| `too_large`, `no_memory` | past 2 MiB; no PSRAM for the body |
| `no_card`, `card_full`, `card_write` | no card; less than 1 MB would be left; the write failed (the card is looked at again, as a failed copy does) |

## Reading a page

`web open` opens the Browser, as `dev open browser` would, then shows the
page there: one chapter, its text set as a book's is, by Books' own
page code, with the Browser's font and preferences (the same list as
Books', kept apart), and its links underlined, which a tap follows.
The title row has Back, then the page's title, else its
site's name, then its place. It goes into the Browser's Recent list, as
any page opened there does, so it keeps its place
([browser.md](browser.md)). It logs:

| Line | When |
|---|---|
| `ui: reader web open name= bytes= meta=0\|1` | opening, with whether it has a sidecar |
| `ui: reader web page name= bytes= text= blocks= links= links_dropped= extract= charset= decoded= known= cut= ms= result=` | read from the card and parsed, each time its chapter is wanted (opening, and back from elsewhere) |
| `ui: web open refused reason=missing\|no_card\|url` | no page of that name, no card, or a URL that does not parse |

### From HTML to the Reader's blocks

`src/web/html_page.h` turns the page into the blocks an EPUB's chapter
gives (`book/epub.h`), so the Reader's layout and drawing take it as they
are. It is its own front end, not the EPUB parser's: a book's chapter is
XHTML, a web page is whatever its author wrote. It is meant to read tag
soup as a browser forgives it, cheaply, not to lay a page out:

- **Tags.** `script`, `style`, `textarea` and `title` are read as raw
  text to their end tag, so a `<` in a script is not a tag. Comments,
  doctypes and processing instructions are passed over. A `<` that starts
  no tag is text. `br`, `img`, `input` and the other void elements need no
  end tag, an end tag that closes nothing is ignored, and an element left
  open ends with its block.
- **Blocks.** Headings, paragraphs and list items (with `•` or their
  number), as the EPUB parser makes them. A table row is a block, its
  cells a space apart. Block quotes are marked, `<pre>` is kept as
  written, `<br>` is a line break. A `<p>` or `<div>` inside a link does
  not end the block, so a link wrapped around a block or two (an
  aggregator's counts, say) reads as one run.
- **Dropped always.** Scripts, styles, `head`, `noscript`, `template`,
  `svg`, `math`, frames, objects, media, canvas, form controls, and any
  element marked `hidden` or `aria-hidden="true"`. No pictures: an
  `<img>` is nothing, and a link holding only a picture is not kept.
- **Entities.** XML's, HTML 4's (Latin-1, Greek, mathematics, arrows,
  punctuation) and the HTML 5 names pages use, numeric ones (a C1 number
  read as Windows-1252's character, as browsers do), and the old names
  written without their `;` (`&amp`, `&nbsp`, `&copy`, ...). In an
  attribute, an old name followed by `=` or a letter is left as written,
  so a query's `&copy=3` stays.
- **Charsets.** The `Content-Type`'s charset, else a `<meta charset>` or
  `http-equiv` one, else UTF-8. A UTF-8 byte order mark wins. UTF-8,
  Windows-1252, ISO-8859-1 and US-ASCII (both read as Windows-1252, as
  browsers do) and ISO-8859-15 are decoded. Any other is read as UTF-8,
  with a byte that is not UTF-8 taken as Windows-1252, and the log says
  `known=0`. So a Shift_JIS or KOI8-R page shows its ASCII and little
  else. The fonts would have nothing to draw for most of those characters
  anyway ([fonts.md](fonts.md)).
- **Characters the fonts lack.** The Unicode spaces become a space, the
  narrow no-break space a no-break space, the hyphens `-`, and marks that
  draw nothing (zero-width, direction marks, emoji presentation selectors)
  are dropped. The rest is left to the fonts, which draw a Latin letter
  they lack as its base letter with a mark and anything else as an empty
  box ([reader.md](reader.md)). An emoji is a box.

### The article, cheaply

No scoring of paragraphs, as a reading mode does: three rules, from the
page's structure, with visible text counted in a first pass.

1. The page's `<main>`, or `role="main"`, when it holds at least a fifth
   of the page's text.
2. Else its largest `<article>`, when that holds half of all its
   articles' text and a fifth of the page's. A blog's front page, many
   articles of a size, fails this and goes on to the body.
3. Else the whole body.

Inside what is chosen, `nav`, `aside`, `footer` and `form` are dropped,
and the site's `<header>` too when it is the whole body. If that drops
three quarters of the text (a page wrapped in a `<form>`, a list of links
in a `<nav>`), the page is read again whole with only the "dropped
always" list left out. `extract=` in the log says which: `main`,
`article`, `body` or `all`. A link list page such as an aggregator's front
page comes through as its list, one item a story, each with its links.

### Links

Each `<a href>` with text keeps the range of its text in the chapter and
its URL, resolved against `<base href>`, else the page's `final-url`.
Kept: `http` and `https` addresses of at most 512 bytes (what a fetch
takes), without their `#fragment`, spaces and bytes past ASCII
%-escaped. Not kept, and counted in `links_dropped`: a link to a place in
the same page, `javascript:`, `mailto:` and other schemes, a link with no
text, and any past the 5,000th. A link's text is underlined, a solid line
a pixel deep, two pixels under the baseline, as wide as the text.

`src/ui/reader_links.h` gives the box of each line of a link's text on
the page shown, as the page draws it. The underline is drawn from it,
and `readerLinkAt()` finds the link at a point, or the nearest within the
reach the Browser gives it (20 px), for its taps.

### Size

A page of up to 2 MiB opens, the most a fetch keeps. A larger file in
`/pxos/web/` (copied there some other way) shows "This page is larger
than 2 MB, the most the Browser opens." Its text is cut at 2 MiB with a
line saying so, which only a page of almost nothing but text reaches.

Opening reads the whole file into PSRAM, then asks for room for its text
before parsing, so a page too big for what is left shows "There is not
enough memory to open this page." and does not stop the device. At most
it holds the file (2 MiB), its text (at most as long), its blocks and
links, and its laid-out lines, about 5 MiB at the very worst, all in
PSRAM, and the file is let go once parsed. A book's chapter is capped at
1 MB of text because a book has many and one in the middle may be
enormous. A web page is one chapter, and 2 MiB is what a fetch already
had to fit in PSRAM, so the same cap holds the whole way through rather
than a page fetched whole and then refused. On the host a 2 MiB page
parses in about 150 ms with the sanitizers on. On the chip, by estimate,
a few seconds, and a typical article of 50 to 300 KB well under one.

## Where the code is

| File | What |
|---|---|
| `src/net/web_fetch.h`, `.cpp`, `web_fetch_chunked.h` | URLs, the request, the response head, chunks, gzip, redirects: `webFetch()`, with no Arduino in it |
| `src/net/web_service.h`, `.cpp` | the radio around a fetch, and the card write through a function `main.cpp` gives it, or the answer kept in memory |
| `src/web/json.h`, `.cpp`, `src/web/instapaper.h`, `.cpp` | the JSON reader, and Instapaper ([instapaper.md](instapaper.md)) |
| `src/net/web_transport_esp32.cpp` | the device's connections: `Network.hostByName`, `NetworkClient`, and `NetworkClientSecure` with the root bundle |
| `src/net/web_worker_esp32.cpp` | the device's task |
| `src/net/tls_memory.h`, `tls_memory_esp32.cpp` | mbedTLS's allocator on the device: large blocks in PSRAM, and the counts in the `web heap` line ([Memory](#memory)) |
| `src/net/root_bundle*.{h,cpp}`, `scripts/make_root_bundle.py` | the roots, and the certificate check against them (`root_bundle_mbedtls.cpp` the device's callback) |
| `sim/web_model.cpp`, `sim/web_worker.cpp` | the simulator's sites and its worker |
| `src/web/html_page.h`, `.cpp` | a page's HTML into the Reader's blocks, its links and its title |
| `src/web/web_pages.h`, `.cpp` | the sidecar, and the pages read from the card |
| `src/ui/app_reader_web.cpp` | the Reader's page code with a web page in it: reading it from the card, its links shown |
| `src/web/web_lists.h`, `.cpp`, `src/ui/app_browser.cpp` | the Browser ([browser.md](browser.md)) |
| `src/ui/reader_links.h`, `.cpp` | where a page's links are drawn, for the underline and for taps |
| `test/host/test_web.cpp`, `test/host/web_pages.h`, `test/host/fixtures/tls/` | the fetch's host tests, the placeholder pages they and the simulator share, and real servers' certificates for the certificate check |
| `test/host/test_web_page.cpp`, `test/host/test_ui_web.h` | the host tests for reading a page, in tag soup written for them, and the Browser with one open |

The https connection is made in two steps so the log can tell them apart:
TCP first with the handshake held back (`setPlainStart()`), then the
handshake. `NetworkClientSecure::startTLS()` drops mbedTLS's error, so the
transport's own subclass calls the handshake and keeps the error and the
certificate check's flags.

## In the simulator

`sim/web_model.cpp` serves made-up sites under `.test` names on the
simulator's clock (a lookup 25 ms, a connection 45, a handshake 850, the
first byte 150): `https://pages.example.test/article` (gzipped when asked),
`/chunked`, `http://pages.example.test/old` (301 to https), `/moved` (a
relative redirect), `/loop`, `/missing` (404), `/huge`, `/brotli`,
`/notes.txt`, `/links` (a list of links, as an aggregator's front page),
`/lamps` (an article with links), `/item?id=101` (the same article, the
list's first link), `/story` (a redirect to `/lamps`),
`https://expired.example.test/` (a certificate that fails),
`https://slow.example.test/` (connects, then silence),
`https://www.instapaper.com/api/2/me` (Instapaper's check, for a
placeholder token, [instapaper.md](instapaper.md)), and any other name
fails to resolve. The scenarios `ui-web-fetch` and
`ui-web-fetch-no-network` run every one, and `ui-web-open` fetches the
list and the article and opens them in the Browser. `sim_test.sh` checks
the pages and their sidecars on the card and that no log line holds a
path, the password or the network's name.

## What to try on the device

With the card in, the network set (`wifi network`, `wifi password`, or
Preferences > Wi-Fi), and the serial monitor open:

1. `web status`: `busy=0 radio=off`.
2. `web fetch https://example.com/`: a join, one hop with `status=200`,
   `wifi off`, then `done ok=1` and `file=/pxos/web/example.com.html`.
   Note `join_ms`, `tls_ms`, `first_byte_ms` and the `web heap` line's
   `most_used` and `stack_min_free`.
3. `web fetch https://hckrnews.com/`, then the same with ` identity`:
   compare `wire_bytes`, `body_ms` and `inflate_ms`. On the card the two
   files are the same name, the second over the first.
4. An article linked from it, by its full URL: `done ok=1`, and the file on
   the card opens on the Mac as the page.
5. `web fetch http://hckrnews.com/`: a redirect to https, `redirects=1`.
6. `web fetch https://expired.badssl.com/` (with the clock set, so the
   start line says `dates=checked`) and
   `https://wrong.host.badssl.com/`: `reason=tls`, with `tls_flags` 0x1
   and 0x4. `https://untrusted-root.badssl.com/`: 0x8. None writes a file.
7. While a fetch runs: tap through the launcher (it should not stall), and
   type `sync <address>`: `reason=radio_busy`.
8. Take the card out and fetch: `reason=card_write`, the card looked at
   again, and the next fetch refused with `no_card`.
9. `web list`: each page fetched, `meta=1`.
10. `web open https://hckrnews.com/` (or by its name from `web list`):
    the Browser shows the stories as a list, each with its counts and its
    title underlined. Note the `reader web page` line's `ms`, `links` and
    `extract=`, and `ui: heap when=reader_chapter`.
11. Fetch an article from it and `web open` its URL: the article without
    the site's menu or sidebar, `extract=main` or `article` on most sites.
    Turn its pages, go Home and back (the page again, at its place).
    Books' library still lists books only. The Browser's own steps are
    in [browser.md](browser.md).
12. A large page, for the time to read it: `web fetch` a long Wikipedia
    article, then `web open` it, and note `ms` and the heap line.
13. A page in an old charset, if one comes to hand: `charset=` and
    `decoded=windows-1252`.
14. Memory ([Memory](#memory)): at boot, `ui: tls_memory psram_from=1024
    on=1`. For each fetch, the `web heap` line's `tls_psram_most` should
    be the larger of its two counts, with `tls_psram_misses=0`. `low_free`
    and `web_connected`'s `free` and `largest` should be higher than
    before, by about `tls_psram_most`.

What only the device can show: whether the handshake fits in internal RAM
beside everything else (`web_connected`'s `free` and `largest`, and
`most_used`), how deep the task's stack goes, how long a handshake takes
on this chip, the card's write time for a large page, whether any site
needs a root that is not in the bundle, how long the chip takes to read and
parse a page (the `reader web page` line's `ms`), and how the underline
reads on the panel.
