// Host stand-in for FreeInk's InputManager, limited to the touch and Home-key
// calls and the two side buttons the firmware reads, with the same signatures.
// Contacts come from the script's TAP, HOME and KEY steps. The X4 Pro's Left
// key reports as BTN_UP and its Right key as BTN_DOWN (FreeInk's profile). update() follows InputManager::pollGt911 at
// de19f15: edge flags last until the next update(), the reported point is the
// raw contact passed through BoardConfig::ACTIVE.touch (swap, map each axis,
// flip), and on release `valid` clears while x and y keep the last sample. A
// short Home-pad press reports a tap on release; one held 700 ms reports a
// long press once, while still down, and no tap on release.
#pragma once

#include <cstdint>

class InputManager {
 public:
  struct TouchPoint {
    bool valid;
    uint16_t x;
    uint16_t y;
    unsigned long timestamp;
  };
  static constexpr uint8_t MAX_TOUCH_CONTACTS = 4;
  struct MultiTouchPoint {
    uint8_t id;
    TouchPoint point;
  };
  struct TouchSnapshot {
    uint8_t count;
    uint8_t reportedCount;
    bool idsStable;
    MultiTouchPoint points[MAX_TOUCH_CONTACTS];
  };
  static constexpr unsigned long HOME_KEY_LONG_PRESS_MS = 700;
  static constexpr uint8_t BTN_BACK = 0;
  static constexpr uint8_t BTN_CONFIRM = 1;
  static constexpr uint8_t BTN_LEFT = 2;
  static constexpr uint8_t BTN_RIGHT = 3;
  static constexpr uint8_t BTN_UP = 4;
  static constexpr uint8_t BTN_DOWN = 5;
  static constexpr uint8_t BTN_POWER = 6;

  void begin() {}
  void update();
  TouchSnapshot getTouchSnapshot() const { return snapshot_; }
  TouchPoint getTouchPoint() const { return point_; }
  bool isTouchPressed() const { return pressed_; }
  bool wasTouchPressed() const { return pressedEvent_; }
  bool wasTouchReleased() const { return releasedEvent_; }
  unsigned long lastTouchHeldMs() const { return heldMs_; }
  bool wasHomeKeyTapped() const { return homeTapEvent_; }
  bool wasHomeKeyLongPressed() const { return homeLongEvent_; }
  // Press edge of a button since the last update().
  bool wasPressed(uint8_t button) const { return button < 8 && (buttonPressEvents_ & (1u << button)); }
  bool isPressed(uint8_t button) const { return button < 8 && (buttonsDown_ & (1u << button)); }

 private:
  TouchSnapshot snapshot_ = {};
  TouchPoint point_ = {};
  unsigned long downAt_ = 0;
  unsigned long heldMs_ = 0;
  bool pressed_ = false;
  bool pressedEvent_ = false;
  bool releasedEvent_ = false;
  bool homeDown_ = false;
  unsigned long homeDownAt_ = 0;
  bool homeLongFired_ = false;
  bool homeTapEvent_ = false;
  bool homeLongEvent_ = false;
  uint8_t buttonsDown_ = 0;
  uint8_t buttonPressEvents_ = 0;
};
