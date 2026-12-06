/* A small C face on mbedTLS's EC J-PAKE for src/jpake.rs: the context is
   allocated here, so Rust never needs its layout. P-256 and SHA-256, as the
   device's firmware uses (src/store/sync_secure.cpp). Random numbers come
   from the callback the Rust side passes (the system's). */
#include <stdlib.h>

#include <mbedtls/ecjpake.h>

typedef int (*pxos_rng)(void *, unsigned char *, size_t);

void *pxos_jpake_new(int server, const unsigned char *secret, size_t len) {
    mbedtls_ecjpake_context *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return NULL;
    mbedtls_ecjpake_init(ctx);
    if (mbedtls_ecjpake_setup(ctx, server ? MBEDTLS_ECJPAKE_SERVER : MBEDTLS_ECJPAKE_CLIENT, MBEDTLS_MD_SHA256,
                              MBEDTLS_ECP_DP_SECP256R1, secret, len) != 0) {
        mbedtls_ecjpake_free(ctx);
        free(ctx);
        return NULL;
    }
    return ctx;
}

void pxos_jpake_free(void *ctx) {
    if (!ctx) return;
    mbedtls_ecjpake_free(ctx);
    free(ctx);
}

int pxos_jpake_write_round_one(void *ctx, unsigned char *buf, size_t len, size_t *olen, pxos_rng rng) {
    return mbedtls_ecjpake_write_round_one(ctx, buf, len, olen, rng, NULL);
}

int pxos_jpake_read_round_one(void *ctx, const unsigned char *buf, size_t len) {
    return mbedtls_ecjpake_read_round_one(ctx, buf, len);
}

int pxos_jpake_write_round_two(void *ctx, unsigned char *buf, size_t len, size_t *olen, pxos_rng rng) {
    return mbedtls_ecjpake_write_round_two(ctx, buf, len, olen, rng, NULL);
}

int pxos_jpake_read_round_two(void *ctx, const unsigned char *buf, size_t len) {
    return mbedtls_ecjpake_read_round_two(ctx, buf, len);
}

int pxos_jpake_derive_secret(void *ctx, unsigned char *out, size_t len, size_t *olen, pxos_rng rng) {
    return mbedtls_ecjpake_derive_secret(ctx, out, len, olen, rng, NULL);
}
