// What Preferences > Storage shows and does, as the App sees it: the
// microSD card's state, the internal memo storage's use, and Test card;
// and whether the internal storage could be read at all.
// The firmware implements it over storage::Card and littlefs (src/main.cpp);
// the host tests over storage::Card and a model card. Pure C++.
#pragma once

#include <cstddef>

#include "../storage/card.h"

namespace ui {

class Storage {
 public:
  virtual ~Storage() = default;
  virtual const storage::CardStatus& card() const = 0;
  virtual const storage::CardTest& lastCardTest() const = 0;
  // The memo partition's bytes used and its size. False when it is not
  // mounted.
  virtual bool memoSpace(size_t& used, size_t& total) const = 0;
  // Runs Test card (storage::Card::test). Blocks until it is done.
  virtual void testCard() = 0;
  // True when the internal flash's data partition did not mount and was
  // left as it was, because it was not blank (src/storage/data_mount.h).
  // The App then says so at boot.
  virtual bool internalUnreadable() const { return false; }
};

}  // namespace ui
