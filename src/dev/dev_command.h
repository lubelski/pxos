// Developer mode's serial commands (docs/developer-mode.md): what a line
// after "dev " asks for, and the screenshot's wire form. Pure C++, so the
// host tests check the parsing, the gating and the framing without a
// device; src/main.cpp carries the commands out.
//
// The commands drive the interface over the USB cable while Preferences >
// General > Developer mode is On, so a script on the Mac can tap, press
// the buttons, open apps, wait for the screen to settle and take a
// screenshot. With it Off, every command but `dev status` is refused.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dev {

enum class Kind : uint8_t {
  Status,  // dev status: whether developer mode is on, and what is on screen
  Screen,  // dev screen: what is on screen (app, screen, page, overlay)
  Tap,     // dev tap X Y: a touch at (X, Y) on the screen as held, lifted after kTapMs
  Hold,    // dev hold X Y MS: the same, lifted after MS
  Press,   // dev press BUTTON: a hardware button
  Open,    // dev open NAME: an app by its name on the launcher
  Home,    // dev home: back to the launcher
  Settle,  // dev settle [MS]: answers once nothing is left to draw or refresh
  Shot,    // dev shot: once settled, the screen as held, framed and checksummed
  Apps,    // dev apps [...]: the card's apps, and their files put there or taken off (dev_apps.h)
  Flick,   // dev flick X Y X2 Y2 [MS]: down at (X, Y), lifted at (X2, Y2) after MS (kFlickMs)
  Down,    // dev down X Y: a touch at (X, Y) that stays down until dev up
  Move,    // dev move X Y [MS]: that touch moved to (X, Y), at once or over MS
  Up,      // dev up: that touch lifted where it is
  Hang,    // dev hang: the loop stops coming round, for the watchdog to restart the device
  Crash,   // dev crash: a deliberate panic, for the core dump read at the next boot
};
const char* kindName(Kind k);  // "status", "tap", ...

// The buttons `dev press` takes: the side buttons as FreeInk names them
// (left, right), the home button below the screen, a tap (bottom) or a
// hold (bottom-long: the floating bar), and the power button, a short press
// (power: it sleeps, as a real press does) or a 2 s hold (power-long: the
// frontlight on or off). Until the device bar went, `slot N` tapped its
// slot N; it is refused now.
enum class Button : uint8_t { Left, Right, Bottom, BottomLong, Power, PowerLong };
const char* buttonName(Button b);  // "left", "bottom-long", "power-long"

// A tap lasts as long as a quick finger's: the simulator's default.
constexpr uint32_t kTapMs = 80;
// A flick lasts this long unless it says (a flick is decided at most
// kFlickMaxMs after it starts, ui/flick.h).
constexpr uint32_t kFlickMs = 150;
// A hold is at most this long.
constexpr uint32_t kMaxHoldMs = 10000;
// A `dev down` with no `dev up` lifts after this long.
constexpr uint32_t kMaxDownMs = 60000;
// How long `dev settle` and `dev shot` wait by default, and at most.
constexpr uint32_t kDefaultSettleMs = 10000;
constexpr uint32_t kMaxSettleMs = 120000;

struct Command {
  Kind kind = Kind::Status;
  int x = 0, y = 0;    // Tap, Hold, Flick, Down, Move: on the screen as held
  int x2 = 0, y2 = 0;  // Flick: where it lifts, on the screen as held
  uint32_t ms = 0;     // Tap: kTapMs; Hold, Flick, Move: how long; Settle, Shot: how long to wait at most
  Button button = Button::Left;
  std::string name;    // Open: the app's name as typed; Apps: what follows
};

// Reads the text after "dev ". False for anything it does not know, with
// `why` set to a word for the log ("unknown", "bad_number", "bad_button",
// "too_long", "no_name").
bool parse(std::string_view text, Command& out, const char*& why);

// Developer mode off refuses every command but Status.
constexpr bool allowedWhenOff(Kind k) { return k == Kind::Status; }

// --- The screenshot -----------------------------------------------------------
//
// What `dev shot` sends, as log lines, all with the same id:
//   ui: dev shot begin id=N w=W h=H bits=B orientation=O bytes=L lines=K crc32=XXXXXXXX settled=1
//   ui: dev shot data id=N i=0 <base64>
//   ...                       (K lines, i counting from 0)
//   ui: dev shot end id=N
// The image is the screen as held (480 x 800 upright, 800 x 480 turned),
// row by row from the top left, packed most significant bit first: one bit
// a pixel in a 1-bit build (1 white), two in a gray build (0 black to 3
// white), as the panel is given them. Rows are whole bytes, since 480 and 800 are multiples of 8. The
// CRC-32 (zlib's) is over the L packed bytes, before base64.

// Bytes of packed image per data line: 192 base64 characters.
constexpr size_t kShotLineBytes = 144;

// The packed image's size: w x h pixels at `bits` (1 or 2) a pixel.
constexpr size_t shotBytes(int w, int h, int bits) { return static_cast<size_t>(w) * h * bits / 8; }
// The tone buffer (one byte a pixel, w x h, 0x00 black to 0xFF white)
// packed `bits` (1 or 2) to a pixel, as above: the level the panel shows,
// the tone's top bit in 1-bit (as ui::presentMono() takes it), its level
// by ui::quantize4()'s thresholds in gray. `out` holds shotBytes(w, h, bits).
void packShotInto(const uint8_t* tones, int w, int h, int bits, uint8_t* out);
std::vector<uint8_t> packShot(const uint8_t* tones, int w, int h, int bits);
// How many data lines `bytes` packed bytes take.
constexpr size_t shotLines(size_t bytes) { return (bytes + kShotLineBytes - 1) / kShotLineBytes; }
// RFC 4648 base64, with padding.
std::string base64(const uint8_t* data, size_t len);
// zlib's CRC-32.
uint32_t crc32(const uint8_t* data, size_t len);

}  // namespace dev
