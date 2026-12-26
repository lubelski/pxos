# Web fetch

`web fetch <url>` over serial fetches one page over HTTPS or HTTP and
writes its body to the card, in `/pxos/web/`. It is the first step toward
a small text browser on the device, with no proxy: the page comes straight
from the site, over the device's own Wi-Fi and TLS. Later steps read the
file (HTML to text, links, a reading view) and keep pages to read later,
so a page read twice costs one fetch. This step has no screen of its own.

**It has not run on the device yet.** The host tests and the simulator
cover everything but the radio, the TLS handshake and the card's own
timing. What to try on the device is at the end.

## The command

| Command | Does |
|---|---|
| `web fetch <url>` | fetches the page, asking for gzip, and writes it to `/pxos/web/` |
| `web fetch <url> identity` | the same, asking for the page uncompressed |
| `web status` | `ui: web status busy=0\|1 radio=on\|off` |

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
   under the page's name. The Reader and the card's copy wait for it, by
   estimate a fraction of a second for a 100 KB page and a few seconds for
   2 MiB (the device will say). A fetch that would leave less than 1 MB
   free on the card fails first.

The file's name comes from the URL asked for, not the one redirected to, so
the same link always maps to the same file: the host, then the path and
query with every run of other characters as one `-`, then `.html`, `.txt`
or `.bin` from the `Content-Type`. Longer than 96 characters, it is cut and
ends in a hash of the whole URL. `https://news.example.test/item?id=42`
gives `news.example.test-item-id-42.html`.

### Certificates

Every https connection checks the server's certificate chain against a set
of root certificates carried in the firmware, and its name against the
host. There is no way to skip the check.

The roots are Mozilla's, as curl publishes them
(`third_party/mozilla-ca/cacert.pem`, MPL-2.0). `scripts/make_root_bundle.py`
turns them into `src/net/root_bundle_data.cpp`, in the format ESP-IDF's
certificate bundle reads (`esp_crt_bundle`): each root's subject and public
key only, sorted by subject, 52,032 bytes for 113 roots. The check at
handshake time finds the root by the issuer of the chain's last
certificate and verifies that certificate's signature with the root's key.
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

## Logs

Every fetch logs, in order:

| Line | When |
|---|---|
| `ui: web fetch start host= tls=0\|1 encoding=gzip\|identity` | the task starts |
| `ui: heap when=web_before ...` | before the join |
| `ui: wifi join ok= reason= radio_ms= joined_ms= address_ms= rssi= disconnect_reason=` | a join of its own, then `ui: heap when=web_joined` |
| `ui: heap when=web_connected` | after each connection and its handshake: TLS's buffers are in use |
| `ui: web hop n= host= tls= status= reason= dns_ms= tcp_ms= tls_ms= first_byte_ms= body_ms= wire_bytes=` | each request, a redirect included |
| `ui: web hop n= host= tls= status=0 reason=dns\|connect\|tls dns_ms= tcp_ms= tls_ms= tls_error= tls_flags=` | a connection that failed |
| `ui: heap when=web_body` | the whole body in PSRAM |
| `ui: wifi off ms=` | after a join of its own |
| `ui: heap when=web_after` | |
| `ui: web fetch done ok= reason= status= redirects= encoding= chunked= join_ms= dns_ms= tcp_ms= tls_ms= first_byte_ms= body_ms= inflate_ms= wire_bytes= sent_bytes= written= tls_error= file= ms=` | the end |
| `ui: web heap start_free= low_free= most_used= stack_bytes= stack_min_free=` | the device's task, last: internal heap before, its lowest during the fetch, and the deepest the task's stack went |

`dns_ms`, `tcp_ms` and `tls_ms` in the done line are summed over the
hops; `first_byte_ms` is the last hop's, from the request sent to the
first byte back. `wire_bytes` counts everything received (heads, chunk
lines and the body as sent), `sent_bytes` the body as sent, and `written`
what went to the card. `ms` runs from the task's start, the join included.
The heap lines are the device's (`ui: heap when=` as elsewhere,
[sync.md](sync.md)); the simulator does not print them.

`reason` is `none`, or the first thing that went wrong:

| Reason | |
|---|---|
| `no_network`, `join` | no network set, or the join failed (its own line says why) |
| `url` | the URL did not parse |
| `dns`, `connect`, `tls` | the lookup, the TCP connection, or the handshake failed; `tls_error` is mbedTLS's code (`-1`: the handshake passed 10 s), `tls_flags` its certificate check's flags (`0x8` not trusted, `0x1` expired, `0x4` the name does not match) |
| `send`, `timeout`, `closed` | the request could not be sent; nothing came for 15 s, or the hops passed 90 s; the server closed before the head or the body was whole |
| `head` | the response head did not parse or passed 16 KB |
| `status` | the last response was not 2xx |
| `redirects`, `location` | more than 5 redirects; a redirect with no usable `Location` |
| `chunked`, `encoding`, `gzip` | bad chunks; a transfer or content encoding the fetch does not take; a gzip body that did not inflate or failed its CRC |
| `too_large`, `no_memory` | past 2 MiB; no PSRAM for the body |
| `no_card`, `card_full`, `card_write` | no card; less than 1 MB would be left; the write failed (the card is looked at again, as a failed copy does) |

## Where the code is

| File | What |
|---|---|
| `src/net/web_fetch.h`, `.cpp`, `web_fetch_chunked.h` | URLs, the request, the response head, chunks, gzip, redirects: `webFetch()`, with no Arduino in it |
| `src/net/web_service.h`, `.cpp` | the radio around a fetch, and the card write through a function `main.cpp` gives it |
| `src/net/web_transport_esp32.cpp` | the device's connections: `Network.hostByName`, `NetworkClient`, and `NetworkClientSecure` with the root bundle |
| `src/net/web_worker_esp32.cpp` | the device's task |
| `src/net/root_bundle*.{h,cpp}`, `scripts/make_root_bundle.py` | the roots |
| `sim/web_model.cpp`, `sim/web_worker.cpp` | the simulator's sites and its worker |
| `test/host/test_web.cpp`, `test/host/web_pages.h` | the host tests and their placeholder page |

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
`/notes.txt`, `https://expired.example.test/` (a certificate that fails),
`https://slow.example.test/` (connects, then silence), and any other name
fails to resolve. The scenarios `ui-web-fetch` and
`ui-web-fetch-no-network` run every one, and `sim_test.sh` checks the
pages on the card and that no log line holds a path, the password or the
network's name.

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
6. `web fetch https://expired.badssl.com/` and
   `https://wrong.host.badssl.com/`: `reason=tls`, with `tls_flags` 0x1
   and 0x4. `https://untrusted-root.badssl.com/`: 0x8. None writes a file.
7. While a fetch runs: tap through the launcher (it should not stall), and
   type `sync <address>`: `reason=radio_busy`.
8. Take the card out and fetch: `reason=card_write`, the card looked at
   again, and the next fetch refused with `no_card`.

What only the device can show: whether the handshake fits in internal RAM
beside everything else (`web_connected`'s `free` and `largest`, and
`most_used`), how deep the task's stack goes, how long a handshake takes
on this chip, the card's write time for a large page, and whether any site
needs a root that is not in the bundle.
