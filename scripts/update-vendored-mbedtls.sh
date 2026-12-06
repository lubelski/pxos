#!/bin/sh
# Replace the vendored mbedTLS files in third_party/mbedtls/ with those of an
# official mbedTLS release, checked against its SHA-256.
#
#   ./scripts/update-vendored-mbedtls.sh VERSION SHA256
#
# VERSION is a 3.6 release ("3.6.6"), SHA256 the hash the release page gives
# for mbedtls-VERSION.tar.bz2. Keep VERSION the one ESP-IDF builds into the
# firmware (MBEDTLS_VERSION_STRING in the framework's mbedtls/build_info.h),
# so the computer's builds run the device's code.
#
# Only the files PxOS sync's pairing and sessions compile are copied: the list
# below, which is what `cc -MM` names for them under
# third_party/mbedtls/pxos_mbedtls_config.h. A change to that config may need
# more; the build says which. Downloads into a temporary folder deleted on
# exit; changes nothing outside third_party/mbedtls/ but the files listed.
set -eu
cd "$(dirname "$0")/.."

if [ $# -ne 2 ]; then
  echo "usage: $0 VERSION SHA256" >&2
  exit 2
fi
VERSION=$1
SUM=$2
DEST=third_party/mbedtls
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

curl -fsSL -o "$TMP/m.tar.bz2" \
  "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$VERSION/mbedtls-$VERSION.tar.bz2"
GOT=$(shasum -a 256 "$TMP/m.tar.bz2" | cut -d' ' -f1)
if [ "$GOT" != "$SUM" ]; then
  echo "SHA-256 is $GOT, not $SUM" >&2
  exit 1
fi
mkdir "$TMP/x"
tar -xjf "$TMP/m.tar.bz2" -C "$TMP/x"
SRC=$TMP/x/mbedtls-$VERSION

FILES="LICENSE
include/mbedtls/aes.h include/mbedtls/bignum.h include/mbedtls/build_info.h
include/mbedtls/check_config.h include/mbedtls/cipher.h
include/mbedtls/config_adjust_legacy_crypto.h include/mbedtls/config_adjust_ssl.h
include/mbedtls/config_adjust_x509.h include/mbedtls/constant_time.h
include/mbedtls/ecdh.h include/mbedtls/ecjpake.h include/mbedtls/ecp.h
include/mbedtls/error.h include/mbedtls/gcm.h include/mbedtls/hkdf.h
include/mbedtls/md.h include/mbedtls/md5.h include/mbedtls/platform_util.h
include/mbedtls/platform.h include/mbedtls/private_access.h
include/mbedtls/ripemd160.h include/mbedtls/sha1.h include/mbedtls/sha256.h
include/mbedtls/sha3.h include/mbedtls/sha512.h include/mbedtls/threading.h
library/aes.c library/aesce.c library/aesce.h library/aesni.c library/aesni.h
library/alignment.h library/bignum.c library/bignum_core.c library/bignum_core.h
library/bignum_core_invasive.h library/bignum_internal.h library/bignum_mod.c
library/bignum_mod.h library/bignum_mod_raw.c library/bignum_mod_raw.h
library/bignum_mod_raw_invasive.h library/bn_mul.h library/check_crypto_config.h
library/cipher.c library/cipher_invasive.h library/cipher_wrap.c
library/cipher_wrap.h library/common.h library/constant_time.c
library/constant_time_impl.h library/constant_time_internal.h library/ctr.h
library/ecdh.c library/ecjpake.c library/ecp.c library/ecp_curves.c
library/ecp_curves_new.c library/ecp_internal_alt.h library/ecp_invasive.h
library/gcm.c library/hkdf.c library/md.c library/md_psa.h library/md_wrap.h
library/platform.c library/platform_util.c library/sha256.c"

rm -rf "$DEST/include" "$DEST/library"
for f in $FILES; do
  if [ -f "$SRC/$f" ]; then
    mkdir -p "$DEST/$(dirname "$f")"
    cp "$SRC/$f" "$DEST/$f"
  fi
done
sed -i '' -e "s/^- Version: .*/- Version: $VERSION/" -e "s/^- SHA-256 of the release archive: .*/- SHA-256 of the release archive: \`$SUM\`/" "$DEST/VENDORED.md"
echo "copied mbedTLS $VERSION into $DEST; build and run the tests before committing"
