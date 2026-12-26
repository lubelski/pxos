# Vendored JPEGDEC

Larry Bank's JPEG decoder, which the Reader uses for pictures in books
(`src/picture/`, [docs/reader.md](../../docs/reader.md#covers)). Copied from
upstream with the two patches below. Nothing compiles these files on their
own: `src/picture/codec_jpeg.cpp` includes `src/JPEGDEC.cpp`, with `NO_SIMD`
set, so every build (the firmware, the host tests and the simulator) gets the
same decoder from the same one translation unit.

- Upstream: https://github.com/bitbank2/JPEGDEC
- Commit: `ff585f2fd2bdc2c5776a368aaae818071e1b60a5` (2026-11-14, "Fixed for
  multiple buffer overflow potential vulnerabilities")
- License: Apache-2.0. See `LICENSE` in this folder.

Copied: `LICENSE`, `src/JPEGDEC.cpp`, `src/JPEGDEC.h`, `src/jpeg.inl`. Left
out: `JPEGDisplay.*`, the Cortex-M4 and ESP32-S3/P4 SIMD files (the Reader
asks for 8-bit gray, which the SIMD code does not speed up), the examples
and the test images.

## Local patches

Both are in `src/jpeg.inl`, marked in the source, and come from the
CrossPoint Reader firmware (MIT, Copyright (c) 2025 CrossPoint Reader
organization), `scripts/jpegdec_patches/` at commit `22ac5b7`:

- `0002-guard-dc-writes-on-mcu-skip.patch`: in a progressive file's first
  scan, a chroma block that gray output skips no longer writes its DC value
  over the luma block's.
- `0003-fix-skip-absent-progressive-chroma-scans.patch` (by Leopoldo Pla):
  a progressive first scan that holds luma alone no longer reads chroma
  blocks that are not in it, which made such files fail to decode.

CrossPoint's first patch (`0001`, a wild pointer for a skipped block) is not
needed: upstream fixed the same line in `d4069f8`.
