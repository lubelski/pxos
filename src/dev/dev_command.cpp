#include "dev_command.h"


namespace dev {

namespace {

// The words of `text`, split at spaces.
std::vector<std::string_view> words(std::string_view text) {
  std::vector<std::string_view> out;
  size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && text[i] == ' ') ++i;
    const size_t start = i;
    while (i < text.size() && text[i] != ' ') ++i;
    if (i > start) out.push_back(text.substr(start, i - start));
  }
  return out;
}

// Decimal digits only, at most 9 of them.
bool number(std::string_view w, uint32_t& out) {
  if (w.empty() || w.size() > 9) return false;
  uint32_t v = 0;
  for (const char c : w) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + static_cast<uint32_t>(c - '0');
  }
  out = v;
  return true;
}

bool point(std::string_view xs, std::string_view ys, Command& out) {
  uint32_t x = 0, y = 0;
  if (!number(xs, x) || !number(ys, y) || x > 10000 || y > 10000) return false;
  out.x = static_cast<int>(x);
  out.y = static_cast<int>(y);
  return true;
}

// A tone's level as the gray panel shows it: ui::quantize4()'s thresholds
// (src/ui/gfx.cpp), 0 black to 3 white.
uint8_t grayLevel(uint8_t t) { return t < 0x2B ? 0 : t < 0x80 ? 1 : t < 0xD5 ? 2 : 3; }

}  // namespace

const char* kindName(Kind k) {
  switch (k) {
    case Kind::Status: return "status";
    case Kind::Screen: return "screen";
    case Kind::Tap: return "tap";
    case Kind::Hold: return "hold";
    case Kind::Press: return "press";
    case Kind::Open: return "open";
    case Kind::Home: return "home";
    case Kind::Settle: return "settle";
    case Kind::Shot: return "shot";
    case Kind::Apps: return "apps";
    case Kind::Flick: return "flick";
    case Kind::Down: return "down";
    case Kind::Move: return "move";
    case Kind::Up: return "up";
    case Kind::Hang: return "hang";
    case Kind::Crash: return "crash";
  }
  return "?";
}

const char* buttonName(Button b) {
  switch (b) {
    case Button::Left: return "left";
    case Button::Right: return "right";
    case Button::Bottom: return "bottom";
    case Button::BottomLong: return "bottom-long";
    case Button::Power: return "power";
    case Button::PowerLong: return "power-long";
  }
  return "?";
}

bool parse(std::string_view text, Command& out, const char*& why) {
  const std::vector<std::string_view> w = words(text);
  Command c;
  why = "unknown";
  if (w.empty()) return false;
  const std::string_view verb = w[0];
  const size_t n = w.size();
  if (verb == "status" && n == 1) {
    c.kind = Kind::Status;
  } else if (verb == "screen" && n == 1) {
    c.kind = Kind::Screen;
  } else if (verb == "home" && n == 1) {
    c.kind = Kind::Home;
  } else if (verb == "tap" || verb == "hold") {
    const bool hold = verb == "hold";
    if (n != (hold ? 4u : 3u)) return false;
    why = "bad_number";
    if (!point(w[1], w[2], c)) return false;
    c.kind = hold ? Kind::Hold : Kind::Tap;
    c.ms = kTapMs;
    if (hold) {
      if (!number(w[3], c.ms) || c.ms == 0) return false;
      why = "too_long";
      if (c.ms > kMaxHoldMs) return false;
    }
  } else if (verb == "flick") {
    if (n != 5 && n != 6) return false;
    why = "bad_number";
    Command end;
    if (!point(w[1], w[2], c) || !point(w[3], w[4], end)) return false;
    c.x2 = end.x;
    c.y2 = end.y;
    c.kind = Kind::Flick;
    c.ms = kFlickMs;
    if (n == 6) {
      if (!number(w[5], c.ms) || c.ms == 0) return false;
      why = "too_long";
      if (c.ms > kMaxHoldMs) return false;
    }
  } else if (verb == "down" || verb == "move") {
    const bool moves = verb == "move";
    if (n != 3 && !(moves && n == 4)) return false;
    why = "bad_number";
    if (!point(w[1], w[2], c)) return false;
    c.kind = moves ? Kind::Move : Kind::Down;
    if (n == 4) {
      if (!number(w[3], c.ms)) return false;
      why = "too_long";
      if (c.ms > kMaxHoldMs) return false;
    }
  } else if (verb == "up" && n == 1) {
    c.kind = Kind::Up;
  } else if (verb == "hang" && n == 1) {
    c.kind = Kind::Hang;
  } else if (verb == "crash" && n == 1) {
    c.kind = Kind::Crash;
  } else if (verb == "press") {
    if (n < 2) return false;
    why = "bad_button";
    c.kind = Kind::Press;
    const std::string_view b = w[1];
    if (b == "left" && n == 2) {
      c.button = Button::Left;
    } else if (b == "right" && n == 2) {
      c.button = Button::Right;
    } else if (b == "bottom" && n == 2) {
      c.button = Button::Bottom;
    } else if (b == "bottom-long" && n == 2) {
      c.button = Button::BottomLong;
    } else if (b == "power" && n == 2) {
      c.button = Button::Power;
    } else if (b == "power-long" && n == 2) {
      c.button = Button::PowerLong;
    } else {
      return false;
    }
  } else if (verb == "open" || verb == "apps") {
    const bool open = verb == "open";
    if (open) why = "no_name";
    if (open && n < 2) return false;
    // The rest of the line, as typed: a name may hold a space.
    std::string_view rest = n < 2 ? std::string_view() : text.substr(static_cast<size_t>(w[1].data() - text.data()));
    while (!rest.empty() && rest.back() == ' ') rest.remove_suffix(1);
    c.kind = open ? Kind::Open : Kind::Apps;
    c.name = std::string(rest);
  } else if (verb == "settle" || verb == "shot") {
    if (n > 2) return false;
    c.kind = verb == "settle" ? Kind::Settle : Kind::Shot;
    c.ms = kDefaultSettleMs;
    if (n == 2) {
      why = "bad_number";
      if (!number(w[1], c.ms) || c.ms == 0) return false;
      why = "too_long";
      if (c.ms > kMaxSettleMs) return false;
    }
  } else {
    return false;
  }
  why = "";
  out = c;
  return true;
}

std::vector<uint8_t> packShot(const uint8_t* tones, int w, int h, int bits) {
  std::vector<uint8_t> out(shotBytes(w, h, bits), 0);
  packShotInto(tones, w, h, bits, out.data());
  return out;
}

void packShotInto(const uint8_t* tones, int w, int h, int bits, uint8_t* out) {
  const int perByte = 8 / bits;
  size_t o = 0;
  int filled = 0;
  uint8_t byte = 0;
  for (size_t i = 0, n = static_cast<size_t>(w) * h; i < n; ++i) {
    byte = static_cast<uint8_t>(byte << bits | (bits == 1 ? tones[i] >> 7 : grayLevel(tones[i])));
    if (++filled == perByte) {
      out[o++] = byte;
      byte = 0;
      filled = 0;
    }
  }
}

std::string base64(const uint8_t* data, size_t len) {
  static const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((len + 2) / 3 * 4);
  for (size_t i = 0; i < len; i += 3) {
    const uint32_t a = data[i];
    const uint32_t b = i + 1 < len ? data[i + 1] : 0;
    const uint32_t c = i + 2 < len ? data[i + 2] : 0;
    const uint32_t v = a << 16 | b << 8 | c;
    out += kAlphabet[v >> 18 & 63];
    out += kAlphabet[v >> 12 & 63];
    out += i + 1 < len ? kAlphabet[v >> 6 & 63] : '=';
    out += i + 2 < len ? kAlphabet[v & 63] : '=';
  }
  return out;
}

uint32_t crc32(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int k = 0; k < 8; ++k) crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

}  // namespace dev
