// Host tests for sync's pairing and sealed sessions, the device's side
// (src/store/sync_secure.h):
//
// - The shared format file sync-tests/formats/noise-session.txt, which the
//   desktop's Rust tests write with snow: given the same keys and the Mac's
//   bytes, the device must send the file's bytes exactly and read the Mac's
//   message from them.
// - A sealed link that refuses a tampered frame, a frame replayed or out of
//   order, and a frame cut short; the Mac's error lines.
// - Pairing over a socket pair against a Mac played here with mbedTLS's
//   J-PAKE server: the same code pairs, another does not, and a Mac whose
//   confirmation does not match is not kept.
// - The pairing's NVS form and the code's shape.
// - Zero-length GCM, which the device's mbedTLS (ESP-IDF's hardware port)
//   refuses when given a null pointer: on a computer sync_secure.cpp refuses
//   a null the same way, so the handshake (two empty payloads) and an empty
//   frame here fail as they would on the device if one slipped through.
// - This device's own crypto failing (forced): reason "crypto", not
//   "handshake" or tampering.
//
// The live tests against the desktop's own Noise and J-PAKE (snow, and
// mbedTLS through Rust) are the shared suite's: scripts/sync_test.sh.
//
// Build and run: scripts/host_test.sh (from the repo's root).

#include <mbedtls/ecjpake.h>
#include <mbedtls/gcm.h>
#include <mbedtls/hkdf.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../../src/store/sync.h"
#include "../../src/store/sync_secure.h"

using namespace store;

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

std::string unhex(const std::string& h) {
  std::string out;
  for (size_t i = 0; i + 1 < h.size(); i += 2) out.push_back(static_cast<char>(std::stoi(h.substr(i, 2), nullptr, 16)));
  return out;
}

std::string hex(const uint8_t* p, size_t n) {
  std::string s;
  char b[3];
  for (size_t i = 0; i < n; ++i) {
    std::snprintf(b, sizeof(b), "%02x", p[i]);
    s += b;
  }
  return s;
}

std::map<std::string, std::string> readFormat(const char* path) {
  std::map<std::string, std::string> out;
  std::ifstream f(path);
  std::string line;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    const size_t sp = line.find(' ');
    out[line.substr(0, sp)] = line.substr(sp + 1);
  }
  return out;
}

const uint8_t* u8(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }

// Everything the link holds for the reader, read through.
std::string readAll(SyncLink& link, int& last) {
  std::string out;
  uint8_t buf[700];
  for (;;) {
    last = link.receive(buf, sizeof(buf));
    if (last <= 0) return out;
    out.append(reinterpret_cast<char*>(buf), static_cast<size_t>(last));
  }
}

Pairing filePairing(const std::map<std::string, std::string>& f) {
  Pairing p;
  p.id = "00112233445566ff";
  p.desktop = 0x0d0d0d0d;
  const std::string psk = unhex(f.at("psk"));
  std::memcpy(p.key.data(), psk.data(), 32);
  return p;
}

// --- The shared Noise session -------------------------------------------------------

void test_noise_session_file() {
  const auto f = readFormat("sync-tests/formats/noise-session.txt");
  CHECK(f.count("device-sends") && f.count("mac-sends"));
  if (!f.count("device-sends")) return;
  const Pairing p = filePairing(f);
  const std::string e = unhex(f.at("device-ephemeral"));
  const std::string macSends = unhex(f.at("mac-sends"));
  const std::string plain1 = unhex(f.at("device-plain-1")), plain2 = unhex(f.at("device-plain-2"));
  const std::string macPlain = unhex(f.at("mac-plain-1"));

  MemorySyncLink link;
  link.input = macSends;
  SecureReport rep;
  auto secure = openSecureSession(link, f.at("hello") + "\n", p, rep, u8(e));
  CHECK(secure && rep.ok);
  if (!secure) return;
  CHECK(secure->send(u8(plain1), plain1.size()));
  int last = 0;
  CHECK(readAll(*secure, last) == macPlain);
  CHECK(last == 0 && !secure->tampered());
  CHECK(secure->send(u8(plain2), plain2.size()));
  CHECK(link.output == unhex(f.at("device-sends")));
  if (link.output != unhex(f.at("device-sends"))) {
    std::fprintf(stderr, "  device sent %s\n", hex(u8(link.output), link.output.size()).substr(0, 400).c_str());
  }
}

// The Mac's bytes from the file, its frames changed by `change`, read by a
// device that opened the session: what the device's link then gives.
struct Read {
  std::string plain;
  int last = 0;
  bool tampered = false;
};
Read readChanged(void (*change)(std::string& frames)) {
  const auto f = readFormat("sync-tests/formats/noise-session.txt");
  const std::string e = unhex(f.at("device-ephemeral"));
  std::string mac = unhex(f.at("mac-sends"));
  const size_t opening = std::strlen("noise bytes=48\n") + 49;
  std::string frames = mac.substr(opening);
  change(frames);
  MemorySyncLink link;
  link.input = mac.substr(0, opening) + frames;
  SecureReport rep;
  auto secure = openSecureSession(link, f.at("hello") + "\n", filePairing(f), rep, u8(e));
  Read r;
  if (!secure) return r;
  r.plain = readAll(*secure, r.last);
  r.tampered = secure->tampered();
  return r;
}

void test_sealed_link_refuses() {
  const auto f = readFormat("sync-tests/formats/noise-session.txt");
  const std::string macPlain = unhex(f.at("mac-plain-1"));
  // As sent: the message, then the Mac closed.
  Read r = readChanged([](std::string&) {});
  CHECK(r.plain == macPlain && r.last == 0 && !r.tampered);
  // One bit of the ciphertext flipped: nothing of the frame is given.
  r = readChanged([](std::string& s) { s[5] ^= 0x20; });
  CHECK(r.plain.empty() && r.last == -1 && r.tampered);
  // The tag flipped.
  r = readChanged([](std::string& s) { s.back() ^= 1; });
  CHECK(r.plain.empty() && r.last == -1 && r.tampered);
  // The frame sent twice (replayed, or reordered): the second is refused.
  r = readChanged([](std::string& s) { s += s; });
  CHECK(r.plain == macPlain && r.last == -1 && r.tampered);
  // Cut inside the frame: an error, not a close, and nothing given.
  r = readChanged([](std::string& s) { s.resize(s.size() - 3); });
  CHECK(r.plain.empty() && r.last == -1 && !r.tampered);
  // A length the device does not take.
  r = readChanged([](std::string& s) { s = std::string("\xff\xff", 2) + s.substr(2); });
  CHECK(r.plain.empty() && r.last == -1 && r.tampered);
}

// A sealed frame by hand, as a Mac would send it: AES-256-GCM of `plain`
// under `key` at nonce `n`, with its length before it.
std::string frame(const uint8_t key[32], uint64_t n, const std::string& plain) {
  uint8_t iv[12] = {};
  for (int i = 0; i < 8; ++i) iv[4 + i] = static_cast<uint8_t>(n >> (56 - 8 * i));
  std::string out(2 + plain.size() + 16, '\0');
  out[0] = static_cast<char>((plain.size() + 16) >> 8);
  out[1] = static_cast<char>(plain.size() + 16);
  uint8_t none[1] = {0}, sink[1];
  mbedtls_gcm_context g;
  mbedtls_gcm_init(&g);
  mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256);
  uint8_t* o = reinterpret_cast<uint8_t*>(&out[2]);
  mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, plain.size(), iv, 12, nullptr, 0,
                            plain.empty() ? none : u8(plain), plain.empty() ? sink : o, 16, o + plain.size());
  mbedtls_gcm_free(&g);
  return out;
}

// Empty frames: taken and skipped, the next one read, in the build that
// refuses a null as the device's GCM does.
void test_empty_frames() {
  uint8_t mine[32], theirs[32];
  for (int i = 0; i < 32; ++i) {
    mine[i] = static_cast<uint8_t>(i);
    theirs[i] = static_cast<uint8_t>(100 + i);
  }
  MemorySyncLink link;
  link.input = frame(theirs, 0, "") + frame(theirs, 1, "") + frame(theirs, 2, "hi") + frame(theirs, 3, "");
  SecureLink s(link, mine, theirs);
  int last = 0;
  CHECK(readAll(s, last) == "hi");
  CHECK(last == 0 && !s.tampered() && !s.cryptoFailed());
  // Nothing sent for nothing.
  CHECK(s.send(u8(std::string("x")), 0) && link.output.empty());
}

// This device's own GCM refusing a call (forced, as ESP-IDF's would refuse a
// null): reason "crypto" with where and mbedTLS's code, not the Mac's fault.
void test_local_crypto_failures() {
  const auto f = readFormat("sync-tests/formats/noise-session.txt");
  const std::string e = unhex(f.at("device-ephemeral"));
  const std::string hello = f.at("hello") + "\n";
  // Sealing the first message's empty payload: nothing is sent.
  failSyncCryptoForTests("gcm_seal");
  MemorySyncLink link;
  link.input = unhex(f.at("mac-sends"));
  SecureReport rep;
  CHECK(!openSecureSession(link, hello, filePairing(f), rep, u8(e)) && std::string(rep.reason) == "crypto");
  CHECK(link.output.empty());
  CHECK(std::string(lastSyncCryptoError().where) == "gcm_seal" && lastSyncCryptoError().code == MBEDTLS_ERR_GCM_BAD_INPUT);
  // Opening the Mac's answer: "crypto", not "handshake".
  failSyncCryptoForTests("gcm_open");
  link = MemorySyncLink();
  link.input = unhex(f.at("mac-sends"));
  CHECK(!openSecureSession(link, hello, filePairing(f), rep, u8(e)) && std::string(rep.reason) == "crypto");
  CHECK(std::string(lastSyncCryptoError().where) == "gcm_open");
  failSyncCryptoForTests(nullptr);
  // In the session: a frame this device cannot open is its failure, not tampering.
  link = MemorySyncLink();
  link.input = unhex(f.at("mac-sends"));
  auto secure = openSecureSession(link, hello, filePairing(f), rep, u8(e));
  CHECK(secure && rep.ok);
  if (!secure) return;
  failSyncCryptoForTests("gcm_open");
  int last = 0;
  CHECK(readAll(*secure, last).empty() && last == -1 && secure->cryptoFailed() && !secure->tampered());
  failSyncCryptoForTests("gcm_seal");
  CHECK(!secure->send(u8(std::string("x")), 1));
  failSyncCryptoForTests(nullptr);
}

void test_handshake_ends() {
  const auto f = readFormat("sync-tests/formats/noise-session.txt");
  const std::string e = unhex(f.at("device-ephemeral"));
  const std::string hello = f.at("hello") + "\n";
  struct Case {
    std::string input;
    const char* reason;
    int version;
  };
  const Case cases[] = {
      {"error reason=not_paired\n", "not_paired", 0},
      {"error reason=version sync=2\n", "version", 2},
      {"error reason=busy\n", "busy", 0},
      {"error reason=whatever\n", "error", 0},
      {"", "closed", 0},
      {"noise bytes=47\n" + std::string(47, 'x') + "\n", "bad_reply", 0},
  };
  for (const Case& c : cases) {
    MemorySyncLink link;
    link.input = c.input;
    SecureReport rep;
    auto secure = openSecureSession(link, hello, filePairing(f), rep, u8(e));
    CHECK(!secure && std::string(rep.reason) == c.reason && rep.desktopVersion == c.version);
  }
  // Another key: the Mac's answer does not authenticate.
  MemorySyncLink link;
  link.input = unhex(f.at("mac-sends"));
  Pairing other = filePairing(f);
  other.key[0] ^= 1;
  SecureReport rep;
  CHECK(!openSecureSession(link, hello, other, rep, u8(e)) && std::string(rep.reason) == "handshake");
  // Not paired: nothing is sent.
  link = MemorySyncLink();
  CHECK(!openSecureSession(link, hello, Pairing(), rep) && std::string(rep.reason) == "not_paired" &&
        link.output.empty());
}

// --- Pairing against a Mac played here ------------------------------------------------

class FdLink : public SyncLink {
 public:
  explicit FdLink(int fd) : fd_(fd) {}
  bool send(const uint8_t* d, size_t n) override {
    while (n > 0) {
      const ssize_t w = ::write(fd_, d, n);
      if (w <= 0) return false;
      d += w;
      n -= static_cast<size_t>(w);
    }
    return true;
  }
  int receive(uint8_t* b, size_t max) override {
    const ssize_t n = ::read(fd_, b, max);
    return n < 0 ? -1 : static_cast<int>(n);
  }
  std::string line() {
    std::string s;
    uint8_t c;
    while (receive(&c, 1) == 1 && c != '\n') s.push_back(static_cast<char>(c));
    return s;
  }
  std::string counted(const std::string& head) {
    const size_t n = std::stoul(head.substr(head.find("bytes=") + 6));
    std::string b(n + 1, '\0');
    size_t got = 0;
    while (got < b.size()) {
      const int r = receive(reinterpret_cast<uint8_t*>(&b[got]), b.size() - got);
      if (r <= 0) return "";
      got += static_cast<size_t>(r);
    }
    b.pop_back();
    return b;
  }

 private:
  int fd_;
};

int testRandom(void*, unsigned char* out, size_t n) {
  syncRandom(out, n);
  return 0;
}

std::string countedMsg(const std::string& b) { return "pake bytes=" + std::to_string(b.size()) + "\n" + b + "\n"; }

// The Mac's side, as desktop/pxos-desktop-sync/src/pairing.rs does it.
void playMac(int fd, std::string code, bool badConfirm) {
  FdLink link(fd);
  const std::string hello = link.line();
  const std::string r1 = link.counted(link.line());
  mbedtls_sha256_context t;
  mbedtls_sha256_init(&t);
  mbedtls_sha256_starts(&t, 0);
  auto add = [&](const std::string& s) { mbedtls_sha256_update(&t, u8(s), s.size()); };
  add(hello + "\n");
  add(countedMsg(r1));
  mbedtls_ecjpake_context j;
  mbedtls_ecjpake_init(&j);
  mbedtls_ecjpake_setup(&j, MBEDTLS_ECJPAKE_SERVER, MBEDTLS_MD_SHA256, MBEDTLS_ECP_DP_SECP256R1, u8(code), code.size());
  mbedtls_ecjpake_read_round_one(&j, u8(r1), r1.size());
  unsigned char buf[1024];
  size_t n = 0;
  mbedtls_ecjpake_write_round_one(&j, buf, sizeof(buf), &n, testRandom, nullptr);
  std::string out = countedMsg(std::string(reinterpret_cast<char*>(buf), n));
  mbedtls_ecjpake_write_round_two(&j, buf, sizeof(buf), &n, testRandom, nullptr);
  out += countedMsg(std::string(reinterpret_cast<char*>(buf), n));
  add(out);
  link.send(u8(out), out.size());
  const std::string c2 = link.counted(link.line());
  add(countedMsg(c2));
  mbedtls_ecjpake_read_round_two(&j, u8(c2), c2.size());
  unsigned char secret[32], th[32], kd[32], km[32];
  mbedtls_ecjpake_derive_secret(&j, secret, 32, &n, testRandom, nullptr);
  mbedtls_ecjpake_free(&j);
  mbedtls_sha256_finish(&t, th);
  mbedtls_sha256_free(&t);
  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  mbedtls_hkdf(md, th, 32, secret, 32, u8(std::string("pxos pairing device")), 19, kd, 32);
  mbedtls_hkdf(md, th, 32, secret, 32, u8(std::string("pxos pairing mac")), 16, km, 32);
  unsigned char mac[32];
  mbedtls_md_hmac(md, kd, 32, th, 32, mac);
  const std::string confirm = link.line();
  if (confirm != "confirm hmac=" + hex(mac, 32)) {
    const std::string e = "error reason=code\n";
    link.send(u8(e), e.size());
    ::close(fd);
    return;
  }
  const std::string ids = "id=0123456789abcdef desktop=0d0d0d0d";
  const std::string m = std::string(reinterpret_cast<char*>(th), 32) + ids;
  mbedtls_md_hmac(md, km, 32, u8(m), m.size(), mac);
  if (badConfirm) mac[0] ^= 1;
  const std::string paired = "paired " + ids + " hmac=" + hex(mac, 32) + "\n";
  link.send(u8(paired), paired.size());
  ::close(fd);
}

SecureReport pairWith(const std::string& deviceCode, const std::string& macCode, bool badConfirm, Pairing& out) {
  int fds[2];
  socketpair(AF_UNIX, SOCK_STREAM, 0, fds);
  std::thread mac(playMac, fds[1], macCode, badConfirm);
  FdLink link(fds[0]);
  const SecureReport rep = runDevicePairing(link, syncHelloLine(0x5eed0001, "memos", "b80", "new"), deviceCode, out);
  mac.join();
  ::close(fds[0]);
  return rep;
}

void test_pairing() {
  Pairing p;
  SecureReport rep = pairWith("482913", "482913", false, p);
  CHECK(rep.ok && std::string(rep.reason) == "none");
  CHECK(p.set() && p.id == "0123456789abcdef" && p.desktop == 0x0d0d0d0d);
  // The key is the exchange's, not zero.
  CHECK((p.key != std::array<uint8_t, kPairKeyBytes>{}));
  // Another code: the Mac says so, and nothing is kept.
  Pairing q;
  rep = pairWith("482913", "482914", false, q);
  CHECK(!rep.ok && std::string(rep.reason) == "code" && !q.set());
  // A Mac whose confirmation does not match: not the Mac the code was typed into.
  rep = pairWith("111111", "111111", true, q);
  CHECK(!rep.ok && std::string(rep.reason) == "confirm" && !q.set());
  // The Mac's error lines while the person is to type.
  for (const char* why : {"cancelled", "timeout", "busy"}) {
    MemorySyncLink link;
    link.input = std::string("error reason=") + why + "\n";
    rep = runDevicePairing(link, syncHelloLine(1, "memos", "b80", "new"), "123456", q);
    CHECK(!rep.ok && std::string(rep.reason) == why && !q.set());
    CHECK(link.output.rfind("pxos-sync 6 hello store=00000001 app=memos firmware=b80 pair=new\npake bytes=", 0) == 0);
  }
}

void test_pairing_kept_and_code() {
  Pairing p;
  p.id = "0123456789abcdef";
  p.desktop = 0x0d0d0d0d;
  for (size_t i = 0; i < p.key.size(); ++i) p.key[i] = static_cast<uint8_t>(i * 3);
  const std::vector<uint8_t> b = p.bytes();
  CHECK(b.size() == 53 && b[0] == 1);
  Pairing back;
  CHECK(Pairing::parse(b.data(), b.size(), back) && back.id == p.id && back.desktop == p.desktop &&
        back.key == p.key);
  CHECK(!Pairing::parse(b.data(), b.size() - 1, back));
  std::vector<uint8_t> bad = b;
  bad[3] = 'z';
  CHECK(!Pairing::parse(bad.data(), bad.size(), back));
  std::set<std::string> codes;
  for (int i = 0; i < 200; ++i) {
    const std::string c = makePairCode();
    CHECK(c.size() == 6 && c.find_first_not_of("0123456789") == std::string::npos);
    codes.insert(c);
  }
  CHECK(codes.size() > 190);
  CHECK(syncHelloLine(0x5eed0001, "memos", "b80 x", "new") ==
        "pxos-sync 6 hello store=5eed0001 app=memos firmware=b80_x pair=new\n");
}

}  // namespace

int main() {
  test_noise_session_file();
  test_sealed_link_refuses();
  test_empty_frames();
  test_local_crypto_failures();
  test_handshake_ends();
  test_pairing();
  test_pairing_kept_and_code();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
