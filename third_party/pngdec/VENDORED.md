# Vendored PNGdec

Larry Bank's PNG decoder, which the Reader uses for pictures in books
(`src/picture/`, [docs/reader.md](../../docs/reader.md#covers)), with the
copy of zlib's inflate it carries. Copied from upstream unchanged.
`src/picture/codec_png.cpp` includes `src/PNGdec.cpp` with
`PNG_MAX_BUFFERED_PIXELS` set, so every build gets the same line buffer from
the one translation unit; the zlib files compile on their own (the firmware
through `platformio.ini`, the host tests and the simulator through
`scripts/build_picture_codecs_host.sh`).

- Upstream: https://github.com/bitbank2/PNGdec
- Commit: `24c7bf759430f8a16993d05fe230093b827e480a` (2026-11-23)
- License: Apache-2.0 for PNGdec. See `LICENSE` in this folder. The zlib
  files (`adler32.c`, `crc32.*`, `inffast.*`, `inffixed.h`, `inflate.*`,
  `inftrees.*`, `zconf.h`, `zlib.h`, `zutil.*`) are zlib 1.2.11 under the
  zlib license, whose text is at the top of `src/zlib.h`.

Copied: `LICENSE`, and from `src/` everything but `PNGDisplay.*`,
`s3_simd_rgb565.S` (RGB565 output, which the Reader does not ask for) and
`infback.c` (not used by inflate).

## Local patches

None.
