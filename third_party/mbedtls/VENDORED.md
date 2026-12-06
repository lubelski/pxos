# Vendored mbedTLS

A few files of mbedTLS, copied unchanged from an official release, for the
builds that run on a computer: the host tests, the simulator, and the Mac's
desktop library (`desktop/pxos-desktop-sync`, which compiles them with the
`cc` crate). They give those builds the same EC J-PAKE, X25519, HKDF and
AES-GCM the firmware gets from ESP-IDF's own mbedTLS, of the same version.
The firmware does not compile these files.

- Upstream: https://github.com/Mbed-TLS/mbedtls
- Version: 3.6.6
- SHA-256 of the release archive: `8fb65fae8dcae5840f793c0a334860a411f884cc537ea290ce1c52bb64ca007a`
- License: Apache-2.0 (mbedTLS is dual-licensed Apache-2.0 or GPL-2.0-or-later;
  this project uses it under Apache-2.0). See `LICENSE` in this folder.
- Updated with: `./scripts/update-vendored-mbedtls.sh <version> <sha256>`,
  which lists the files copied.

## This project's own file

`pxos_mbedtls_config.h` is this project's (MIT): the mbedTLS configuration
for these builds, naming only the modules used. It is passed as
`MBEDTLS_CONFIG_FILE`.

## Local patches

None. Any change to a file here other than this record and
`pxos_mbedtls_config.h` is a local patch and must be listed above.
