// What Preferences > Storage shows and does, as the App sees it: the
// microSD card's state, each app's record count, the card copy's state,
// the internal flash's use, and Test card; and whether the internal
// storage could be read at all.
// The firmware implements it over storage::Card, the record store's card
// copy and littlefs (src/main.cpp); the host tests over storage::Card and a
// model card. Pure C++.
#pragma once

#include <cstddef>

#include "../storage/card.h"

namespace ui {

class Storage {
 public:
  virtual ~Storage() = default;
  virtual const storage::CardStatus& card() const = 0;
  virtual const storage::CardTest& lastCardTest() const = 0;
  // The data partition's bytes used and its size. False when it is not
  // mounted.
  virtual bool internalSpace(size_t& used, size_t& total) const = 0;
  // One row per app that keeps records: its name ("Memos") and how many
  // records it holds. Returns how many rows it filled, at most `max`.
  struct AppRecords {
    const char* label;
    int count;
  };
  virtual int appRecords(AppRecords* out, int max) const {
    (void)out;
    (void)max;
    return 0;
  }
  // Records whose card copy is waiting (src/store/card_copy.h); -1 when
  // there is no card copy.
  virtual int cardCopyWaiting() const { return -1; }
  // Runs Test card (storage::Card::test). Blocks until it is done.
  virtual void testCard() = 0;
  // True when the internal flash's data partition did not mount and was
  // left as it was, because it was not blank (src/storage/data_mount.h).
  // The App then says so at boot.
  virtual bool internalUnreadable() const { return false; }
};

}  // namespace ui
