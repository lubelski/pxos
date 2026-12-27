# Certificates for the certificate check's tests

The certificates some public HTTPS servers sent on 2026-12-26, each as DER,
named `<host>.<n>.der`, `n` its place in what the server sent (0 its own).
Read with `openssl s_client -connect <host>:443 -servername <host>
-showcerts`. `test/host/test_web.cpp` (`test_roots_vouch`) reads them to
test `net::rootsVouchFor()` (`src/net/root_bundle.h`); docs/web.md,
"Certificates", says why each matters.

- `example.com`: ends in SSL.com TLS ECC Root CA 2022, cross-signed by AAA
  Certificate Services (not in Mozilla's list).
- `www.cloudflare.com`: ends in GTS Root R4, cross-signed by GlobalSign Root
  CA (not in Mozilla's list).
- `news.ycombinator.com`: ends in ISRG Root X2, signed by ISRG Root X1 (in the
  list).
- `expired.badssl.com`: an expired certificate, under COMODO RSA Certification
  Authority cross-signed by AddTrust External CA Root, which expired in 2020.
- `untrusted-root.badssl.com`: under a root in no list.

They are public certificates. The tests do not check dates, so they keep
working after the certificates expire.
