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

}  // namespace net
