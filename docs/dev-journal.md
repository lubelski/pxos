# Development journal

Decisions and offline findings, newest last. Hardware observations go in
the [hardware journal](hardware-journal.md), not here. Nothing in this file
is hardware evidence.

## 2026-11-29: Headless simulator (branch `opus/headless-simulator`)

Goal: run the portrait touch probe on the Mac with scripted taps, saved
screens, and checked results, from the firmware's own code. Setup, commands,
and limits are in [simulator.md](simulator.md).

**Decision: host stand-ins for the SDK headers, not crosspoint-simulator.**
The reference simulator implements CrossPoint's `HalGPIO`/`HalDisplay`, and
its `.cpp` files need CrossPoint's `GfxRenderer`, logging, and network headers
to compile. Its `EInkDisplay` and `InputManager` are empty stubs. This
firmware calls FreeInk's `EInkDisplay` and `InputManager` directly, and SDL2
is not installed. The project took its script grammar and coordinate
convention and wrote stand-ins for the headers the firmware calls. Evidence
with file names is in [simulator.md](simulator.md#why-not-crosspoint-simulator).

**Decision: compile `src/main.cpp` itself, unchanged.** The alternative was
to move the loop logic into a pure module first. Compiling the real file
keeps one copy of the arming, refresh, and log logic, at the cost of
stand-ins that match each SDK call's signature. No firmware source changed
for the simulator.

**Decision: FreeInk's real `BoardConfig.h` on the host.** It compiles with
three small stub headers, so the touch profile the simulated firmware reads
is the SDK's own `XTEINK_X4_PRO`, not a copy.

**Decision: virtual time.** The clock moves only on `delay()` and on a
simulated refresh, which blocks for the durations measured on the unit
(1612 ms full, 596 ms fast). Runs are deterministic, so log lines can be
matched exactly, including timing fields.

**Finding: a second finger during a fast refresh is merged, not
rejected.** Reproduced in the `tap-during-refresh` case. If tap 1 lifts and
a second finger lands within the 596 ms refresh, the first poll afterwards
still sees a contact, so FreeInk's driver reports no release and no press.
The second tap produces no `tap` or `ignored` line, only an `up` whose
`last_raw` is the second finger. Believed from reading `pollGt911` at
`de19f15` and reproduced in simulation. Not observed on the device.

**Finding: the host-test check count depends on the PNG folder.**
`test_probe` reports 432,191 checks without a folder argument and 432,204
with one (13 checks on the screen writes). This explains the "slightly
different count" noted in the hardware journal for 2026-11-29. Checked by
running the test from `db0e66e` both ways.

**Change to the host tests.** The PNG writer moved from
`test/host/test_probe.cpp` into `test/host/portrait_png.h` so the simulator
writes the same bytes. The 4 reference screens are byte-identical before and
after.

Verified offline on this branch:

- `scripts/sim_test.sh`: 6 cases and 12 further checks pass. 5 simulator
  screens equal the host test's renders byte for byte.
- `scripts/host_test.sh`: 432,204 checks, 0 failures.
- `scripts/build.sh` from a clean `.pio/build`: firmware builds with 0
  warnings, 412,936 bytes flash and 26,456 bytes static RAM, the same as
  before. `esptool image-info` reports a valid checksum and hash.
- No device access was performed; the attached reader was left on its verified touch-probe firmware.

## 2026-11-29: Simulator input validation (review of `25f8f00`)

Coordinator review of `25f8f00` found that `parseUint` in `sim/sim.cpp`
used `std::stoul` and cast the result to `uint32_t`. A value past 32 bits
either threw (uncaught, exit 134) or wrapped, and a TAP coordinate of
4,294,967,295 narrowed to `int` -1, which passed the upper-bound-only
screen check.

**Fix.** `parseUint` now accumulates digits in 64 bits and rejects anything
past 2^32 - 1. TAP coordinates are checked against the portrait size before
the cast to `int`. The due time (segment start + `<ms>`) and release time
(due + hold) are summed in 64 bits and exit 2 if they pass 2^32 - 1 ms.
`--max-ms` is capped at 2^31 - 1 so the clock cannot wrap before the max-ms
check fires. Limits are documented in `sim/sim.cpp` and `simulator.md`.

**Tests.** `scripts/sim_test.sh` gained 16 CLI cases that check the exit
code and the stderr message: malformed, negative, and oversized numbers in
TAP, HOME, `<ms>`, `--max-ms`, and `--wait-timeout-ms`, taps off each edge,
due and release overflow, an invalid WAIT regex (exit 2), a WAIT timeout
(exit 1), and a run with no QUIT (exit 3).

Verified offline:

- `scripts/sim_test.sh`: the 6 cases, 12 further checks, and 16 CLI cases
  pass.
- The same script against the `25f8f00` `sim.cpp` fails 7 of the 16 CLI
  cases (exits 0, 3, or 134 where 2 is expected), so the tests catch the
  reported bug.
- `scripts/build.sh`: firmware builds with no warnings or errors. The
  firmware does not compile `sim/`, so this only confirms nothing else moved.
- No device access was performed. No window was opened.

## 2026-11-29: Coordinator verification

- Independently rebuilt the embedded firmware after the simulator integration, then reran the simulator suite. Both succeeded.
- Inspected the generated successful-pass PNG: upright portrait layout, five filled targets with crosshairs, HITS 5/5, MAP OK, FIT S-Y.
- Reviewed the host runner and test script, requested the input-validation fix above, and independently reran the complete suite at `e50d324`: all 6 scenarios, 12 comparison/count checks and 16 negative CLI tests passed.
- Five simulator screenshots match the existing host-rendered reference images byte for byte. This checks shared software rendering, not physical panel appearance.
- The simulator is headless only today. It supports the agent development/test/screenshot loop; it is not an interactive desktop app or CPU/peripheral emulator.
- The rapid-tap/refresh finding remains an inference from the driver and simulator, not a device result. Preserve that distinction when summarizing it.
- At completion of this verification, source was committed locally and publication/license choices were pending.

## 2026-11-29: Public source publication

The owner authorized publication as `lubelski/x4-pro-organizer` on GitHub.
The initial public change is a snapshot of the verified source and journals,
not a push of the exploratory local history. Earlier abbreviated commit IDs
in these journals identify local development milestones and may not resolve
in public history.

Reviewed the tracked-file inventory and prior history for private device
state. No raw flash backups, device identifiers, credentials, or session
logs are included. Replaced a local checkout path with its upstream URL and
updated the README to reflect the verified hardware touch test. The source
license remains unselected; public visibility is not an implicit license grant.

Source code, tests and pinned SDK are unchanged from the verified simulator
branch. Publication goes through a task branch and pull request; no direct
push to the default branch.

## 2026-11-29: Vendored FreeInk SDK and one shared toolchain

Two problems with working in git worktrees. A worktree with the FreeInk
submodule checked out could not be removed with `git worktree remove`, even
after `git submodule deinit`, so finished worktrees piled up. And each
worktree that ran `build.sh` downloaded its own 5.4 GB PlatformIO toolchain.

The owner chose to vendor the SDK code, documented. `third_party/freeink-sdk/`
now holds the four libraries the firmware links (`BoardConfig`,
`XteinkDetect`, `InputManager`, `FreeInkDisplay`, without their `test/`
folders) and the SDK's `LICENSE` and `NOTICE`, unchanged, at the same commit
the submodule pinned (`de19f15`). About 1.3 MB instead of the 42 MB SDK.
`VENDORED.md` there records the upstream, commit, paths, and local patches
(none). `scripts/update-vendored-freeink-sdk.sh COMMIT` produced the tree and
is how it changes from now on. `package.sh` reads the SDK commit for
`MANIFEST.txt` from `VENDORED.md`.

`InputManager.cpp` includes `<Logging.h>`, which the SDK has only under test
stubs. It does so only under `FREEINK_TOUCH_TMA525C`, `FREEINK_DEVICE_EEGO_A4`,
and GT911 with `FREEINK_GT911_INT_WAKE`. None is on for the X4 Pro, and the
build succeeds without one.

In a worktree, `build.sh` now links the main checkout's `.pio-core/` (found
through `git rev-parse --git-common-dir`) and points `PLATFORMIO_CORE_DIR` at
it. See "Worktrees share one toolchain" in `build.md`.

Verified offline:

- `sim_test.sh` and `host_test.sh` pass.
- `build.sh` succeeds from a worktree, installing the toolchain only into the
  main checkout's `.pio-core/` (5.4 GB).
- Against a build of the parent commit with the submodule, using the same
  toolchain: `bootloader.bin` and `partitions.bin` are identical,
  `firmware.bin` differs in 67 bytes (the build time string, the ELF SHA-256
  in the app descriptor, and the trailing checksum and hash, as described in
  "Reproducibility"), and the disassembly of `firmware.elf` is identical.
- A fresh worktree of the branch ran the simulator and the build with the
  shared toolchain, and `git worktree remove` then removed it without force.
- No device access was performed.
