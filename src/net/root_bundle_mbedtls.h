// The certificate check against the root bundle (root_bundle.h), as an
// mbedTLS verify callback. web_transport_esp32.cpp sets it on each https
// connection with mbedtls_ssl_set_verify(), in place of the one
// esp_crt_bundle_attach() sets, which looks up only the issuer of the top
// certificate and so refuses a chain that ends in a root's cross-signed
// copy (docs/web.md, "Certificates").
//
// Uses mbedTLS and no Arduino or ESP-IDF header, so it builds against
// upstream mbedTLS 3.6 as well as ESP-IDF's.
#pragma once

#include <cstdint>

#include <mbedtls/x509_crt.h>

namespace net {

// mbedTLS's f_vrfy. When `clock` is not null it points to the device's
// clock, an int64_t of seconds since 2000-01-01 (ui/clock.h), and
// kCertExpired or kCertFuture are added to `*flags` for a certificate out of
// date by it (certDateFlags()); null checks no dates. Then clears `*flags`
// when the roots vouch for `crt` (rootsVouchFor()) and otherwise leaves
// them, so the handshake fails with them (MBEDTLS_ERR_X509_CERT_VERIFY_FAILED,
// the flags in the log). Always returns 0.
int verifyWithRootBundle(void* clock, mbedtls_x509_crt* crt, int depth, uint32_t* flags);

}  // namespace net
