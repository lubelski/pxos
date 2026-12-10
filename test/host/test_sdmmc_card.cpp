// Host tests for what the device's card driver (src/storage/sdmmc_card.cpp)
// will do with a path: the file the firmware runs, over a FatFs that writes
// down what it is asked (esp/esp_stub.h). The card holds the owner's own
// files. Every call that could change it, or open a file on it, is refused
// outside the project's folder before FatFs hears of it; and the one call
// that looks at the rest, readFolder(), lists a folder and does nothing else.
//
// Build and run: scripts/host_test.sh

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../../src/storage/sdmmc_card.h"
#include "esp/esp_stub.h"

using namespace storage;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

using fatfs_stub::calls;

// Every call that takes a path, by name.
struct Call {
  const char* name;
  std::function<bool(CardDriver&, const char*)> run;
};
const std::vector<Call>& everyCall() {
  static uint8_t bytes[16] = {};
  static const std::vector<Call> all = {
      {"makeFolder", [](CardDriver& d, const char* p) { return d.makeFolder(p); }},
      {"writeFile", [](CardDriver& d, const char* p) { return d.writeFile(p, bytes, sizeof(bytes)); }},
      {"readFile", [](CardDriver& d, const char* p) { return d.readFile(p, bytes, 0); }},
      {"removeFile", [](CardDriver& d, const char* p) { return d.removeFile(p); }},
      {"listFolder",
       [](CardDriver& d, const char* p) {
         std::vector<std::string> names;
         return d.listFolder(p, names);
       }},
      {"readWhole",
       [](CardDriver& d, const char* p) {
         std::vector<uint8_t> out;
         return d.readWhole(p, out, 100);
       }},
      {"fileSize",
       [](CardDriver& d, const char* p) {
         size_t n;
         return d.fileSize(p, n);
       }},
      {"readStart",
       [](CardDriver& d, const char* p) {
         std::vector<uint8_t> out;
         return d.readStart(p, out, 100);
       }},
      {"readAt", [](CardDriver& d, const char* p) { return d.readAt(p, 0, bytes, 0); }},
      {"renameFile from", [](CardDriver& d, const char* p) { return d.renameFile(p, "/pxos/to"); }},
      {"renameFile to", [](CardDriver& d, const char* p) { return d.renameFile("/pxos/from", p); }},
      {"removeFolder", [](CardDriver& d, const char* p) { return d.removeFolder(p); }},
  };
  return all;
}

void test_paths_outside_are_refused() {
  CardDriver& d = sdmmcCard();
  const char* const kOutside[] = {"/", "", "/Letters", "/Letters/Dear.txt", "/pxosx", "/pxosx/a", "/pxos-old", "/PXOS/a",
                                  "/pxos/../Letters", "/pxos/..", "pxos/a", "0:/pxos/a", "0:/Letters", "/x4-pro-organizer",
                                  "/x4-pro-organizer/a", "//pxos/a"};
  for (const char* path : kOutside)
    for (const Call& c : everyCall()) {
      calls.clear();
      const bool ok = c.run(d, path);
      CHECK(!ok && calls.empty());
      if (ok || !calls.empty()) std::fprintf(stderr, "  %s(\"%s\")\n", c.name, path);
    }
  // The project's own are let through, and only to where they say.
  for (const Call& c : everyCall()) {
    calls.clear();
    c.run(d, "/pxos/a");
    CHECK(!calls.empty());
    for (const std::string& call : calls)
      CHECK(call.find('/') == std::string::npos || call.find(" 0:/pxos/a") != std::string::npos ||
            call == "f_rename 0:/pxos/from 0:/pxos/a");
  }
  // Nor is the project's folder itself removed, nor any other root folder
  // asked about, and the one rename is of its old name.
  calls.clear();
  bool there;
  CHECK(!d.removeFolder("/pxos") && !d.rootFolderThere("/Letters", there) && !d.rootFolderThere("/", there) &&
        calls.empty());
  CHECK(d.renameOldFolder() && calls == std::vector<std::string>{"f_rename 0:/x4-pro-organizer 0:/pxos"});
}

struct Taken : FolderEntries {
  std::vector<std::string> got;
  size_t most = 1000;
  bool take(const FolderEntry& e) override {
    got.push_back(std::string(e.name) + (e.folder ? "/" : " " + std::to_string(e.bytes)) + (e.hidden ? " hidden" : "") +
                  " " + std::to_string(e.date) + "," + std::to_string(e.time));
    return got.size() < most;
  }
};

void test_folders_are_only_listed() {
  CardFolders& f = sdmmcCardFolders();
  fatfs_stub::entries = {{"Letters", AM_DIR, 7, 100, 200}, {"Dear.txt", AM_ARC, 512, 101, 201},
                         {"a.ini", AM_HID, 5},             {"System", AM_DIR | AM_SYS},
                         {".dots", AM_ARC, 1},             {"read only", AM_RDO, 0xFFFFFFFFu}};
  const std::vector<std::string> want = {"Letters/ 100,200",  "Dear.txt 512 101,201", "a.ini 5 hidden 0,0",
                                         "System/ hidden 0,0", ".dots 1 0,0",          "read only 4294967295 0,0"};
  for (const char* path : {"/", "/Letters", "/Letters/From home", "/pxos", "/pxosx"}) {
    calls.clear();
    Taken t;
    CHECK(f.readFolder(path, t) == FolderRead::Read && t.got == want);
    // It opens the folder, reads it to its end, and closes it.
    CHECK(calls.size() == 9 && calls.front() == std::string("f_opendir 0:") + path && calls.back() == "f_closedir ");
    for (size_t i = 1; i + 1 < calls.size(); ++i) CHECK(calls[i] == "f_readdir ");
  }
  // Stopped where it is told to.
  calls.clear();
  Taken two;
  two.most = 2;
  CHECK(f.readFolder("/", two) == FolderRead::Read && two.got.size() == 2 && calls.size() == 4 && calls.back() == "f_closedir ");
  // What is not a folder's path never reaches FatFs.
  for (const char* path : {"", "Letters", "/..", "/a/../b", "0:/", "/a/", "//", "/a\\b"}) {
    calls.clear();
    Taken t;
    CHECK(f.readFolder(path, t) == FolderRead::Missing && t.got.empty() && calls.empty());
  }
  // One that is not there, one that does not read, one that stops reading.
  Taken t;
  for (const FRESULT r : {FR_NO_PATH, FR_NO_FILE, FR_INVALID_NAME}) {
    fatfs_stub::openResult = r;
    calls.clear();
    CHECK(f.readFolder("/Letters", t) == FolderRead::Missing && calls.size() == 1);
  }
  fatfs_stub::openResult = FR_DISK_ERR;
  CHECK(f.readFolder("/Letters", t) == FolderRead::Failed && sdmmcCard().lastError() == 0xF000 + FR_DISK_ERR);
  fatfs_stub::openResult = FR_OK;
  fatfs_stub::readResult = FR_NOT_READY;
  calls.clear();
  CHECK(t.got.empty() && f.readFolder("/Letters", t) == FolderRead::Failed && t.got.size() == 6 &&
        calls.back() == "f_closedir ");
  fatfs_stub::readResult = FR_OK;
}

// A card that stops answering is given up on, and what is done with it after
// is not.
void test_a_slow_folder() {
  CardFolders& f = sdmmcCardFolders();
  fatfs_stub::msPerEntry = 900;
  Taken t;
  CHECK(f.readFolder("/", t) == FolderRead::Failed && t.got.size() == 2 && fatfs_stub::lastCommand == ESP_ERR_TIMEOUT);
  fatfs_stub::msPerEntry = 0;
  fatfs_stub::now += 10000;
  sdmmc_command_t c;
  CHECK(fatfs_stub::host.do_transaction(1, &c) == ESP_OK && c.timeout_ms == 0);
}

void test_no_card() {
  sdmmcCard().end();
  calls.clear();
  Taken t;
  CHECK(sdmmcCardFolders().readFolder("/", t) == FolderRead::Failed && t.got.empty());
  for (const Call& c : everyCall()) CHECK(!c.run(sdmmcCard(), "/pxos/a"));
  CHECK(calls.empty());
}

}  // namespace

int main() {
  CardDriver& d = sdmmcCard();
  test_no_card();
  CHECK(d.begin());
  d.powerCycle();
  CHECK(d.initCard() && d.mount() == FsType::Fat32);
  test_paths_outside_are_refused();
  test_folders_are_only_listed();
  test_a_slow_folder();
  test_no_card();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
