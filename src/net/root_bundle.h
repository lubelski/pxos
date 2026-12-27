// The root certificates an HTTPS fetch checks a server against (docs/web.md):
// Mozilla's list, as curl publishes it (third_party/mozilla-ca/cacert.pem),
// turned into ESP-IDF 5.5's certificate bundle by scripts/make_root_bundle.py
// (root_bundle_data.cpp, generated). The device hands it to mbedTLS through
// esp_crt_bundle_set(); it lives in flash, read in place.
//
// The form: n little-endian uint32 offsets, one per certificate, then each
// certificate as a uint16 name length, a uint16 key length, its subject name
// and its public key (DER), sorted by name. rootBundleValid() checks it as
// ESP-IDF's esp_crt_bundle_init() does, for the host tests.
//
// rootsVouchFor() and certDateFlags() are the certificate check's own
// decisions, with no mbedTLS in them: root_bundle_mbedtls.cpp calls them for
// each certificate of the chain mbedTLS builds, and the host tests call them
// with real certificates and a pretend date.
#pragma once

#include <cstddef>
#include <cstdint>

namespace net {

extern const uint8_t kRootBundle[];
extern const size_t kRootBundleBytes;
extern const int kRootBundleCerts;

// True when `data` is a bundle ESP-IDF would take: its offsets consistent,
// each certificate where the one before ends, and the names in order.
bool rootBundleValid(const uint8_t* data, size_t len, int& certs);

// A field of a certificate, as DER: a name (the whole SEQUENCE) or a public
// key (the whole SubjectPublicKeyInfo), the same bytes the bundle holds.
struct Der {
  const uint8_t* p = nullptr;
  size_t len = 0;
};

// What rootsVouchFor() reads of one certificate of the chain.
struct ChainCert {
  Der issuer;
  Der subject;
  Der publicKey;
};

// mbedTLS's certificate flags (MBEDTLS_X509_BADCERT_* in mbedtls/x509.h)
// that rootsVouchFor() reads; root_bundle_mbedtls.cpp checks they match.
constexpr uint32_t kCertExpired = 0x01;
constexpr uint32_t kCertNotTrusted = 0x08;
constexpr uint32_t kCertFuture = 0x0200;
constexpr uint32_t kCertBadMd = 0x4000;
constexpr uint32_t kCertBadPk = 0x8000;

// Whether the certificate being judged is signed by the holder of a root's
// public key (`key`, DER SubjectPublicKeyInfo). The device's verifies the
// signature with mbedTLS; `ctx` is the certificate.
using SignedWith = bool (*)(void* ctx, const uint8_t* key, size_t keyLen);

// Whether the roots in `bundle` settle a certificate's flags, so that the
// certificate check may clear them. mbedTLS builds the chain from the
// certificates the server sent, checking each signature, dates and the host
// name, then hands over each certificate from the top down with its flags
// and its depth (0 for the server's own). It sets kCertNotTrusted on the top
// one, since it has no roots of its own here, and on any whose signature did
// not verify with the key of the certificate above it. The roots vouch for a
// certificate in one of two ways:
//
// - Signed by a root, as ESP-IDF's esp_crt_bundle decides: kCertNotTrusted
//   is the only fault (kCertBadMd aside), a root's name is the certificate's
//   issuer, and the certificate verifies with that root's key.
// - A root itself, in another form: a server may send the root's
//   cross-signed copy, the same name and key signed by an older root that
//   has since left Mozilla's list. Below the server's own certificate (depth
//   1 and up), a certificate whose subject name and public key are byte for
//   byte a root's stands for that root; mbedTLS has already checked that the
//   certificate under it verifies with that key. Its own signature, dates and
//   signature algorithm say only how the older root vouched for it, so
//   kCertExpired, kCertFuture, kCertBadMd and kCertBadPk beside
//   kCertNotTrusted do not count against it, as a root's dates do not (the
//   bundle has none). Any other flag does.
//
// False leaves the flags as mbedTLS set them, and the handshake fails.
bool rootsVouchFor(const uint8_t* bundle, size_t bundleLen, const ChainCert& cert, int depth, uint32_t flags,
                   SignedWith signedWith, void* ctx);

// --- Dates ---
//
// The framework's mbedTLS is built without MBEDTLS_HAVE_TIME_DATE, so it
// never sets kCertExpired or kCertFuture: the certificate check sets them
// itself, from the device's clock, before it asks rootsVouchFor(). That
// still lets a root's own other form through out of date, as above, and
// nothing else.

// A certificate's notBefore or notAfter, in UTC, as mbedTLS parses it
// (mbedtls_x509_time, read with or without MBEDTLS_HAVE_TIME_DATE).
struct CertTime {
  int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
};

// How far the device's clock may be from UTC: it keeps the local time the
// person set, with no time zone (ui/clock.h), so a day either way covers
// every zone and a clock set by hand a little off. A certificate is
// out of date when it ended more than this before the clock, or starts
// more than this after it.
constexpr int64_t kClockSlackSeconds = 24 * 60 * 60;

// kCertExpired and kCertFuture for a certificate valid from `from` to `to`,
// by the device's clock `clockSeconds` (seconds since 2000-01-01, as
// ui/clock.h counts), with kClockSlackSeconds of slack.
uint32_t certDateFlags(const CertTime& from, const CertTime& to, int64_t clockSeconds);

// True when a refused handshake's flags are dates and nothing else, so a
// wrong date on the device may be why. False for no flags, and for
// mbedTLS's fatal error's 0xffffffff.
constexpr bool certOnlyOutOfDate(uint32_t flags) {
  return flags != 0 && (flags & ~(kCertExpired | kCertFuture)) == 0;
}

}  // namespace net
