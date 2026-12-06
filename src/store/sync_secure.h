// Sync's pairing and its sealed sessions: the device's side (docs/sync.md,
// "Pairing and sealed sessions"). Pure C++ over mbedTLS, no sockets: the
// bytes go through a SyncLink, as a session's do.
//
// Pairing, once per Mac: the device shows a six-digit code, the person types
// it into PxOS Sync, and the two run EC J-PAKE (mbedTLS's, P-256, SHA-256)
// with the code as the password. Each side proves it holds the same secret
// with an HMAC over the exchange, and both keep a 32-byte pairing key.
//
// Every session after: Noise_NNpsk0_25519_AESGCM_SHA256 with the pairing key
// as its PSK, the cleartext hello line as its prologue. Then the session of
// sync.h runs unchanged inside AES-256-GCM frames (SecureLink).
//
// The device's Noise is written here to the Noise spec (revision 34) over
// mbedTLS's X25519, HKDF, SHA-256 and AES-GCM; the desktop's is the snow
// crate. The shared format file sync-tests/formats/noise-session.txt, which
// snow writes, pins the two byte for byte, and the shared suite runs them
// against each other live.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "sync.h"

namespace store {

constexpr size_t kPairKeyBytes = 32;
// The pairing's id, the Mac's: 16 hex digits.
constexpr size_t kPairIdChars = 16;
constexpr int kPairCodeDigits = 6;
// How long the device waits for the Mac's answer while a person types the
// code: the Mac gives them 120 s, and says when they gave up.
constexpr uint32_t kPairWaitMs = 130000;
// The most plaintext one frame carries when sent, and the largest frame
// (with its 16-byte tag) the device takes.
constexpr size_t kSecureFramePlain = 4096;
constexpr size_t kSecureFrameMax = 16384 + 16;

// What the device keeps of a pairing, in NVS (sync-pair).
struct Pairing {
  std::string id;  // the Mac's id for it, 16 hex digits
  uint32_t desktop = 0;
  std::array<uint8_t, kPairKeyBytes> key{};
  bool set() const { return id.size() == kPairIdChars; }
  // NVS's form: a version byte (1), the id, the desktop (4 bytes, little
  // endian), the key: 53 bytes.
  std::vector<uint8_t> bytes() const;
  static bool parse(const uint8_t* data, size_t len, Pairing& out);
};

// Random bytes: the device's hardware generator (esp_fill_random; true
// random while the radio is on, which it always is here), the system's on
// a computer.
void syncRandom(uint8_t* out, size_t n);
// For tests: replaces the source; null puts the system's back.
void setSyncRandomForTests(void (*fill)(uint8_t* out, size_t n));

// Six digits, every one of the million equally likely.
std::string makePairCode();

// How the exchange before a session ended, or a pairing.
struct SecureReport {
  bool ok = false;
  // "none"; "link", "closed" (the Mac closed), "bad_reply", "version",
  // "not_paired" (the Mac holds no pairing by that id), "handshake" (the
  // Mac's answer did not authenticate: another key, or tampered), "code"
  // (the code did not match), "cancelled" (on the Mac), "timeout" (nobody
  // typed it), "busy" (the Mac is pairing with another, or refused pairing
  // for a few seconds after one failed), "confirm" (the Mac's confirmation
  // did not match: not the Mac the code was typed into), "crypto" (mbedTLS
  // refused a call of this device's own: its error, not the Mac's;
  // lastSyncCryptoError() says which), "error" (any other error line).
  const char* reason = "none";
  int desktopVersion = 0;  // when the Mac said its version
  uint32_t ms = 0;         // the exchange's time, by the device's clock
};

// The last time mbedTLS refused one of this device's own calls (a reason
// "crypto"): where ("gcm_seal", "gcm_open", "hkdf", "sha256", "hmac",
// "x25519_public", "x25519_key", "x25519_shared", "jpake_setup",
// "jpake_round_one", "jpake_round_two", "jpake_secret") and mbedTLS's code
// (negative). Kept until the next one; "none" and 0 before any.
struct SyncCryptoError {
  const char* where = "none";
  int code = 0;
};
SyncCryptoError lastSyncCryptoError();
// For tests: every GCM call of that kind ("gcm_seal" or "gcm_open") is
// refused as the device's port would refuse one; null stops it.
void failSyncCryptoForTests(const char* where);

// The session inside AES-256-GCM frames: each a 2-byte big-endian length,
// then the ciphertext and its tag, nonces counting from 0 each way. A frame
// that does not authenticate ends the link: receive() returns -1 and
// tampered() is true. mbedTLS refusing this device's own call ends it too,
// with cryptoFailed() true (lastSyncCryptoError()).
class SecureLink : public SyncLink {
 public:
  SecureLink(SyncLink& inner, const uint8_t sendKey[32], const uint8_t receiveKey[32]);
  ~SecureLink() override;
  bool send(const uint8_t* data, size_t len) override;
  int receive(uint8_t* buf, size_t max) override;
  bool tampered() const { return tampered_; }
  bool cryptoFailed() const { return cryptoFailed_; }

 private:
  SyncLink& inner_;
  uint8_t sendKey_[32], receiveKey_[32];
  uint64_t sendN_ = 0, receiveN_ = 0;
  std::vector<uint8_t> plain_;
  size_t pos_ = 0;
  bool tampered_ = false;
  bool cryptoFailed_ = false;
};

// Starts a sealed session on `link`: sends `helloLine` (syncHelloLine()
// with the pairing's id) and Noise's first message, reads the Mac's.
// Null on failure, with the report saying why. `ephemeral`, for tests: the
// private key to use instead of a random one.
std::unique_ptr<SecureLink> openSecureSession(SyncLink& link, const std::string& helloLine, const Pairing& pairing,
                                              SecureReport& report, const uint8_t* ephemeral = nullptr);

// Pairs with the Mac on `link` as the J-PAKE client: sends `helloLine`
// (syncHelloLine() with "new") and the first round at once, waits up to
// kPairWaitMs while a person types `code` into the Mac, then finishes and
// checks the Mac's confirmation. On success `out` holds the pairing to keep;
// the link stays open, for the session that follows on it.
SecureReport runDevicePairing(SyncLink& link, const std::string& helloLine, const std::string& code, Pairing& out);

}  // namespace store
