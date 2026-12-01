# Third-party code

| Component | Where | License |
|---|---|---|
| FreeInk SDK, four libraries at `de19f15` | `third_party/freeink-sdk/` (vendored, unmodified; `VENDORED.md` lists the paths and any local patches) | MIT. See its `LICENSE` and `NOTICE`, which also carry the upstream MIT notice it derives from. |
| Inter 4.1, Regular, Medium, SemiBold and Bold | rasterized into `src/ui/fonts.cpp` by `tools/fontgen.cpp`; the font files are downloaded by `scripts/generate_fonts.sh`, not committed | SIL Open Font License 1.1. Copyright (c) 2016 The Inter Project Authors. License text in `third_party/inter/LICENSE.txt`. |
| stb_truetype 1.26 | `third_party/stb/stb_truetype.h` (vendored, unmodified, from nothings/stb at `f58f558`); used only by the host tool `tools/fontgen.cpp`, not linked into the firmware | MIT or public domain (Unlicense), at the user's choice. Notice at the end of the file. |
| FreeType 2.13.3 | downloaded and built by `scripts/generate_fonts.sh` into `.pio/fonts/`, not committed; used only by the host tool `tools/fontgen.cpp` to make the Hinted launcher label glyphs, not linked into the firmware | The FreeType License (FTL), chosen from its FTL or GPL-2.0 dual license. Portions of this software are copyright (c) 2024 The FreeType Project (https://freetype.org). All rights reserved. |
| Arduino-ESP32 core 3.3.11 | downloaded into `.pio-core/` | LGPL-2.1-or-later (package metadata) |
| ESP-IDF 5.5.5 prebuilt libs | downloaded into `.pio-core/` | The package metadata says LGPL-2.1-or-later. Upstream ESP-IDF is Apache-2.0. Not checked file by file. |

The firmware binary links FreeInk, Arduino-ESP32, and ESP-IDF code. Anyone
distributing a binary needs to ship their notices with it.

The 5x7 glyphs in `src/probe/render.cpp` are original to this project.

The Palm-like 3x pixel fonts (`fonts/palm3x/`, compiled into
`src/ui/palm3x_fonts.cpp` by `tools/palm3x/fontc.cpp`, first drawn by
`tools/palm3x/draw_glyphs.py`) are original to this project and under its
MIT License. Their metrics follow the published sizes of Palm OS's system
fonts, tripled; their glyphs were drawn new. No Palm, Sony or HandEra font
data was opened, traced or copied ([docs/fonts.md](docs/fonts.md)).

FreeType is used under the FTL only, not the GPL. Its output, the Hinted
glyph bitmaps in `src/ui/fonts.cpp`, is data drawn from Inter's outlines;
no FreeType code is in the firmware or the simulator. The credit line above
is the one the FTL asks for in a product's documentation.

The firmware binary carries Inter's glyphs as bitmaps, so a binary
distribution should carry Inter's copyright notice and the OFL text
(`third_party/inter/LICENSE.txt`). (No screen draws Inter since
2026-12-01; it stays in the source until it is removed, and the linker
may already leave its unused glyphs out of the binary.) The organizer's icons in `src/ui/icons.cpp`
are original drawings from the project's Figma design. No Palm OS bitmaps,
fonts, logos or names are used.

`src/probe/geometry.h` restates two small coordinate formulas so the host
tests can check them: the touch mounting transform from FreeInk's
`InputManager` (MIT, vendored above), and the Portrait rotation from
CrossPoint Reader's `GfxRenderer` (MIT, Copyright (c) 2025 CrossPoint Reader
organization). No other CrossPoint code is used.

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
