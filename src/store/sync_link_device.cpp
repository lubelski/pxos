// The device has no sync link yet: sync over Wi-Fi is not built. The
// simulator's link is sim/sync_link.cpp (store/sync.h).
#include "sync.h"

namespace store {

SyncLink* openSyncLink(const char* address) {
  (void)address;
  return nullptr;
}

void closeSyncLink(SyncLink* link) { (void)link; }

}  // namespace store
