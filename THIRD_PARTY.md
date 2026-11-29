# Third-party code

| Component | Where | License |
|---|---|---|
| FreeInk SDK, four libraries at `de19f15` | `third_party/freeink-sdk/` (vendored, unmodified; `VENDORED.md` lists the paths and any local patches) | MIT. See its `LICENSE` and `NOTICE`, which also carry the upstream MIT notice it derives from. |
| Arduino-ESP32 core 3.3.11 | downloaded into `.pio-core/` | LGPL-2.1-or-later (package metadata) |
| ESP-IDF 5.5.5 prebuilt libs | downloaded into `.pio-core/` | The package metadata says LGPL-2.1-or-later. Upstream ESP-IDF is Apache-2.0. Not checked file by file. |

The firmware binary links FreeInk, Arduino-ESP32, and ESP-IDF code. Anyone
distributing a binary needs to ship their notices with it.

The 5x7 glyphs in `src/probe/render.cpp` are original to this project.

`src/probe/geometry.h` restates two small coordinate formulas so the host
tests can check them: the touch mounting transform from FreeInk's
`InputManager` (MIT, vendored above), and the Portrait rotation from
CrossPoint Reader's `GfxRenderer` (MIT, Copyright (c) 2025 CrossPoint Reader
organization). No other CrossPoint code is used.

The simulator's stand-ins in `sim/include/` restate the declarations of the
FreeInk calls the firmware makes (the `TouchPoint` and `TouchSnapshot` types
and method signatures), and `sim/sim.cpp` restates `pollGt911`'s touch
transform and `mapTouchAxis`, all from FreeInk at `de19f15` (MIT). The
simulator's script grammar follows crosspoint-simulator (MIT). No code was
copied from it.

TernOS (GPL-2.0) was read for reference and no code was taken from it.
