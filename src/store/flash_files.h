// The store's files where a write is open, write, sync and close, as in the
// data partition's littlefs (src/main.cpp): append and replace, which say
// they worked only when the bytes are in flash, and exists, which says a
// file is missing only when the flash does. Pure C++; the calls are the
// device's POSIX ones, or a model's in the host tests and the simulator.
//
// Every call's answer counts, and sync's most. A partition that is full may
// say so only there: littlefs takes small writes into a buffer, and commits
// a file when it is synced or closed. Closing says nothing after a write or
// a sync that failed (littlefs leaves such a file as it was and reports no
// error), and when closing itself fails, esp_littlefs 1.22.2 takes the file
// for an open one until a restart, so it can be neither renamed nor removed.
// So: sync first, and the close has nothing left to write. The two together
// commit once, as a close alone does.
#pragma once

#include <cerrno>

#include "files.h"

namespace store {

class FlashFiles : public Files {
 public:
  // A file that cannot be looked up is there. Its load then fails, and the
  // collection refuses every save (collection.h); taken for missing, it
  // would be a new one, whose first save replaces the file.
  bool exists(const std::string& name) override { return lookUp(name) != ENOENT; }
  bool append(const std::string& name, const uint8_t* data, size_t len) override {
    return writeTo(name, true, data, len);
  }
  bool replace(const std::string& name, const uint8_t* data, size_t len) override {
    const std::string temp = name + ".tmp";
    if (!writeTo(temp, false, data, len)) {
      // What the write left is of no use beside a file, and takes up room.
      // Without one it stays, for the load to judge (store/collection.h).
      if (exists(name)) remove(temp);
      return false;
    }
    // Takes the place of a file that is there, in one step, or leaves both.
    // Never by removing that file first: a rename that then failed again
    // would have thrown it away.
    return rename(temp, name);
  }

 protected:
  // 0 when it is there; else what stat() says is wrong, ENOENT when it is
  // not.
  virtual int lookUp(const std::string& name) = 0;
  // A number for the file, open to be added to or emptied, and made when it
  // is not there. Below 0: it did not open.
  virtual int openToWrite(const std::string& name, bool append) = 0;
  // How many bytes it took, from 1 to `len`. Anything else: it failed.
  virtual long write(int file, const uint8_t* data, size_t len) = 0;
  // True when all that was written is in flash, and stays there.
  virtual bool sync(int file) = 0;
  virtual bool close(int file) = 0;

 private:
  bool writeTo(const std::string& name, bool append, const uint8_t* data, size_t len) {
    const int file = openToWrite(name, append);
    if (file < 0) return false;
    bool ok = true;
    for (size_t at = 0; ok && at < len;) {
      const long n = write(file, data + at, len - at);
      ok = n > 0 && static_cast<size_t>(n) <= len - at;
      if (ok) at += static_cast<size_t>(n);
    }
    ok = ok && sync(file);
    return close(file) && ok;
  }
};

}  // namespace store
