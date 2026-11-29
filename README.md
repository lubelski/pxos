# x4-pro-organizer

Firmware for the Xteink X4 Pro e-ink device, heading toward a Palm-inspired
organizer: Calendar, Contacts, Tasks, and Memos. It takes ideas from Palm, but
it does not aim to run Palm binaries.

The current stage is bring-up. The firmware is a portrait touch probe: five
numbered tap targets that check how touch coordinates line up with the screen
([docs/touch-probe.md](docs/touch-probe.md)). It uses the board profile, panel
driver, and touch driver from the
[FreeInk SDK](https://github.com/Free-Ink/freeink-sdk), vendored at a pinned
commit in `third_party/freeink-sdk/` (see its `VENDORED.md`).

- Build: `./scripts/build.sh`. Details in [docs/build.md](docs/build.md).
- Host tests for the probe: `./scripts/host_test.sh`.
- Headless simulator, scripted taps and screenshots with no device:
  `./scripts/sim_test.sh`. See [docs/simulator.md](docs/simulator.md).
- Decisions and offline findings: [docs/dev-journal.md](docs/dev-journal.md).
  Hardware observations: [docs/hardware-journal.md](docs/hardware-journal.md).
- Hardware assumptions and the flashing procedure:
  [docs/x4-pro-bringup.md](docs/x4-pro-bringup.md).
- Licenses of bundled code: [THIRD_PARTY.md](THIRD_PARTY.md).

## Hardware

The Xteink X4 Pro is an ESP32-S3 device (16 MB flash, 8 MB PSRAM, 800x480
e-paper panel, GT911 touch). It is a different device from the ESP32-C3
Xteink X4. Firmware for the X4 does not run on the Pro.

## Status

Hello world and the portrait touch probe have run on one X4 Pro, with the
stock firmware retained in `app0` and the probe in `app1`. Two hardware touch
passes scored 5/5; the owner confirmed the layout and crosshair alignment.
The headless simulator runs the same application and rendering code, with
scripted tests and PNG screenshots. See the journals above for evidence and
limitations.

This is experimental bring-up firmware, not a finished organizer. Do not
assume another unit has the same partition layout or panel controller. Take
and verify a full stock backup before following the flashing procedure.

## License

A license for this project's original code has not been selected yet. Public
source availability does not itself grant an open-source license. Third-party
components retain their respective licenses; see [THIRD_PARTY.md](THIRD_PARTY.md).
