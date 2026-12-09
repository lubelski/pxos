// What PxOS and the Drive image tell each other (docs/drive.md). Pure C++,
// shared by both images and tested on the host (test/host/test_drive.cpp).
//
// Drive is a firmware image of its own, in the second app slot (app1), so
// that PxOS (app0) carries none of TinyUSB's buffers. PxOS hands over by
// restart, and the two images share nothing in memory, so they talk through
// NVS, namespace kNvsNamespace:
//
//   1. PxOS's Drive app writes a Handoff (kHandoffKey), removes any old
//      Result, sets the boot partition to app1 and restarts.
//   2. The Drive image, first thing, sets the boot partition back to app0,
//      so any reset from then on lands in PxOS. It reads the Handoff, shares
//      the card, writes a Result (kResultKey) with the Handoff's session
//      number, and restarts.
//   3. PxOS, at boot, finds a Handoff: the Result with its number says how
//      the share went (reportOf()), and no Result means the Drive image
//      stopped without writing one (a power loss, a crash). PxOS removes
//      both and shows the Drive app's result screen.
//
// Each record is a fixed number of bytes with a magic word, the record
// format and a CRC-32, so a record from another format or a damaged one
// reads as none. The Drive image carries an ImageId at a fixed place in its
// image file, so PxOS can tell, before restarting into app1, that app1
// holds a Drive image that speaks this record format.
#pragma once

#include <cstddef>
#include <cstdint>

#include "drive_session.h"

namespace drive {

// Both images must agree on it: a change to a record's bytes bumps it.
constexpr uint32_t kRecordFormat = 1;
constexpr const char* kNvsNamespace = "drive";
constexpr const char* kHandoffKey = "handoff";
constexpr const char* kResultKey = "result";
// A build id, "b123 0123abc+", with its terminating zero.
constexpr size_t kBuildBytes = 24;

// PxOS to the Drive image.
struct Handoff {
  uint32_t session = 0;     // PxOS's number for this share; the Result carries it back
  uint8_t orientation = 0;  // ui::Orientation, so Drive's screens are held as PxOS's
  uint8_t fontFamily = 0;   // ui::FontFamily, the default font
  uint16_t noHostS = 180;   // SessionTiming::noHostMs, in seconds
  char build[kBuildBytes] = {};  // PxOS's build id, for the log
};
constexpr size_t kHandoffBytes = 48;
void encodeHandoff(const Handoff& h, uint8_t out[kHandoffBytes]);
bool decodeHandoff(const uint8_t* in, size_t len, Handoff& out);

// A FAT volume's own record of whether it was closed cleanly
// (fat_volume.h): a computer marks it open when it mounts the volume and
// closed when it ejects it.
enum class FatState : uint8_t { Unknown = 0, Clean = 1, Dirty = 2, NotFat = 3 };
const char* fatStateName(FatState f);

// The Drive image to PxOS.
struct Result {
  uint32_t session = 0;
  End end = End::None;
  bool started = false;    // USB started and the card was shared
  bool hostSetUp = false;  // a computer set the drive up
  bool forced = false;     // the power button ended it while the computer held the drive
  FatState fatBefore = FatState::Unknown;
  FatState fatAfter = FatState::Unknown;
  uint32_t seconds = 0;
  // From the computer setting the drive up to its eject; UINT32_MAX when
  // either did not happen.
  uint32_t ejectAfterMs = UINT32_MAX;
  uint64_t cardBytes = 0;
  uint64_t readBytes = 0;
  uint64_t writtenBytes = 0;
  uint32_t readMs = 0;   // time spent inside card reads
  uint32_t writeMs = 0;  // and writes
  uint32_t errors = 0;
  int32_t lastError = 0;  // the card driver's last esp_err_t
  uint16_t ejects = 0;
  uint16_t suspends = 0;
  char build[kBuildBytes] = {};  // the Drive image's build id
};
constexpr size_t kResultBytes = 112;
void encodeResult(const Result& r, uint8_t out[kResultBytes]);
bool decodeResult(const uint8_t* in, size_t len, Result& out);

// The Drive image's identity, kImageIdBytes at kImageIdOffset in its image
// file: right after ESP-IDF's esp_app_desc_t (256 bytes at 0x20), where the
// linker puts the section .rodata_custom_desc. The Drive image defines it
// as kDriveImageId (drive_image/drive_main.cpp); scripts/package.sh checks
// that the built image has it there.
constexpr uint32_t kImageIdOffset = 0x120;
constexpr size_t kImageIdBytes = 48;
struct ImageIdBytes {
  char magic[8];  // "PXOSDRV"
  uint32_t format;  // kRecordFormat
  char build[kBuildBytes];
  uint8_t reserved[12];
};
static_assert(sizeof(ImageIdBytes) == kImageIdBytes, "ImageIdBytes is read from flash as is");
struct ImageId {
  uint32_t format = 0;
  char build[kBuildBytes] = {};
};
// False for anything that is not a Drive image's id (PxOS's own image has
// other bytes there).
bool parseImageId(const uint8_t* in, size_t len, ImageId& out);

// What PxOS makes of a share, for the Drive app's result screen.
enum class Outcome : uint8_t {
  Ejected,         // the computer ejected the card: the clean way
  ComputerLocked,  // ejected within seconds, nothing written: likely refused by a locked computer
  Unplugged,       // the cable came out while the computer held it
  Stopped,         // the power button, held, while the computer held it
  Cancelled,       // the power button, before a computer had it
  NoComputer,      // no computer set the drive up
  Idle,            // the idle backstop
  CardError,       // a card read or write failed
  NoCard,          // the Drive image could not open the card
  UsbError,        // USB did not start
  Lost,            // no Result: the Drive image stopped without writing one
};
const char* outcomeName(Outcome o);

struct Report {
  Outcome outcome = Outcome::Lost;
  bool haveResult = false;
  Result result;
  // The computer may have left the card's file system unfinished: it was
  // marked open after the share, or the share ended while the computer held
  // the drive and the state could not be read.
  bool unclean = false;
  // The Drive image was built from another commit than PxOS (logged only).
  bool buildDiffers = false;
};
// `haveResult`: a Result with the Handoff's session number was found.
// `ejectQuickMs`: an eject this soon after the computer set the drive up,
// with nothing written, reads as ComputerLocked.
Report reportOf(const Handoff& h, bool haveResult, const Result& r, const char* pxosBuild,
                uint32_t ejectQuickMs = 10000);

// Copies a build id into a record's field, cut to fit, always terminated.
void copyBuild(char (&dst)[kBuildBytes], const char* src);

// The CRC-32 the records carry (IEEE, as zlib's).
uint32_t crc32(const uint8_t* p, size_t n);

}  // namespace drive
