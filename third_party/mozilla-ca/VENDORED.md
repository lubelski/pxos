# Vendored Mozilla root certificates

Mozilla's root certificates for TLS servers, as curl publishes them in PEM
form, unchanged. `scripts/make_root_bundle.py` turns them into the root
bundle the firmware carries (`src/net/root_bundle_data.cpp`) for the web
fetch's certificate check ([docs/web.md](../../docs/web.md#certificates)).
The firmware holds each root's subject and public key, not this file.

- Upstream: https://curl.se/ca/cacert.pem (https://curl.se/docs/caextract.html),
  extracted by curl's `mk-ca-bundle.pl` from Mozilla's `certdata.txt`
- Certificate data from Mozilla as of: 2026-12-03
- Certificates: 113
- SHA-256 of `cacert.pem`: `e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12`
- License: the data is Mozilla's, under the Mozilla Public License 2.0
  (https://mozilla.org/MPL/2.0/), as the file's header says.
- Updated by: downloading the file over this one, changing the date, count
  and checksum above, and running `python3 -I scripts/make_root_bundle.py`.
  `scripts/host_test.sh` fails while the generated file does not match.
