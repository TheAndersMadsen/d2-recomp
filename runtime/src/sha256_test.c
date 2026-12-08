/* SHA-256 known-answer tests: the FIPS 180-4 examples, the one-million-'a'
 * vector, and every padding boundary (55..57, 63..65, 119, 120, 127, 128
 * bytes) with digests from Python's hashlib (bytes (i*7+3) & 0xff). */
#include "d2r/sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

static void vector(const char *what, const void *data, size_t len, const char *want) {
    char hex[65];
    d2r_sha256_hex(data, len, hex);
    if (strcmp(hex, want)) {
        fprintf(stderr, "FAIL %s: got %s want %s\n", what, hex, want);
        ++failures;
    }
}

int main(void) {
    vector("empty", "", 0,
           "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    vector("abc", "abc", 3,
           "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    vector("56 bytes", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56,
           "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    {
        char *million = malloc(1000000);
        CHECK(million != NULL);
        if (million) {
            memset(million, 'a', 1000000);
            vector("one million a", million, 1000000,
                   "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
            free(million);
        }
    }
    static const struct { size_t len; const char *digest; } bounds[] = {
        {55, "e7313d333c272e639f790978283f9eb392e843d0f29b7016828bb1daa4aac70b"},
        {56, "4324d65f3c103567f5589c710bc08f8523f929a9272e3af36fc968e52abc6c27"},
        {57, "35df609437dcfea3279283ab79fd554e2bf78f8f7ae2de532d8ee300b09e8f73"},
        {63, "81c80242132f230c3bd41b3e63bbcff16107339549214a99614ff26664625055"},
        {64, "39e3d7b6b5d075d37d053ad89b24b41bef4f3c29760c84447cab3f3be1882241"},
        {65, "aacca6ff74fdbb296d165a45cecfa04e5127bc008770fbbdd48006f2d2fae95e"},
        {119, "9ce7368e4daf32341631b492e80359dc9f594b48453cd0dd5bf0b19279cc177e"},
        {120, "7836b787757e95e58b3ca5aec90b1b004e8deba1e50e9675af9cabf1a13a04b5"},
        {127, "a8d23e75d936f303d248888d9b165ee543f4cbafcad3c9dd2a79bd84faa11d07"},
        {128, "d2742f1f4ac6bb7ca2b239ee18402ba8b3f9f8e652d2a72973c2b9ba11c08cf6"},
        {200, "2c7e18c942ef065b526a2d4e5546283749cd3ddfb51d8fc71f42717363685f46"},
    };
    unsigned char data[200];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = (unsigned char)((i * 7 + 3) & 0xff);
    for (size_t v = 0; v < sizeof bounds / sizeof bounds[0]; ++v) {
        uint8_t digest[32];
        char hex[65], what[48];
        d2r_sha256(data, bounds[v].len, digest);
        /* The raw form and the hex form agree. */
        d2r_sha256_hex(data, bounds[v].len, hex);
        static const char digits[] = "0123456789abcdef";
        for (unsigned i = 0; i < 32; ++i) {
            if (hex[2 * i] != digits[digest[i] >> 4] || hex[2 * i + 1] != digits[digest[i] & 15]) {
                fprintf(stderr, "FAIL raw/hex mismatch at %u\n", i);
                ++failures;
            }
        }
        snprintf(what, sizeof what, "%zu bytes", bounds[v].len);
        vector(what, data, bounds[v].len, bounds[v].digest);
    }
    if (failures) {
        fprintf(stderr, "sha256_test: %d failed\n", failures);
        return 1;
    }
    puts("PASS d2r_sha256: FIPS examples, one million a, 11 padding boundaries");
    return 0;
}
