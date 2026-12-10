// Import changes from card: what the files a person changed or added in an
// app's folder on the card become. Pure C++; backups.h reads the files and
// applies the plan. docs/storage.md, "Import", says it for people.
//
// A file is looked at when its name ends in ".txt" (any case). Mac
// dot-files (any name starting with "."), the card copy's own temp files
// ("<id>.tmp") and folders are passed over without a word; any other name
// is skipped as "not a .txt file".
//
// Each file's text is normalised first (normaliseText): a byte order mark
// is dropped, UTF-16 becomes UTF-8, text that is not UTF-8 is read as
// Windows Latin-1, and CR LF and CR become LF. A file with a NUL or another
// control character (but tab and line breaks) is not text.
//
// Then, by its header (record.h):
//   - our header, an id the app holds, and the text changed since it was
//     written (its hash line no longer matches): a changed record, put as a
//     new revision unless it now says what the store already holds;
//   - our header, unchanged: a copy, nothing to do (the card copy keeps it
//     up to date);
//   - our header and an id deleted on this device: brought back, with its
//     id, if it was changed on the computer since; passed over if not (the
//     card copy removes it);
//   - our header and an id the app does not know: a new record with that id;
//   - no header: a new record with a new id. Its file gets our header
//     afterwards and the record's name (backups.h, the write-back). An
//     empty file is skipped.
// Line breaks at the very end of a body are dropped, so an editor that adds
// one at the end of a file changes nothing. A body larger than the app's
// limit is skipped.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "collection.h"
#include "memory.h"
#include "record.h"

namespace store {

// What the store needs to know about an app to bring its files in.
using TitleFn = std::string (*)(std::string_view body);
struct AppRules {
  const char* label = "";   // "Memos": Preferences > Storage
  const char* one = "";     // "memo"
  const char* many = "";    // "memos"
  uint16_t v = 1;           // the app's record version
  size_t maxBody = 4000;    // the largest body, in bytes
  TitleFn title = nullptr;  // a record's title from its body; null: none
  // Puts a record read from the card (Import, Restore) into the app's own
  // form: its fields and body as the app writes them, and its title.
  // Null: as read.
  std::function<void(Incoming& in)> normalise;
};

// The largest file Import reads. Larger ones are skipped as too large.
constexpr size_t kImportReadMax = 64 * 1024;

// A file in an app's folder, as the worker found it.
struct ScannedFile {
  enum class Status : uint8_t { Read, TooLarge, Unreadable };
  std::string name;
  Status status = Status::Read;
  List<uint8_t> bytes;
};

// Why a file was skipped.
enum class Skip : uint8_t { NotTxt, TooLarge, NotText, Unreadable, DamagedHeader, BadField, Duplicate, Empty };
constexpr int kSkipKinds = 8;
const char* skipName(Skip s);   // "too_large", for log lines
const char* skipWords(Skip s);  // "too large", for the screen

// False when the bytes are not text (see above). `out` is UTF-8 with LF.
bool normaliseText(const uint8_t* p, size_t n, std::string& out);
// The text without the line breaks at its end.
std::string_view trimEnd(std::string_view s);

struct ImportItem {
  bool added = false;  // a new record; false: a new revision of `rec.id`
  std::string file;    // its name in the app's folder
  Incoming rec;
};

struct ImportPlan {
  std::string app;  // the collection's name
  std::vector<ImportItem> items;
  int changed = 0, added = 0;
  std::vector<std::pair<std::string, Skip>> skipped;  // file name, why
  int skippedBy(Skip s) const;
};

// What Import would do with `files`, against what `c` holds now.
ImportPlan planImport(const Collection& c, const AppRules& rules, const std::vector<ScannedFile>& files);

}  // namespace store
