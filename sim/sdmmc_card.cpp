// The simulator's microSD slot: storage::sdmmcCard() is a model card
// (test/host/fake_card.h), in the mode given by x4sim's --sd-card option.
// It keeps its own clock, so checking it does not move the simulator's.

#include "../src/storage/sdmmc_card.h"

#include "../test/host/fake_card.h"

namespace sim {
fake_card::FakeCard& sdCard() {
  static fake_card::FakeCard card;
  return card;
}
}  // namespace sim

namespace storage {
CardDriver& sdmmcCard() { return sim::sdCard(); }
CardFolders& sdmmcCardFolders() { return sim::sdCard(); }
}  // namespace storage
