/* SHA-256 (FIPS 180-4), portable C11. Authored here for the host's own
 * checks; no game code is involved. */
#ifndef D2R_SHA256_H
#define D2R_SHA256_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* The 32-byte digest of `len` bytes at `data` into `out`. Reads nothing but
 * the input; constant memory beyond 64-byte blocks; works for any length. */
void d2r_sha256(const void *data, size_t len, uint8_t out[32]);

/* The digest as 64 lower-case hex characters plus the terminator into
 * `out` (at least 65 bytes). Returns `out`. */
char *d2r_sha256_hex(const void *data, size_t len, char *out);

#ifdef __cplusplus
}
#endif
#endif /* D2R_SHA256_H */
