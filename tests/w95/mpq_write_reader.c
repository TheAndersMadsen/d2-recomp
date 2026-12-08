/* tests/w95/mpq_write_reader.c — read named files from an MPQ with the
 * project's native reader (runtime/src/mpq.c) and print what came back.
 *
 * Built and run by tests/w95/mpq_write_test.py (and by lane evidence runs);
 * not part of `make runtime`, nothing here is production code.
 *
 *   mpq_write_reader ARCHIVE NAME [NAME ...]
 *
 * One line per name:
 *   OK \t NAME \t SIZE \t SHA256-HEX          read and decoded
 *   ERR\t NAME \t CODE \t MESSAGE             d2r_mpq_errstr() of the failure
 * Exit 0 when every name read, 1 otherwise, 2 on misuse.
 */
#define _POSIX_C_SOURCE 200809L

#include "d2r/mpq.h"
#include "d2r/sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s ARCHIVE NAME [NAME ...]\n", argv[0]);
        return 2;
    }
    d2r_mpq_archive *a = NULL;
    int rc = d2r_mpq_open(&a, argv[1]);
    if (rc != D2R_MPQ_OK) {
        fprintf(stderr, "open %s: %s\n", argv[1], d2r_mpq_errstr(rc));
        return 1;
    }
    int bad = 0;
    for (int i = 2; i < argc; i++) {
        uint8_t *data = NULL;
        uint64_t size = 0;
        rc = d2r_mpq_read_file(a, argv[i], &data, &size);
        if (rc != D2R_MPQ_OK) {
            printf("ERR\t%s\t%d\t%s\n", argv[i], rc, d2r_mpq_errstr(rc));
            bad = 1;
            continue;
        }
        char hex[65];
        d2r_sha256_hex(data, (size_t)size, hex);
        printf("OK\t%s\t%llu\t%s\n", argv[i], (unsigned long long)size, hex);
        free(data);
    }
    d2r_mpq_close(a);
    return bad;
}
