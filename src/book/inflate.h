// Inflate: the deflate format of RFC 1951 (stored, fixed and dynamic
// Huffman blocks), as ZIP's method 8 holds it, with no zlib or gzip wrapper.
// Original code for this project. Pure C++.
//
// It decodes into one buffer of a size known beforehand (the ZIP central
// directory's uncompressed size), which doubles as the 32 KB window. The
// only other memory it takes is a dynamic block's Huffman tables, about
// 5 KB, allocated once per call in bulk memory (store/memory.h), never on
// the stack: the device's UI task has 16 KB of it. Its own frames are a few
// hundred bytes. Every read and write is bounds-checked: damaged input
// fails, it never reads or writes past either buffer.
#pragma once

#include <cstddef>
#include <cstdint>

namespace book {

enum class InflateResult : uint8_t {
  Ok,       // the stream ended (its last block) having filled `out` exactly
  Damaged,  // a bad block type, code, length or distance, or the input ran out
  TooLong,  // the stream holds more than `outLen` bytes
  Short,    // the stream ended before `outLen` bytes
  NoMemory, // the tables for a dynamic block could not be allocated
};
const char* inflateResultName(InflateResult r);  // "ok", "damaged", "too_long", "short", "no_memory"

// Decodes the raw deflate stream `in` into `out`, which must come to
// exactly `outLen` bytes. `produced` gets how many were written.
InflateResult inflate(const uint8_t* in, size_t inLen, uint8_t* out, size_t outLen, size_t& produced);

}  // namespace book
