#include "root_bundle_mbedtls.h"

#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509.h>

#include "root_bundle.h"

static_assert(net::kCertExpired == MBEDTLS_X509_BADCERT_EXPIRED, "mbedTLS's flag values");
static_assert(net::kCertNotTrusted == MBEDTLS_X509_BADCERT_NOT_TRUSTED, "mbedTLS's flag values");
static_assert(net::kCertFuture == MBEDTLS_X509_BADCERT_FUTURE, "mbedTLS's flag values");
static_assert(net::kCertBadMd == MBEDTLS_X509_BADCERT_BAD_MD, "mbedTLS's flag values");
static_assert(net::kCertBadPk == MBEDTLS_X509_BADCERT_BAD_PK, "mbedTLS's flag values");

namespace net {

namespace {

// SignedWith for the device: the certificate's signature (over its
// TBSCertificate, with its own signature algorithm) verified with a root's
// public key, the steps ESP-IDF's esp_crt_bundle takes.
bool signedWith(void* ctx, const uint8_t* key, size_t keyLen) {
  const mbedtls_x509_crt* crt = static_cast<const mbedtls_x509_crt*>(ctx);
  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(crt->MBEDTLS_PRIVATE(sig_md));
  if (md == nullptr) return false;
  unsigned char hash[MBEDTLS_MD_MAX_SIZE];
  if (mbedtls_md(md, crt->tbs.p, crt->tbs.len, hash) != 0) return false;
  mbedtls_pk_context pk;
  mbedtls_pk_init(&pk);
  const bool ok = mbedtls_pk_parse_public_key(&pk, key, keyLen) == 0 &&
                  mbedtls_pk_can_do(&pk, crt->MBEDTLS_PRIVATE(sig_pk)) &&
                  mbedtls_pk_verify_ext(crt->MBEDTLS_PRIVATE(sig_pk), crt->MBEDTLS_PRIVATE(sig_opts), &pk,
                                        crt->MBEDTLS_PRIVATE(sig_md), hash, mbedtls_md_get_size(md),
                                        crt->MBEDTLS_PRIVATE(sig).p, crt->MBEDTLS_PRIVATE(sig).len) == 0;
  mbedtls_pk_free(&pk);
  return ok;
}

CertTime certTime(const mbedtls_x509_time& t) {
  CertTime c;
  c.year = t.year;
  c.month = t.mon;
  c.day = t.day;
  c.hour = t.hour;
  c.minute = t.min;
  c.second = t.sec;
  return c;
}

}  // namespace

int verifyWithRootBundle(void* clock, mbedtls_x509_crt* crt, int depth, uint32_t* flags) {
  if (clock != nullptr)
    *flags |= certDateFlags(certTime(crt->valid_from), certTime(crt->valid_to), *static_cast<const int64_t*>(clock));
  ChainCert cert;
  cert.issuer = {crt->issuer_raw.p, crt->issuer_raw.len};
  cert.subject = {crt->subject_raw.p, crt->subject_raw.len};
  cert.publicKey = {crt->pk_raw.p, crt->pk_raw.len};
  if (rootsVouchFor(kRootBundle, kRootBundleBytes, cert, depth, *flags, signedWith, crt)) *flags = 0;
  return 0;
}

}  // namespace net
