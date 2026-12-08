/* animdata.c — Diablo II ANIMDATA.D2 parser (see d2r/animdata.h). */
#include "d2r/animdata.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *d2r_animdata_errstr(int err) {
    switch (err) {
    case D2R_ANIMDATA_OK:            return "ok";
    case D2R_ANIMDATA_ERR_ARG:       return "bad argument";
    case D2R_ANIMDATA_ERR_IO:        return "file I/O error";
    case D2R_ANIMDATA_ERR_TRUNCATED: return "truncated animdata";
    case D2R_ANIMDATA_ERR_BAD_COUNT: return "bucket record count out of range";
    case D2R_ANIMDATA_ERR_BAD_NAME:  return "record name without NUL terminator";
    case D2R_ANIMDATA_ERR_TRAILING:  return "trailing bytes after bucket 255";
    case D2R_ANIMDATA_ERR_NOMEM:     return "out of memory";
    default:                         return "unknown error";
    }
}

uint8_t d2r_animdata_hash(const char *name) {
    if (name == NULL) return 0;
    uint32_t sum = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p != 0; p++) {
        sum += (uint32_t)toupper(*p);
    }
    return (uint8_t)(sum % D2R_ANIMDATA_BLOCKS);
}

void d2r_animdata_free(d2r_animdata *ad) {
    if (ad == NULL) return;
    free(ad->records);
    memset(ad, 0, sizeof *ad);
}

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint32_t rd_u16(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

int d2r_animdata_parse(d2r_animdata *out, const uint8_t *data, size_t len) {
    if (out == NULL) return D2R_ANIMDATA_ERR_ARG;
    d2r_animdata_free(out);
    if (data == NULL) return D2R_ANIMDATA_ERR_ARG;

    /* Upper bound on the record count: 256 buckets x 67. One allocation,
     * then a single walk; every read is checked against `len` first. */
    d2r_animdata_record *recs = (d2r_animdata_record *)calloc(
        D2R_ANIMDATA_MAX_RECORDS, sizeof *recs);
    if (recs == NULL) return D2R_ANIMDATA_ERR_NOMEM;

    size_t off = 0;
    uint32_t count = 0;
    for (uint32_t block = 0; block < D2R_ANIMDATA_BLOCKS; block++) {
        if (len - off < 4) goto truncated;
        uint32_t n = rd_u32(data + off);
        off += 4;
        if (n > D2R_ANIMDATA_BLOCK_MAX_RECORDS) {
            free(recs);
            return D2R_ANIMDATA_ERR_BAD_COUNT;
        }
        for (uint32_t i = 0; i < n; i++) {
            static const size_t k_record_bytes =
                D2R_ANIMDATA_NAME_LEN + 4 + 2 + 2 + D2R_ANIMDATA_EVENT_COUNT;
            if (len - off < k_record_bytes) goto truncated;

            d2r_animdata_record *r = &recs[count];
            if (data[off + D2R_ANIMDATA_NAME_LEN - 1] != 0) {
                free(recs);
                return D2R_ANIMDATA_ERR_BAD_NAME;
            }
            memcpy(r->name, data + off, D2R_ANIMDATA_NAME_LEN);
            r->name[D2R_ANIMDATA_NAME_LEN] = '\0';
            r->frames_per_dir = rd_u32(data + off + 8);
            r->speed = rd_u16(data + off + 12);
            memcpy(r->events, data + off + 16, D2R_ANIMDATA_EVENT_COUNT);
            r->block = block;
            r->index_in_block = i;
            off += k_record_bytes;
            count++;
        }
    }

    if (off != len) {
        free(recs);
        return D2R_ANIMDATA_ERR_TRAILING;
    }

    out->records = recs;
    out->record_count = count;
    return D2R_ANIMDATA_OK;

truncated:
    free(recs);
    return D2R_ANIMDATA_ERR_TRUNCATED;
}

int d2r_animdata_from_file(d2r_animdata *out, const char *path) {
    if (out == NULL || path == NULL) return D2R_ANIMDATA_ERR_ARG;

    FILE *f = fopen(path, "rb");
    if (f == NULL) return D2R_ANIMDATA_ERR_IO;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return D2R_ANIMDATA_ERR_IO; }
    long sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return D2R_ANIMDATA_ERR_IO;
    }
    uint8_t *buf = (uint8_t *)malloc(sz > 0 ? (size_t)sz : 1u);
    if (buf == NULL) { fclose(f); return D2R_ANIMDATA_ERR_NOMEM; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return D2R_ANIMDATA_ERR_IO;
    }
    fclose(f);

    int rc = d2r_animdata_parse(out, buf, (size_t)sz);
    free(buf);
    return rc;
}

static int name_equal_ci(const char *a, const char *b) {
    while (*a != '\0' && *b != '\0') {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

long d2r_animdata_find(const d2r_animdata *ad, const char *name,
                       uint32_t nth) {
    if (ad == NULL || ad->records == NULL || name == NULL) return -1;
    uint32_t seen = 0;
    for (uint32_t i = 0; i < ad->record_count; i++) {
        if (name_equal_ci(ad->records[i].name, name)) {
            if (seen == nth) return (long)i;
            seen++;
        }
    }
    return -1;
}

uint32_t d2r_animdata_count(const d2r_animdata *ad, const char *name) {
    if (ad == NULL || ad->records == NULL || name == NULL) return 0;
    uint32_t seen = 0;
    for (uint32_t i = 0; i < ad->record_count; i++) {
        if (name_equal_ci(ad->records[i].name, name)) seen++;
    }
    return seen;
}
