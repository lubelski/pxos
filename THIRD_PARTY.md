# Third-party code

| Component | Where | License |
|---|---|---|
| FreeInk SDK, four libraries at `de19f15` | `third_party/freeink-sdk/` (vendored, unmodified; `VENDORED.md` lists the paths and any local patches) | MIT. See its `LICENSE` and `NOTICE`, which also carry the upstream MIT notice it derives from. |
| Arduino-ESP32 core 3.3.11 | downloaded into `.pio-core/` | LGPL-2.1-or-later (package metadata) |
| ESP-IDF 5.5.5 prebuilt libs | downloaded into `.pio-core/` | The package metadata says LGPL-2.1-or-later. Upstream ESP-IDF is Apache-2.0. Not checked file by file. |
| mbedTLS 3.6.6, the files sync's pairing and sealed sessions compile | `third_party/mbedtls/` (vendored, unmodified; `VENDORED.md` lists them, `pxos_mbedtls_config.h` is this project's) | Apache-2.0 (mbedTLS is dual-licensed Apache-2.0 or GPL-2.0-or-later; used here under Apache-2.0). See its `LICENSE`. Built into the host tests, the simulator and the desktop library; the firmware uses ESP-IDF's own build of the same version. |
| Mozilla's root certificates, as curl publishes them (data as of 2026-12-03) | `third_party/mozilla-ca/cacert.pem` (vendored, unmodified; `VENDORED.md`), compiled by `scripts/make_root_bundle.py` into `src/net/root_bundle_data.cpp` | MPL-2.0. The firmware carries each root's subject and public key, for the web fetch's certificate check ([docs/web.md](docs/web.md#certificates)). |
| Public HTTPS servers' certificates (fetched 2026-12-26) | `test/host/fixtures/tls/` (`README.md` there) | Public certificates, as the servers send them to anyone who connects; host test data only, not in the firmware. |
| Lua 5.4.9, its core and four libraries | `third_party/lua/` (vendored, patched; `VENDORED.md` lists the patches and what is left out) | MIT. See its `LICENSE`. Built into the firmware, the host tests and the simulator. |
| JPEGDEC (Larry Bank, BitBank Software) at `ff585f2`, the Reader's JPEG decoder | `third_party/jpegdec/` (vendored, two patches from CrossPoint Reader; `VENDORED.md` lists the files and the patches) | Apache-2.0. See its `LICENSE`. The patches are CrossPoint Reader's (MIT, Copyright (c) 2025 CrossPoint Reader organization). Built into the firmware, the host tests and the simulator. |
| PNGdec (Larry Bank, BitBank Software) at `24c7bf7`, the Reader's PNG decoder, with the copy of zlib 1.2.11's inflate it carries | `third_party/pngdec/` (vendored, unmodified; `VENDORED.md` lists the files) | Apache-2.0 for PNGdec; see its `LICENSE`. The zlib license for the zlib files (Copyright (C) 1995-2017 Jean-loup Gailly and Mark Adler), whose text is at the top of `src/zlib.h`. Built into the firmware, the host tests and the simulator. |

The firmware binary links FreeInk, Arduino-ESP32, ESP-IDF, Lua, JPEGDEC
and PNGdec (with zlib's inflate) code, and carries data from Mozilla's root
certificates. Anyone distributing a binary needs to ship their notices with it.

The desktop programs in `desktop/` (Rust) use crates from outside this
project for pairing and sealed sessions only (`desktop/Cargo.lock` pins
them): snow (the Noise framework) and the RustCrypto crates it and the
library use (aes, aes-gcm, ghash, polyval, sha2, hkdf, hmac, digest and
their helpers), curve25519-dalek, subtle and getrandom, all MIT or
Apache-2.0 except curve25519-dalek and subtle (BSD-3-Clause); and, to
build the vendored mbedTLS, cc (MIT or Apache-2.0). A binary of the
desktop programs carries their notices with mbedTLS's.

The 5x7 glyphs in `src/probe/render.cpp` are original to this project.

The pixel fonts, the Classic, Thin and Compact families and the display digits
(`fonts/`, compiled into `src/ui/font_data*.cpp` by
`tools/fonts/fontc.cpp`, first drawn by `tools/fonts/draw_glyphs.py`), are
original to this project and under its MIT License. Their metrics follow
the published sizes of Palm OS's system fonts, tripled; their glyphs were
drawn new. No Palm, Sony or HandEra font data or screenshot of their fonts
was opened, traced or copied ([docs/fonts.md](docs/fonts.md)).

Until 2026-12-01 the UI drew Inter 4.1 (SIL Open Font License 1.1),
rasterized by a host tool that used stb_truetype (vendored) and FreeType
(downloaded). All three are gone from the source, and no Inter glyphs are
in the firmware.

The sleep pictures in `src/picture/sleep/` (WxOS's, and PxOS's when
chosen) are three works in the public
domain, by makers who died more than 100 years ago (Hokusai, Hiroshige and
Aubrey Beardsley), dithered to 1 bit from reproductions Wikimedia Commons
marks as public domain. `src/picture/sleep/SOURCES.md` gives each one's title,
year, page and licence. The patterns beside them are drawn by this
project's code.

The organizer's icons in `src/ui/icons.cpp`
are original drawings from the project's Figma design. No Palm OS bitmaps,
fonts, logos or names are used.

`src/probe/geometry.h` restates two small coordinate formulas so the host
tests can check them: the touch mounting transform from FreeInk's
`InputManager` (MIT, vendored above), and the Portrait rotation from
CrossPoint Reader's `GfxRenderer` (MIT, Copyright (c) 2025 CrossPoint Reader
organization). Beyond that, two of CrossPoint's patches to JPEGDEC are
applied to the vendored copy (`third_party/jpegdec/VENDORED.md`), and the
Reader finds a book's cover the way CrossPoint's `Epub` does (the
`<meta name="cover">` item, then `cover-image`, then the guide's cover
page), written here. No other CrossPoint code is used.

The simulator's stand-ins in `sim/include/` restate the declarations of the
FreeInk calls the firmware makes (the `TouchPoint` and `TouchSnapshot` types,
the `BTN_*` constants, and method signatures, including the grayscale calls)
and of Arduino-ESP32's `Preferences` (LGPL-2.1-or-later, signatures only), and `sim/sim.cpp` restates `pollGt911`'s touch
transform and `mapTouchAxis`, all from FreeInk at `de19f15` (MIT). The
simulator's script grammar follows crosspoint-simulator (MIT). No code was
copied from it.

`src/power/power.h` restates, as facts, the CW2017 battery gauge's
register addresses, the meaning of its profile flag and the VCELL scale
(`(raw x 5 + 8) >> 4` mV) as FreeInk's `BatteryMonitor` reads them
(upstream `libs/hardware/BatteryMonitor`, MIT, at `57cd928`, not
vendored). No code was copied from it. FreeInk's 80-byte BATINFO battery
profile for this cell is not used: FreeInk says it was recovered from the
stock firmware, and nothing taken from the stock firmware image is in
this project (docs/power.md, "The battery").

`src/power/board.cpp` drives the frontlight from FreeInk's X4 Pro profile
(vendored, MIT), and follows the approach FreeInk's `FrontlightManager`
(upstream `libs/hardware/FrontlightManager`, MIT, at `57cd928`, not
vendored) describes: a warm and cool pair sharing one total duty, and the
pins detached from the PWM, driven to the LEDs' off level and held through
sleep. No code was copied from it.

TernOS (GPL-2.0) was read for reference and no code was taken from it.
