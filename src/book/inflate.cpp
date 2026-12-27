#include "inflate.h"

#include <cstring>
#include <new>

#include "../store/memory.h"

namespace book {

const char* inflateResultName(InflateResult r) {
  switch (r) {
    case InflateResult::Ok:
      return "ok";
    case InflateResult::Damaged:
      return "damaged";
    case InflateResult::TooLong:
      return "too_long";
    case InflateResult::Short:
      return "short";
    case InflateResult::NoMemory:
      return "no_memory";
  }
  return "?";
}

namespace {

constexpr int kMaxBits = 15;
constexpr int kFastBits = 9;  // codes this long or shorter decode in one look

// A canonical Huffman code (RFC 1951, 3.2.2): how many codes of each length,
// the symbols in code order, and a table of every code of kFastBits or
// fewer, indexed by the next kFastBits input bits (least significant first,
// as deflate packs them).
struct Huffman {
  uint16_t count[kMaxBits + 1];
  uint16_t symbol[288];
  uint16_t fast[1 << kFastBits];  // (length << 12) | symbol, or 0: decode bit by bit
};

// A dynamic block's three codes and its code lengths: about 5 KB, too much
// for the stack. The UI's task, which loads a chapter from deep inside a
// draw, had 8 KB of stack on the device (16 KB now), and these on it took it past its
// end (docs/reader.md, "Limits and memory"). So they are allocated once per
// inflate(), in bulk memory, at the first dynamic block.
struct Tables {
  Huffman lencode, lit, dist;
  uint8_t lengths[320];
};

// Builds `h` from each symbol's code length (0: unused). False for a code
// with more codes of some length than there is room for. An incomplete
// code is allowed (a distance code of one symbol is); a bit pattern it does
// not hold fails when it is met.
bool build(Huffman& h, const uint8_t* lengths, int n) {
  std::memset(h.count, 0, sizeof(h.count));
  for (int s = 0; s < n; ++s) h.count[lengths[s]]++;
  h.count[0] = 0;
  int left = 1;
  for (int len = 1; len <= kMaxBits; ++len) {
    left <<= 1;
    left -= h.count[len];
    if (left < 0) return false;
  }
  uint16_t offs[kMaxBits + 2];
  offs[1] = 0;
  for (int len = 1; len < kMaxBits; ++len) offs[len + 1] = static_cast<uint16_t>(offs[len] + h.count[len]);
  for (int s = 0; s < n; ++s)
    if (lengths[s]) h.symbol[offs[lengths[s]]++] = static_cast<uint16_t>(s);
  // The fast table: each short code's bits, reversed (deflate sends a
  // code's first bit first), and every pattern of the bits after it.
  std::memset(h.fast, 0, sizeof(h.fast));
  int code = 0, index = 0;
  for (int len = 1; len <= kMaxBits; ++len) {
    for (int k = 0; k < h.count[len]; ++k, ++code, ++index) {
      if (len > kFastBits) continue;
      int rev = 0;
      for (int b = 0; b < len; ++b) rev |= ((code >> b) & 1) << (len - 1 - b);
      for (int fill = rev; fill < (1 << kFastBits); fill += 1 << len)
        h.fast[fill] = static_cast<uint16_t>((len << 12) | h.symbol[index]);
    }
    code <<= 1;
  }
  return true;
}

struct Reader {
  const uint8_t* in = nullptr;
  size_t inLen = 0;
  size_t pos = 0;
  uint64_t buf = 0;
  int bits = 0;
  size_t over = 0;  // zero bytes read past the input's end
  uint8_t* out = nullptr;
  size_t outLen = 0;
  size_t outPos = 0;
  Tables* tables = nullptr;  // made at the first dynamic block

  void fill(int need) {
    while (bits < need) {
      uint64_t byte = 0;
      if (pos < inLen) {
        byte = in[pos++];
      } else {
        ++over;
      }
      buf |= byte << bits;
      bits += 8;
    }
  }
  // Ran past the input's end by more than the bits still unread.
  bool overrun() const { return over * 8 > static_cast<size_t>(bits); }
  uint32_t take(int n) {
    if (n == 0) return 0;
    fill(n);
    const uint32_t v = static_cast<uint32_t>(buf & ((uint64_t{1} << n) - 1));
    buf >>= n;
    bits -= n;
    return v;
  }
  // The next symbol of `h`, or -1.
  int decode(const Huffman& h) {
    fill(kFastBits);
    const uint16_t f = h.fast[buf & ((1u << kFastBits) - 1)];
    if (f) {
      const int len = f >> 12;
      buf >>= len;
      bits -= len;
      return f & 0x0FFF;
    }
    // Bit by bit, as RFC 1951's canonical codes allow.
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= kMaxBits; ++len) {
      code |= static_cast<int>(take(1));
      const int count = h.count[len];
      if (code - count < first) return h.symbol[index + (code - first)];
      index += count;
      first += count;
      first <<= 1;
      code <<= 1;
    }
    return -1;
  }
};

constexpr uint16_t kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                   31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr uint16_t kDistBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr uint8_t kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

InflateResult codes(Reader& r, const Huffman& lit, const Huffman& dist) {
  for (;;) {
    const int sym = r.decode(lit);
    if (sym < 0 || r.overrun()) return InflateResult::Damaged;
    if (sym < 256) {
      if (r.outPos >= r.outLen) return InflateResult::TooLong;
      r.out[r.outPos++] = static_cast<uint8_t>(sym);
      continue;
    }
    if (sym == 256) return InflateResult::Ok;
    const int li = sym - 257;
    if (li >= 29) return InflateResult::Damaged;
    const size_t len = kLenBase[li] + r.take(kLenExtra[li]);
    const int ds = r.decode(dist);
    if (ds < 0 || ds >= 30 || r.overrun()) return InflateResult::Damaged;
    const size_t d = kDistBase[ds] + r.take(kDistExtra[ds]);
    if (r.overrun() || d > r.outPos) return InflateResult::Damaged;
    if (len > r.outLen - r.outPos) return InflateResult::TooLong;
    // Byte by byte: a copy may overlap what it writes (a run).
    uint8_t* o = r.out + r.outPos;
    const uint8_t* from = o - d;
    for (size_t i = 0; i < len; ++i) o[i] = from[i];
    r.outPos += len;
  }
}

InflateResult stored(Reader& r) {
  // To the next byte: what is left of this one is padding.
  r.take(r.bits & 7);
  const uint32_t len = r.take(16), nlen = r.take(16);
  if (r.overrun() || (len ^ 0xFFFF) != nlen) return InflateResult::Damaged;
  uint32_t left = len;
  // Bytes already in the bit buffer first, then straight from the input.
  while (left && r.bits >= 8) {
    if (r.outPos >= r.outLen) return InflateResult::TooLong;
    r.out[r.outPos++] = static_cast<uint8_t>(r.take(8));
    --left;
  }
  if (r.overrun()) return InflateResult::Damaged;
  if (left > r.inLen - r.pos) return InflateResult::Damaged;
  if (left > r.outLen - r.outPos) return InflateResult::TooLong;
  std::memcpy(r.out + r.outPos, r.in + r.pos, left);
  r.pos += left;
  r.outPos += left;
  return InflateResult::Ok;
}

// The fixed codes (RFC 1951, 3.2.6), built once before main() runs, so
// two tasks inflating at once (the UI's and a cover's worker) never see
// them half built.
struct FixedCodes {
  Huffman lit, dist;
  FixedCodes() {
    uint8_t l[288];
    for (int s = 0; s < 144; ++s) l[s] = 8;
    for (int s = 144; s < 256; ++s) l[s] = 9;
    for (int s = 256; s < 280; ++s) l[s] = 7;
    for (int s = 280; s < 288; ++s) l[s] = 8;
    build(lit, l, 288);
    for (int s = 0; s < 30; ++s) l[s] = 5;
    build(dist, l, 30);
  }
};
const FixedCodes kFixedCodes;

InflateResult fixed(Reader& r) { return codes(r, kFixedCodes.lit, kFixedCodes.dist); }

InflateResult dynamic(Reader& r) {
  static constexpr uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  const int nlen = static_cast<int>(r.take(5)) + 257;
  const int ndist = static_cast<int>(r.take(5)) + 1;
  const int ncode = static_cast<int>(r.take(4)) + 4;
  if (nlen > 286 || ndist > 30 || r.overrun()) return InflateResult::Damaged;
  if (!r.tables) {
    void* p = store::bulkAlloc(sizeof(Tables));
    if (!p) return InflateResult::NoMemory;
    r.tables = new (p) Tables;
  }
  Tables& t = *r.tables;
  uint8_t* lengths = t.lengths;
  std::memset(lengths, 0, sizeof(t.lengths));
  for (int i = 0; i < ncode; ++i) lengths[kOrder[i]] = static_cast<uint8_t>(r.take(3));
  if (r.overrun() || !build(t.lencode, lengths, 19)) return InflateResult::Damaged;
  int at = 0;
  while (at < nlen + ndist) {
    const int sym = r.decode(t.lencode);
    if (sym < 0 || r.overrun()) return InflateResult::Damaged;
    if (sym < 16) {
      lengths[at++] = static_cast<uint8_t>(sym);
      continue;
    }
    uint8_t value = 0;
    int repeat;
    if (sym == 16) {
      if (at == 0) return InflateResult::Damaged;
      value = lengths[at - 1];
      repeat = 3 + static_cast<int>(r.take(2));
    } else if (sym == 17) {
      repeat = 3 + static_cast<int>(r.take(3));
    } else {
      repeat = 11 + static_cast<int>(r.take(7));
    }
    if (at + repeat > nlen + ndist || r.overrun()) return InflateResult::Damaged;
    while (repeat--) lengths[at++] = value;
  }
  // A block must be able to end.
  if (lengths[256] == 0) return InflateResult::Damaged;
  if (!build(t.lit, lengths, nlen) || !build(t.dist, lengths + nlen, ndist)) return InflateResult::Damaged;
  return codes(r, t.lit, t.dist);
}

}  // namespace

InflateResult inflate(const uint8_t* in, size_t inLen, uint8_t* out, size_t outLen, size_t& produced) {
  Reader r;
  r.in = in;
  r.inLen = inLen;
  r.out = out;
  r.outLen = outLen;
  InflateResult res = InflateResult::Ok;
  bool last = false;
  while (!last && res == InflateResult::Ok) {
    last = r.take(1) != 0;
    const uint32_t type = r.take(2);
    if (r.overrun()) {
      res = InflateResult::Damaged;
      break;
    }
    if (type == 0) {
      res = stored(r);
    } else if (type == 1) {
      res = fixed(r);
    } else if (type == 2) {
      res = dynamic(r);
    } else {
      res = InflateResult::Damaged;
    }
  }
  if (r.tables) {
    r.tables->~Tables();
    store::bulkFree(r.tables);
  }
  produced = r.outPos;
  if (res == InflateResult::Ok && r.outPos != outLen) res = InflateResult::Short;
  return res;
}

}  // namespace book
