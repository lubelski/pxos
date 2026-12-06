#include "sync_secure.h"

// mbedTLS 3.6's constant_time.h has no extern "C" of its own.
extern "C" {
#include <mbedtls/constant_time.h>
}
#include <mbedtls/ecdh.h>
#include <mbedtls/ecjpake.h>
#include <mbedtls/ecp.h>
#include <mbedtls/gcm.h>
#include <mbedtls/hkdf.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha256.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(ARDUINO)
#include <esp_random.h>
#else
#include <stdlib.h>
#endif

namespace store {

// --- Random numbers ---------------------------------------------------------------

namespace {
void (*randomForTests)(uint8_t*, size_t) = nullptr;
}

void syncRandom(uint8_t* out, size_t n) {
  if (randomForTests) {
    randomForTests(out, n);
    return;
  }
#if defined(ARDUINO)
  esp_fill_random(out, n);
#else
  arc4random_buf(out, n);
#endif
}

void setSyncRandomForTests(void (*fill)(uint8_t*, size_t)) { randomForTests = fill; }

namespace {

// mbedTLS's form of a random source.
int mbedRandom(void*, unsigned char* out, size_t n) {
  syncRandom(out, n);
  return 0;
}

const mbedtls_md_info_t* sha256Info() { return mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); }

void wipe(void* p, size_t n) { mbedtls_platform_zeroize(p, n); }

std::string hex(const uint8_t* p, size_t n) {
  static const char* d = "0123456789abcdef";
  std::string s;
  s.reserve(n * 2);
  for (size_t i = 0; i < n; ++i) {
    s.push_back(d[p[i] >> 4]);
    s.push_back(d[p[i] & 15]);
  }
  return s;
}

bool unhex(std::string_view s, uint8_t* out, size_t n) {
  if (s.size() != n * 2) return false;
  auto v = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  for (size_t i = 0; i < n; ++i) {
    const int hi = v(s[2 * i]), lo = v(s[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = static_cast<uint8_t>(hi << 4 | lo);
  }
  return true;
}

// --- Reading the link exactly: the cleartext lines and messages before a session --

// 1: all n bytes; 0: the link closed before the first; -1: an error, a
// timeout, or a close part way.
int readExact(SyncLink& link, uint8_t* out, size_t n) {
  size_t got = 0;
  while (got < n) {
    const int r = link.receive(out + got, n - got);
    if (r == 0) return got == 0 ? 0 : -1;
    if (r < 0) return -1;
    got += static_cast<size_t>(r);
  }
  return 1;
}

// A line, a byte at a time, so nothing after it is taken from the link.
// Without its LF. 1, 0 or -1 as readExact.
int readLineExact(SyncLink& link, std::string& out) {
  out.clear();
  for (;;) {
    uint8_t c = 0;
    const int r = readExact(link, &c, 1);
    if (r != 1) return out.empty() ? r : -1;
    if (c == '\n') return 1;
    if (out.size() >= kSyncMaxLine) return -1;
    out.push_back(static_cast<char>(c));
  }
}

bool sendBytes(SyncLink& link, const std::string& s) {
  return link.send(reinterpret_cast<const uint8_t*>(s.data()), s.size());
}

// The value of " key=" in a line, up to the next space.
bool lineValue(const std::string& line, const char* key, std::string& out) {
  const std::string k = std::string(" ") + key + "=";
  const size_t at = line.find(k);
  if (at == std::string::npos) return false;
  const size_t from = at + k.size();
  const size_t end = line.find(' ', from);
  out = line.substr(from, end == std::string::npos ? std::string::npos : end - from);
  return true;
}

bool startsWith(const std::string& s, const char* p) { return s.compare(0, std::strlen(p), p) == 0; }

// An error line from the Mac, as a report's reason.
const char* errorReason(const std::string& line, SecureReport& rep) {
  std::string why, sync;
  lineValue(line, "reason", why);
  if (lineValue(line, "sync", sync)) {
    rep.desktopVersion = std::atoi(sync.c_str());
    return "version";
  }
  if (why == "not_paired") return "not_paired";
  if (why == "code") return "code";
  if (why == "cancelled") return "cancelled";
  if (why == "timeout") return "timeout";
  if (why == "busy") return "busy";
  // A Mac from before pairing that accepted only one device.
  if (why == "other_device") return "other_device";
  return "error";
}

// A message of counted bytes: "<verb> bytes=<n>", n bytes, a LF.
std::string countedHead(const char* verb, size_t n) {
  char head[48];
  std::snprintf(head, sizeof(head), "%s bytes=%u\n", verb, static_cast<unsigned>(n));
  return head;
}

// Reads one counted message whose head line is `line`, already read: the
// bytes and their LF. False when the line is not one, or it is cut.
bool readCounted(SyncLink& link, const std::string& line, const char* verb, size_t max, std::vector<uint8_t>& out) {
  if (!startsWith(line, verb) || line.size() <= std::strlen(verb) || line[std::strlen(verb)] != ' ') return false;
  std::string n;
  if (!lineValue(line, "bytes", n) || n.empty() || n.size() > 6) return false;
  const size_t len = std::strtoul(n.c_str(), nullptr, 10);
  if (len == 0 || len > max) return false;
  out.resize(len + 1);
  if (readExact(link, out.data(), out.size()) != 1 || out.back() != '\n') return false;
  out.pop_back();
  return true;
}

// --- AES-256-GCM, Noise's way: a 12-byte nonce of four zero bytes and the
// counter, big-endian ---------------------------------------------------------------

void noiseNonce(uint64_t n, uint8_t iv[12]) {
  std::memset(iv, 0, 4);
  for (int i = 0; i < 8; ++i) iv[4 + i] = static_cast<uint8_t>(n >> (56 - 8 * i));
}

// out: len + 16 bytes.
bool sealGcm(const uint8_t key[32], uint64_t n, const uint8_t* ad, size_t adLen, const uint8_t* in, size_t len,
             uint8_t* out) {
  uint8_t iv[12];
  noiseNonce(n, iv);
  mbedtls_gcm_context g;
  mbedtls_gcm_init(&g);
  const bool ok = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
                  mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, len, iv, 12, ad, adLen, in, out, 16, out + len) ==
                      0;
  mbedtls_gcm_free(&g);
  return ok;
}

// in: len + 16 bytes; out: len bytes. False when it does not authenticate.
bool openGcm(const uint8_t key[32], uint64_t n, const uint8_t* ad, size_t adLen, const uint8_t* in, size_t len,
             uint8_t* out) {
  uint8_t iv[12];
  noiseNonce(n, iv);
  mbedtls_gcm_context g;
  mbedtls_gcm_init(&g);
  const bool ok = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
                  mbedtls_gcm_auth_decrypt(&g, len, iv, 12, ad, adLen, in + len, 16, in, out) == 0;
  mbedtls_gcm_free(&g);
  if (!ok) wipe(out, len);
  return ok;
}

// --- X25519 through mbedTLS's Curve25519 ------------------------------------------

// The public key of a private one (clamped by mbedTLS as RFC 7748 says).
bool x25519Public(const uint8_t priv[32], uint8_t pub[32]) {
  mbedtls_ecp_keypair k;
  mbedtls_ecp_keypair_init(&k);
  size_t olen = 0;
  const bool ok = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_CURVE25519, &k, priv, 32) == 0 &&
                  mbedtls_ecp_keypair_calc_public(&k, mbedRandom, nullptr) == 0 &&
                  mbedtls_ecp_write_public_key(&k, MBEDTLS_ECP_PF_UNCOMPRESSED, &olen, pub, 32) == 0 && olen == 32;
  mbedtls_ecp_keypair_free(&k);
  return ok;
}

// DH(priv, peer): 32 bytes, little endian. False for a peer key mbedTLS
// refuses, or an all-zero result (a low-order point).
bool x25519Shared(const uint8_t priv[32], const uint8_t peer[32], uint8_t out[32]) {
  mbedtls_ecp_keypair k;
  mbedtls_ecp_group grp;
  mbedtls_mpi d, z;
  mbedtls_ecp_point q, p;
  mbedtls_ecp_keypair_init(&k);
  mbedtls_ecp_group_init(&grp);
  mbedtls_mpi_init(&d);
  mbedtls_mpi_init(&z);
  mbedtls_ecp_point_init(&q);
  mbedtls_ecp_point_init(&p);
  const bool ok = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_CURVE25519, &k, priv, 32) == 0 &&
                  mbedtls_ecp_export(&k, &grp, &d, &q) == 0 && mbedtls_ecp_point_read_binary(&grp, &p, peer, 32) == 0 &&
                  mbedtls_ecdh_compute_shared(&grp, &z, &p, &d, mbedRandom, nullptr) == 0 &&
                  mbedtls_mpi_write_binary_le(&z, out, 32) == 0;
  mbedtls_ecp_point_free(&p);
  mbedtls_ecp_point_free(&q);
  mbedtls_mpi_free(&z);
  mbedtls_mpi_free(&d);
  mbedtls_ecp_group_free(&grp);
  mbedtls_ecp_keypair_free(&k);
  return ok;
}

// --- Noise's symmetric state (the Noise spec, section 5.2) ----------------------

constexpr char kNoiseName[] = "Noise_NNpsk0_25519_AESGCM_SHA256";
static_assert(sizeof(kNoiseName) - 1 == 32, "the name is HASHLEN bytes, so h starts as the name itself");

struct Symmetric {
  uint8_t ck[32], h[32], k[32];
  bool hasKey = false;
  uint64_t n = 0;

  Symmetric() {
    std::memcpy(h, kNoiseName, 32);
    std::memcpy(ck, h, 32);
  }
  ~Symmetric() {
    wipe(ck, sizeof(ck));
    wipe(k, sizeof(k));
  }
  void mixHash(const uint8_t* data, size_t len) {
    mbedtls_sha256_context s;
    mbedtls_sha256_init(&s);
    mbedtls_sha256_starts(&s, 0);
    mbedtls_sha256_update(&s, h, 32);
    mbedtls_sha256_update(&s, data, len);
    mbedtls_sha256_finish(&s, h);
    mbedtls_sha256_free(&s);
  }
  // Noise's HKDF(ck, ikm) is RFC 5869's with ck as the salt and no info.
  bool hkdf(const uint8_t* ikm, size_t len, uint8_t* out, size_t outLen) {
    static const uint8_t none = 0;
    return mbedtls_hkdf(sha256Info(), ck, 32, len ? ikm : &none, len, nullptr, 0, out, outLen) == 0;
  }
  bool mixKey(const uint8_t* ikm, size_t len) {
    uint8_t out[64];
    if (!hkdf(ikm, len, out, 64)) return false;
    std::memcpy(ck, out, 32);
    std::memcpy(k, out + 32, 32);
    hasKey = true;
    n = 0;
    wipe(out, sizeof(out));
    return true;
  }
  bool mixKeyAndHash(const uint8_t* ikm, size_t len) {
    uint8_t out[96];
    if (!hkdf(ikm, len, out, 96)) return false;
    std::memcpy(ck, out, 32);
    mixHash(out + 32, 32);
    std::memcpy(k, out + 64, 32);
    hasKey = true;
    n = 0;
    wipe(out, sizeof(out));
    return true;
  }
  // out: len + 16 bytes (the handshake always has a key here).
  bool encryptAndHash(const uint8_t* in, size_t len, uint8_t* out) {
    if (!hasKey || !sealGcm(k, n++, h, 32, in, len, out)) return false;
    mixHash(out, len + 16);
    return true;
  }
  bool decryptAndHash(const uint8_t* in, size_t len, uint8_t* out) {
    if (!hasKey || len < 16 || !openGcm(k, n++, h, 32, in, len - 16, out)) return false;
    mixHash(in, len);
    return true;
  }
  bool split(uint8_t first[32], uint8_t second[32]) {
    uint8_t out[64];
    if (!hkdf(nullptr, 0, out, 64)) return false;
    std::memcpy(first, out, 32);
    std::memcpy(second, out + 32, 32);
    wipe(out, sizeof(out));
    return true;
  }
};

}  // namespace

// --- The pairing as kept --------------------------------------------------------

std::vector<uint8_t> Pairing::bytes() const {
  std::vector<uint8_t> out;
  out.push_back(1);
  out.insert(out.end(), id.begin(), id.end());
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(desktop >> (8 * i)));
  out.insert(out.end(), key.begin(), key.end());
  return out;
}

bool Pairing::parse(const uint8_t* data, size_t len, Pairing& out) {
  if (len != 1 + kPairIdChars + 4 + kPairKeyBytes || data[0] != 1) return false;
  Pairing p;
  p.id.assign(reinterpret_cast<const char*>(data + 1), kPairIdChars);
  uint8_t ignored[kPairIdChars / 2];
  if (!unhex(p.id, ignored, sizeof(ignored))) return false;
  const uint8_t* d = data + 1 + kPairIdChars;
  p.desktop = static_cast<uint32_t>(d[0]) | static_cast<uint32_t>(d[1]) << 8 | static_cast<uint32_t>(d[2]) << 16 |
              static_cast<uint32_t>(d[3]) << 24;
  std::memcpy(p.key.data(), d + 4, kPairKeyBytes);
  out = p;
  return true;
}

std::string makePairCode() {
  // Rejection sampling: 4,294,000,000 is the largest multiple of a million
  // below 2^32, so every code is equally likely.
  uint32_t v = 0;
  do {
    uint8_t b[4];
    syncRandom(b, 4);
    v = static_cast<uint32_t>(b[0]) | static_cast<uint32_t>(b[1]) << 8 | static_cast<uint32_t>(b[2]) << 16 |
        static_cast<uint32_t>(b[3]) << 24;
  } while (v >= 4294000000u);
  char s[8];
  std::snprintf(s, sizeof(s), "%06u", static_cast<unsigned>(v % 1000000u));
  return s;
}

// --- The sealed link --------------------------------------------------------------

SecureLink::SecureLink(SyncLink& inner, const uint8_t sendKey[32], const uint8_t receiveKey[32]) : inner_(inner) {
  std::memcpy(sendKey_, sendKey, 32);
  std::memcpy(receiveKey_, receiveKey, 32);
}

SecureLink::~SecureLink() {
  wipe(sendKey_, sizeof(sendKey_));
  wipe(receiveKey_, sizeof(receiveKey_));
  if (!plain_.empty()) wipe(plain_.data(), plain_.size());
}

bool SecureLink::send(const uint8_t* data, size_t len) {
  std::vector<uint8_t> frame;
  while (len > 0) {
    const size_t n = len < kSecureFramePlain ? len : kSecureFramePlain;
    frame.resize(2 + n + 16);
    frame[0] = static_cast<uint8_t>((n + 16) >> 8);
    frame[1] = static_cast<uint8_t>(n + 16);
    if (!sealGcm(sendKey_, sendN_++, nullptr, 0, data, n, frame.data() + 2)) return false;
    if (!inner_.send(frame.data(), frame.size())) return false;
    data += n;
    len -= n;
  }
  return true;
}

int SecureLink::receive(uint8_t* buf, size_t max) {
  if (tampered_) return -1;
  while (pos_ == plain_.size()) {
    uint8_t head[2];
    const int r = readExact(inner_, head, 2);
    if (r != 1) return r;
    const size_t len = static_cast<size_t>(head[0]) << 8 | head[1];
    if (len < 16 || len > kSecureFrameMax) {
      tampered_ = true;
      return -1;
    }
    std::vector<uint8_t> sealed(len);
    if (readExact(inner_, sealed.data(), len) != 1) return -1;
    plain_.assign(len - 16, 0);
    pos_ = 0;
    if (!openGcm(receiveKey_, receiveN_++, nullptr, 0, sealed.data(), len - 16, plain_.data())) {
      plain_.clear();
      tampered_ = true;
      return -1;
    }
  }
  const size_t n = plain_.size() - pos_ < max ? plain_.size() - pos_ : max;
  std::memcpy(buf, plain_.data() + pos_, n);
  pos_ += n;
  return static_cast<int>(n);
}

// --- The handshake: Noise_NNpsk0, the device the initiator ----------------------
//   -> psk, e      the hello line (the prologue), "noise bytes=48", e and a tag
//   <- e, ee       "noise bytes=48", the Mac's e and a tag

std::unique_ptr<SecureLink> openSecureSession(SyncLink& link, const std::string& helloLine, const Pairing& pairing,
                                              SecureReport& rep, const uint8_t* ephemeral) {
  rep = SecureReport();
  auto fail = [&](const char* why) {
    rep.reason = why;
    return std::unique_ptr<SecureLink>();
  };
  if (!pairing.set()) return fail("not_paired");
  Symmetric s;
  s.mixHash(reinterpret_cast<const uint8_t*>(helloLine.data()), helloLine.size());
  uint8_t e[32], ePub[32];
  if (ephemeral)
    std::memcpy(e, ephemeral, 32);
  else
    syncRandom(e, 32);
  struct Wipe {
    uint8_t* p;
    ~Wipe() { wipe(p, 32); }
  } wipeE{e};
  uint8_t msg1[48];
  if (!s.mixKeyAndHash(pairing.key.data(), 32) || !x25519Public(e, ePub)) return fail("handshake");
  std::memcpy(msg1, ePub, 32);
  s.mixHash(ePub, 32);
  if (!s.mixKey(ePub, 32) || !s.encryptAndHash(nullptr, 0, msg1 + 32)) return fail("handshake");
  std::string out = helloLine + countedHead("noise", 48);
  out.append(reinterpret_cast<const char*>(msg1), 48);
  out += "\n";
  if (!sendBytes(link, out)) return fail("link");

  std::string line;
  const int r = readLineExact(link, line);
  if (r == 0) return fail("closed");
  if (r < 0) return fail("link");
  if (startsWith(line, "error")) return fail(errorReason(line, rep));
  std::vector<uint8_t> msg2;
  if (!readCounted(link, line, "noise", 48, msg2) || msg2.size() != 48) return fail("bad_reply");
  uint8_t dh[32];
  s.mixHash(msg2.data(), 32);
  const bool good = s.mixKey(msg2.data(), 32) && x25519Shared(e, msg2.data(), dh) && s.mixKey(dh, 32) &&
                    s.decryptAndHash(msg2.data() + 32, 16, nullptr);
  wipe(dh, sizeof(dh));
  if (!good) return fail("handshake");
  uint8_t sendKey[32], receiveKey[32];
  if (!s.split(sendKey, receiveKey)) return fail("handshake");
  auto secure = std::make_unique<SecureLink>(link, sendKey, receiveKey);
  wipe(sendKey, 32);
  wipe(receiveKey, 32);
  rep.ok = true;
  return secure;
}

// --- Pairing: EC J-PAKE, the device the client ------------------------------------
//   -> hello line (pair=new), "pake bytes=n" and its round one
//   <- "pake bytes=n" round one, "pake bytes=n" round two (after the person typed)
//   -> "pake bytes=n" its round two, "confirm hmac=<64 hex>"
//   <- "paired id=<16 hex> desktop=<8 hex> hmac=<64 hex>", or an error line
// T is SHA-256 of every byte before the confirm line, both ways in order.
// From the J-PAKE secret S: HKDF-SHA256(S, salt T) with the info "pxos
// pairing device", "pxos pairing mac" and "pxos pairing key". The device's
// confirm is HMAC(device key, T); the Mac's HMAC(mac key, T || "id=<id>
// desktop=<desktop>"). The pairing key is the third.

namespace {

constexpr size_t kPakeMax = 1024;

struct Transcript {
  mbedtls_sha256_context s;
  Transcript() {
    mbedtls_sha256_init(&s);
    mbedtls_sha256_starts(&s, 0);
  }
  ~Transcript() { mbedtls_sha256_free(&s); }
  void add(const void* p, size_t n) { mbedtls_sha256_update(&s, static_cast<const uint8_t*>(p), n); }
  void add(const std::string& t) { add(t.data(), t.size()); }
  void addCounted(const char* verb, const std::vector<uint8_t>& b) {
    add(countedHead(verb, b.size()));
    add(b.data(), b.size());
    add("\n", 1);
  }
  void finish(uint8_t out[32]) { mbedtls_sha256_finish(&s, out); }
};

bool hkdfInfo(const uint8_t secret[32], const uint8_t salt[32], const char* info, uint8_t out[32]) {
  return mbedtls_hkdf(sha256Info(), salt, 32, secret, 32, reinterpret_cast<const uint8_t*>(info), std::strlen(info),
                      out, 32) == 0;
}

bool hmac(const uint8_t key[32], const std::string& msg, uint8_t out[32]) {
  return mbedtls_md_hmac(sha256Info(), key, 32, reinterpret_cast<const uint8_t*>(msg.data()), msg.size(), out) == 0;
}

}  // namespace

SecureReport runDevicePairing(SyncLink& link, const std::string& helloLine, const std::string& code, Pairing& out) {
  SecureReport rep;
  mbedtls_ecjpake_context ctx;
  mbedtls_ecjpake_init(&ctx);
  Transcript t;
  uint8_t secret[32] = {}, keys[3][32] = {};
  auto done = [&](const char* why) {
    rep.reason = why;
    rep.ok = std::strcmp(why, "none") == 0;
    link.setReadTimeoutMs(0);
    mbedtls_ecjpake_free(&ctx);
    wipe(secret, sizeof(secret));
    wipe(keys, sizeof(keys));
    return rep;
  };
  if (code.size() != static_cast<size_t>(kPairCodeDigits)) return done("code");
  if (mbedtls_ecjpake_setup(&ctx, MBEDTLS_ECJPAKE_CLIENT, MBEDTLS_MD_SHA256, MBEDTLS_ECP_DP_SECP256R1,
                            reinterpret_cast<const uint8_t*>(code.data()), code.size()) != 0)
    return done("error");

  std::vector<uint8_t> round(kPakeMax);
  size_t olen = 0;
  if (mbedtls_ecjpake_write_round_one(&ctx, round.data(), round.size(), &olen, mbedRandom, nullptr) != 0)
    return done("error");
  round.resize(olen);
  std::string msg = helloLine + countedHead("pake", round.size());
  msg.append(reinterpret_cast<const char*>(round.data()), round.size());
  msg += "\n";
  t.add(msg);
  if (!sendBytes(link, msg)) return done("link");

  // The Mac's two rounds, once a person has typed the code there.
  link.setReadTimeoutMs(kPairWaitMs);
  std::string line;
  std::vector<uint8_t> theirs[2];
  for (int i = 0; i < 2; ++i) {
    const int r = readLineExact(link, line);
    if (r == 0) return done("closed");
    if (r < 0) return done("link");
    if (startsWith(line, "error")) return done(errorReason(line, rep));
    if (!readCounted(link, line, "pake", kPakeMax, theirs[i])) return done("bad_reply");
    t.addCounted("pake", theirs[i]);
    if (i == 0) link.setReadTimeoutMs(0);
  }
  if (mbedtls_ecjpake_read_round_one(&ctx, theirs[0].data(), theirs[0].size()) != 0 ||
      mbedtls_ecjpake_read_round_two(&ctx, theirs[1].data(), theirs[1].size()) != 0)
    return done("bad_reply");
  round.assign(kPakeMax, 0);
  if (mbedtls_ecjpake_write_round_two(&ctx, round.data(), round.size(), &olen, mbedRandom, nullptr) != 0)
    return done("error");
  round.resize(olen);
  t.addCounted("pake", round);
  msg = countedHead("pake", round.size());
  msg.append(reinterpret_cast<const char*>(round.data()), round.size());
  msg += "\n";
  if (mbedtls_ecjpake_derive_secret(&ctx, secret, sizeof(secret), &olen, mbedRandom, nullptr) != 0 || olen != 32)
    return done("error");
  uint8_t th[32];
  t.finish(th);
  if (!hkdfInfo(secret, th, "pxos pairing device", keys[0]) || !hkdfInfo(secret, th, "pxos pairing mac", keys[1]) ||
      !hkdfInfo(secret, th, "pxos pairing key", keys[2]))
    return done("error");
  uint8_t mine[32];
  if (!hmac(keys[0], std::string(reinterpret_cast<const char*>(th), 32), mine)) return done("error");
  msg += "confirm hmac=" + hex(mine, 32) + "\n";
  if (!sendBytes(link, msg)) return done("link");

  const int r = readLineExact(link, line);
  if (r == 0) return done("closed");
  if (r < 0) return done("link");
  if (startsWith(line, "error")) return done(errorReason(line, rep));
  std::string id, desktop, theirHex;
  uint8_t desk[4], their[32], expect[32];
  if (!startsWith(line, "paired ") || !lineValue(line, "id", id) || !lineValue(line, "desktop", desktop) ||
      !lineValue(line, "hmac", theirHex) || id.size() != kPairIdChars || !unhex(desktop, desk, 4) ||
      !unhex(theirHex, their, 32))
    return done("bad_reply");
  uint8_t idBytes[kPairIdChars / 2];
  if (!unhex(id, idBytes, sizeof(idBytes))) return done("bad_reply");
  if (!hmac(keys[1], std::string(reinterpret_cast<const char*>(th), 32) + "id=" + id + " desktop=" + desktop, expect))
    return done("error");
  if (mbedtls_ct_memcmp(their, expect, 32) != 0) return done("confirm");
  out.id = id;
  out.desktop = static_cast<uint32_t>(desk[0]) << 24 | static_cast<uint32_t>(desk[1]) << 16 |
                static_cast<uint32_t>(desk[2]) << 8 | desk[3];
  std::memcpy(out.key.data(), keys[2], 32);
  return done("none");
}

}  // namespace store
