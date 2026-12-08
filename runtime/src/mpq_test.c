/* mpq_test.c — correctness for the native MPQ reader (d2r/mpq.h).
 *
 * Synthetic fixtures (no game data required): a small MPQ *writer* lives
 * here (public format; own copy of the public crypt, validated against
 * the published HashString("(hash table)",3) / "(block table)",3
 * constants and against the sibling tools/mpq.py), so every reader path
 * is exercised in-process:
 *   v1/v2 headers, header at a 0x200 multiple behind an embedded-PE
 *   prefix, stored/zlib/bzip2/explode single units, encrypted and
 *   KEY_ADJUSTED files, sectored stored/compressed/encrypted/CRC files,
 *   ADPCM mono/stereo, chained masks, contractual error codes,
 *   enumeration, the priority stack, stats, concurrent opens + reads,
 *   and a truncation/corruption sweep (run under ASan/UBSan).
 *
 * Real-asset smoke (skipped by `make runtime`; run with archive paths):
 *   build/mpq_test <archive.mpq> [archive.mpq ...]
 *   build/mpq_test --files <archive.mpq> <name-in-archive> [...]
 * Extracts every (listfile) entry (or directly reads the named files) in memory,
 * reports per-codec stats, failures and wall time. Set MPQ_TEST_DUMP to
 * also write extracted bytes under that directory (byte-compare against
 * tools/mpq.py extract).
 */
#define _POSIX_C_SOURCE 200809L

#include "d2r/mpq.h"

#include <inttypes.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#include <bzlib.h>
#include <zlib.h>

/* ------------------------------------------------------------------ *
 * tiny test harness
 * ------------------------------------------------------------------ */

#define CHECK(cond)                                                         \
    do {                                                                    \
        if (!(cond)) {                                                      \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            exit(1);                                                        \
        }                                                                   \
    } while (0)

#define CHECK_ERR(want, got, what)                                          \
    do {                                                                    \
        if ((got) != (want)) {                                              \
            fprintf(stderr, "FAIL %s:%d: %s: want %s (%d), got %s (%d)\n",  \
                    __FILE__, __LINE__, what, d2r_mpq_errstr(want), want,   \
                    d2r_mpq_errstr(got), got);                              \
            exit(1);                                                        \
        }                                                                   \
    } while (0)

/* literal byte string as (pointer, length) */
#define S(str) ((const uint8_t *)(str)), (sizeof(str) - 1)

static char g_scratch[512];

static const char *tpath(const char *leaf) {
    snprintf(g_scratch, sizeof g_scratch, "build/codex-mpq-finish/%s", leaf);
    return g_scratch;
}

static void t_write(const char *path, const uint8_t *buf, size_t n) {
    FILE *f = fopen(path, "wb");
    CHECK(f);
    CHECK(fwrite(buf, 1, n, f) == n);
    CHECK(fclose(f) == 0);
}

static uint8_t *t_dup(const void *p, size_t n) {
    uint8_t *q = malloc(n ? n : 1);
    CHECK(q);
    if (n)
        memcpy(q, p, n);
    return q;
}

/* deterministic pseudo-random content */
static uint8_t *t_content(uint64_t seed, size_t n) {
    uint8_t *p = malloc(n ? n : 1);
    CHECK(p);
    uint32_t st = (uint32_t)(seed * 2654435761u) + 1;
    for (size_t i = 0; i < n; i++) {
        st = st * 1103515245u + 12345u;
        p[i] = (uint8_t)(st >> 16);
    }
    return p;
}

/* compressible content (repeating pattern) for the zlib/bzip2 fixtures —
 * incompressible data would make the compressed unit larger than the file
 * and legitimately hit the reader's stored fallback */
static uint8_t *t_pattern(uint64_t seed, size_t n) {
    uint8_t *p = malloc(n ? n : 1);
    CHECK(p);
    for (size_t i = 0; i < n; i++)
        p[i] = (uint8_t)(seed + (i % 37) * 7);
    return p;
}

static int t_mkdir_p(const char *path) {
    char *tmp = strdup(path);
    CHECK(tmp);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            mkdir(tmp, 0777);
            *p = '/';
        }
    }
    mkdir(tmp, 0777);
    struct stat st;
    int rc = stat(tmp, &st) == 0 && S_ISDIR(st.st_mode) ? 0 : -1;
    free(tmp);
    return rc;
}

/* ------------------------------------------------------------------ *
 * MPQ crypt + writer (public format; mirrors tools/mpq.py)
 * ------------------------------------------------------------------ */

static uint32_t t_crypt[0x500];

static void t_crypt_init(void) {
    uint32_t seed = 0x00100001u;
    for (unsigned index1 = 0; index1 < 0x100; index1++) {
        unsigned index2 = index1;
        for (unsigned k = 0; k < 5; k++) {
            seed = (seed * 125 + 3) % 0x2AAAAB;
            uint32_t t1 = (seed & 0xFFFF) << 16;
            seed = (seed * 125 + 3) % 0x2AAAAB;
            uint32_t t2 = seed & 0xFFFF;
            t_crypt[index2] = t1 | t2;
            index2 += 0x100;
        }
    }
}

static uint32_t t_hash(const char *s, uint32_t type) {
    uint32_t s1 = 0x7FED7FEDu, s2 = 0xEEEEEEEEu;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        uint32_t ch = *p;
        if (ch == '/')
            ch = '\\';
        else if (ch >= 'a' && ch <= 'z')
            ch -= 0x20;
        s1 = t_crypt[(type << 8) + ch] ^ (s1 + s2);
        s2 = ch + s1 + s2 + (s2 << 5) + 3;
    }
    return s1;
}

static void t_encrypt(uint32_t *w, size_t n, uint32_t seed) {
    uint32_t s2 = 0xEEEEEEEEu;
    for (size_t i = 0; i < n; i++) {
        s2 += t_crypt[0x400 + (seed & 0xFF)];
        uint32_t v = w[i] ^ (seed + s2);
        seed = (((~seed) << 21) + 0x11111111) | (seed >> 11);
        s2 = w[i] + s2 + (s2 << 5) + 3; /* plaintext feeds seed2 (mpq.py) */
        w[i] = v;
    }
}

static uint32_t t_get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void t_put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* Only complete words are encrypted; the remaining bytes stay plain. */
static void t_encrypt_blob(uint8_t *buf, size_t n, uint32_t key) {
    size_t words = n / 4;
    uint32_t *w = calloc(words ? words : 1, 4);
    CHECK(w);
    memcpy(w, buf, words * 4);
    t_encrypt(w, words, key);
    memcpy(buf, w, words * 4);
    free(w);
}

/* compression helpers (standard zlib streams) */
static size_t t_zlib(uint8_t *out, size_t cap, const uint8_t *in, size_t n) {
    uLongf ol = (uLongf)cap;
    CHECK(compress2(out, &ol, in, (uLong)n, 6) == Z_OK);
    return (size_t)ol;
}

static size_t t_bz2(uint8_t *out, size_t cap, const uint8_t *in, size_t n) {
    unsigned ol = (unsigned)cap;
    CHECK(BZ2_bzBuffToBuffCompress((char *)out, &ol, (char *)in,
                                   (unsigned)n, 4, 0, 0) == BZ_OK);
    return ol;
}

static uint32_t t_file_key(const char *name, uint64_t off, uint64_t fsize,
                           uint32_t flags) {
    const char *base = name;
    for (const char *p = name; *p; p++)
        if (*p == '/' || *p == '\\')
            base = p + 1;
    uint32_t key = t_hash(base, 3);
    if (flags & D2R_MPQ_FLAG_KEY_ADJUSTED)
        key = (uint32_t)((key + off) ^ fsize);
    return key;
}

/* --- fixture spec --- */

enum {
    TM_STORED_UNIT = 0, /* verbatim single unit                     */
    TM_ZLIB_UNIT,       /* mask 0x02 single unit                    */
    TM_BZ2_UNIT,        /* mask 0x10 single unit                    */
    TM_IMPLODE_UNIT,    /* raw = DCL stream, IMPLODE flag           */
    TM_MASK_UNIT,       /* raw = mask byte + body, caller-built     */
    TM_STORED_SECT,     /* sectored, no codec, no offset table      */
    TM_COMP_SECT,       /* sectored zlib, real offset table         */
};

typedef struct {
    const char *name;
    const uint8_t *raw;
    uint64_t rsize;
    uint64_t fsize;   /* 0 = rsize (override for IMPLODE/MASK units) */
    int mode;
    uint32_t xflags;  /* ENCRYPTED / KEY_ADJUSTED / SECTOR_CRC / ...  */
} tspec;

typedef struct {
    const char *name;
    uint8_t *payload;
    uint32_t csize, fsize, flags;
    uint64_t off;
} tblock;

static const char STALE_LINE[] = "stale\\gone.txt\r\n";

/* listfile content: every spec name + one stale line */
static uint8_t *t_listfile(const tspec *sp, size_t n, size_t *len) {
    size_t cap = sizeof STALE_LINE + sizeof "(listfile)\r\n" + 2;
    for (size_t i = 0; i < n; i++)
        cap += strlen(sp[i].name) + 2;
    uint8_t *buf = malloc(cap);
    CHECK(buf);
    size_t pos = 0;
    for (size_t i = 0; i < n; i++) {
        if (strcmp(sp[i].name, "(listfile)") == 0)
            continue;
        pos += (size_t)snprintf((char *)buf + pos, cap - pos, "%s\r\n",
                                sp[i].name);
    }
    memcpy(buf + pos, STALE_LINE, sizeof STALE_LINE);
    pos += sizeof STALE_LINE - 1;
    memcpy(buf + pos, "(listfile)\r\n", sizeof "(listfile)\r\n" - 1);
    pos += sizeof "(listfile)\r\n" - 1;
    *len = pos;
    return buf;
}

/* Build one file's stored payload. `off` = block offset rel. to header
 * (needed for KEY_ADJUSTED keys). */
static uint8_t *t_payload(const tspec *s, uint64_t off, uint32_t block_shift,
                          uint32_t *csize_out, uint32_t *flags_out) {
    uint64_t sect = 512uLL << block_shift;
    uint32_t flags = D2R_MPQ_FLAG_EXISTS | s->xflags;
    uint32_t fsize = (uint32_t)(s->fsize ? s->fsize : s->rsize);
    uint8_t *buf = malloc(s->rsize + sect + 4096);
    CHECK(buf);
    uint8_t *co = malloc(s->rsize + 4096);
    CHECK(co);
    size_t len = 0;

    if (s->mode == TM_STORED_SECT) {
        /* contiguous sectors, no offset table; per-sector key+i */
        uint32_t key = t_file_key(s->name, off, fsize, flags);
        uint64_t nsect = (s->rsize + sect - 1) / sect;
        for (uint64_t k = 0; k < nsect; k++) {
            uint64_t want = sect;
            if (want > s->rsize - k * sect)
                want = s->rsize - k * sect;
            memcpy(buf + len, s->raw + k * sect, (size_t)want);
            if (s->xflags & D2R_MPQ_FLAG_ENCRYPTED)
                t_encrypt_blob(buf + len, (size_t)want, key + (uint32_t)k);
            len += want;
        }
    } else if (s->mode == TM_COMP_SECT) {
        flags |= D2R_MPQ_FLAG_COMPRESS;
        uint32_t key = t_file_key(s->name, off, fsize, flags);
        uint64_t nsect = (s->rsize + sect - 1) / sect;
        uint64_t tbytes = (nsect + 1 +
            ((s->xflags & D2R_MPQ_FLAG_SECTOR_CRC) != 0)) * 4;
        uint32_t *offs = malloc((size_t)tbytes);
        CHECK(offs);
        offs[0] = (uint32_t)tbytes; /* table marker == sector 0 start */
        len = tbytes;
        for (uint64_t k = 0; k < nsect; k++) {
            uint64_t want = sect;
            if (want > s->rsize - k * sect)
                want = s->rsize - k * sect;
            offs[k] = (uint32_t)len;
            size_t clen =
                t_zlib(co, sect + 4096, s->raw + k * sect, (size_t)want);
            if ((uint64_t)clen + 1 < want) {
                buf[len++] = D2R_MPQ_MASK_ZLIB;
                memcpy(buf + len, co, clen);
                len += clen;
            } else {
                memcpy(buf + len, s->raw + k * sect, (size_t)want);
                len += want;
            }
            offs[k + 1] = (uint32_t)len;
            if (s->xflags & D2R_MPQ_FLAG_ENCRYPTED)
                t_encrypt_blob(buf + offs[k], len - offs[k],
                               key + (uint32_t)k);
        }
        if (s->xflags & D2R_MPQ_FLAG_SECTOR_CRC) {
            for (uint64_t k = 0; k < nsect; k++, len += 4)
                t_put32(buf + len, 0xDEADBEE0u + (uint32_t)k);
            offs[nsect + 1] = (uint32_t)len;
        }
        memcpy(buf, offs, (size_t)tbytes); /* place the offset table */
        if (s->xflags & D2R_MPQ_FLAG_ENCRYPTED)
            t_encrypt_blob(buf, (size_t)tbytes, key - 1);
        free(offs);
    } else {
        /* single-unit modes */
        switch (s->mode) {
        case TM_STORED_UNIT:
            memcpy(buf, s->raw, s->rsize);
            len = s->rsize;
            flags |= D2R_MPQ_FLAG_SINGLE_UNIT;
            break;
        case TM_ZLIB_UNIT:
        case TM_BZ2_UNIT: {
            size_t clen = (s->mode == TM_ZLIB_UNIT)
                              ? t_zlib(co, s->rsize + 4096, s->raw, s->rsize)
                              : t_bz2(co, s->rsize + 4096, s->raw, s->rsize);
            if (clen + 1 < s->rsize) {
                buf[len++] = (s->mode == TM_ZLIB_UNIT) ? D2R_MPQ_MASK_ZLIB
                                                       : D2R_MPQ_MASK_BZIP2;
                memcpy(buf + len, co, clen);
                len += clen;
            } else {
                memcpy(buf, s->raw, s->rsize);
                len = s->rsize;
            }
            flags |= D2R_MPQ_FLAG_SINGLE_UNIT | D2R_MPQ_FLAG_COMPRESS;
            break;
        }
        case TM_IMPLODE_UNIT:
        case TM_MASK_UNIT:
            memcpy(buf, s->raw, s->rsize);
            len = s->rsize;
            flags |= D2R_MPQ_FLAG_SINGLE_UNIT |
                     (s->mode == TM_IMPLODE_UNIT ? D2R_MPQ_FLAG_IMPLODE
                                                 : D2R_MPQ_FLAG_COMPRESS);
            break;
        }
        if ((s->xflags & D2R_MPQ_FLAG_ENCRYPTED) && fsize > 3)
            t_encrypt_blob(buf, len, t_file_key(s->name, off, fsize, flags));
    }

    free(co);
    *csize_out = (uint32_t)len;
    *flags_out = flags;
    return buf;
}

/* Assemble a full archive (v1/v2, optional prefix before the header).
 * Returns malloc'd bytes; caller frees. */
static uint8_t *t_build(uint32_t version, uint64_t header_at,
                        const uint8_t *prefix, size_t prefix_len,
                        uint32_t block_shift, const tspec *sp, size_t n,
                        size_t *out_len) {
    uint32_t hdr_len = (version == 1) ? 0x20 : 0x2C;

    /* specs + generated (listfile) */
    tspec *all = malloc((n + 1) * sizeof *all);
    CHECK(all);
    memcpy(all, sp, n * sizeof *all);
    size_t nall = n + 1;
    size_t lflen = 0;
    uint8_t *lfraw = t_listfile(sp, n, &lflen);
    all[n].name = "(listfile)";
    all[n].raw = lfraw;
    all[n].rsize = lflen;
    all[n].fsize = 0;
    all[n].mode = TM_STORED_UNIT;
    all[n].xflags = 0;

    tblock *bl = calloc(nall, sizeof *bl);
    CHECK(bl);
    uint64_t body_pos = 0;
    for (size_t i = 0; i < nall; i++) {
        tblock *b = &bl[i];
        b->name = all[i].name;
        b->off = hdr_len + body_pos;
        b->fsize = (uint32_t)(all[i].fsize ? all[i].fsize : all[i].rsize);
        b->payload =
            t_payload(&all[i], b->off, block_shift, &b->csize, &b->flags);
        body_pos += b->csize;
    }

    uint64_t hash_size = 1;
    while (hash_size < nall)
        hash_size <<= 1;
    /* table positions are header-relative, payload area starts at hdr_len */
    uint64_t block_pos = hdr_len + body_pos;
    uint64_t hash_pos = block_pos + nall * 16;
    size_t total = (size_t)header_at + hdr_len + (size_t)body_pos +
                   (size_t)(nall * 16) + (size_t)(hash_size * 16) +
                   (version == 2 ? nall * 2 : 0);
    uint8_t *img = calloc(1, total);
    CHECK(img);
    if (prefix_len) {
        CHECK(prefix_len <= header_at);
        memcpy(img, prefix, prefix_len);
    }

    for (size_t i = 0; i < nall; i++)
        memcpy(img + header_at + bl[i].off, bl[i].payload, bl[i].csize);

    uint8_t *bt = img + header_at + block_pos;
    for (size_t i = 0; i < nall; i++, bt += 16) {
        t_put32(bt + 0, (uint32_t)bl[i].off);
        t_put32(bt + 4, bl[i].csize);
        t_put32(bt + 8, bl[i].fsize);
        t_put32(bt + 12, bl[i].flags);
    }
    t_encrypt_blob(img + header_at + block_pos, nall * 16,
                   t_hash("(block table)", 3));

    uint8_t *ht = img + header_at + hash_pos;
    for (uint64_t k = 0; k < hash_size; k++, ht += 16)
        for (int j = 0; j < 4; j++)
            t_put32(ht + j * 4, 0xFFFFFFFFu);
    for (size_t i = 0; i < nall; i++) {
        uint64_t slot = t_hash(bl[i].name, 0) & (hash_size - 1);
        while (t_get32(img + header_at + hash_pos + slot * 16 + 12) !=
               0xFFFFFFFFu)
            slot = (slot + 1) & (hash_size - 1);
        uint8_t *e = img + header_at + hash_pos + slot * 16;
        t_put32(e + 0, t_hash(bl[i].name, 1));
        t_put32(e + 4, t_hash(bl[i].name, 2));
        t_put32(e + 8, 0); /* locale | platform */
        t_put32(e + 12, (uint32_t)i);
    }
    t_encrypt_blob(img + header_at + hash_pos, (size_t)(hash_size * 16),
                   t_hash("(hash table)", 3));

    uint8_t *h = img + header_at;
    memcpy(h, "MPQ\x1a", 4);
    t_put32(h + 0x04, hdr_len);
    t_put32(h + 0x08,
            (uint32_t)(hdr_len + body_pos + nall * 16 + hash_size * 16));
    h[0x0C] = (uint8_t)(version - 1); /* 0 = v1, 1 = v2 */
    h[0x0D] = 0;
    h[0x0E] = (uint8_t)block_shift;
    h[0x0F] = 0;
    t_put32(h + 0x10, (uint32_t)hash_pos);
    t_put32(h + 0x14, (uint32_t)block_pos);
    t_put32(h + 0x18, (uint32_t)hash_size);
    t_put32(h + 0x1C, (uint32_t)nall);
    if (version == 2) {
        /* Standard v2 extension: u64 hi-block table position, then
         * u16 hash/block position high words. Zero high block entries. */
        t_put32(h + 0x20, (uint32_t)(hash_pos + hash_size * 16));
        t_put32(h + 0x24, 0);
        t_put32(h + 0x28, 0);
    }

    for (size_t i = 0; i < nall; i++)
        free(bl[i].payload);
    free(bl);
    free(all);
    free(lfraw);
    *out_len = total;
    return img;
}

/* ------------------------------------------------------------------ *
 * reference ADPCM simulator (independent restatement of the spec rules;
 * the constants themselves are exercised on real game .wav data)
 * ------------------------------------------------------------------ */

static const int32_t ref_next_step[32] = {
    -1, 0, -1, 4, -1, 2, -1, 6, -1, 1, -1, 5, -1, 3, -1, 7,
    -1, 1, -1, 5, -1, 3, -1, 7, -1, 2, -1, 4, -1, 6, -1, 8,
};
static const int32_t ref_step_size[89] = {
    7,   8,   9,   10,  11,  12,  13,  14,  16,   17,   19,   21,  23,
    25,  28,  31,  34,  37,  41,  45,  50,  55,   60,   66,   73,  80,
    88,  97,  107, 118, 130, 143, 157, 173, 190,  209,  230,  253, 279,
    307, 337, 371, 408, 449, 494, 544, 598, 658,  724,  796,  876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749,
    3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845,
    8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767,
};

static void t_adpcm_ref(const uint8_t *in, size_t in_len, int channels,
                        uint8_t **out, size_t *out_len) {
    uint8_t *o = malloc(in_len * 4 + 16);
    CHECK(o);
    size_t n = 0;
    unsigned shift = in[1];
    int32_t pred[2] = {0, 0}, step[2] = {0x2C, 0x2C};
    size_t ip = 2;
    int cur = channels - 1;
    for (int c = 0; c < channels; c++) {
        pred[c] = (int16_t)(in[ip] | (in[ip + 1] << 8));
        o[n++] = in[ip];
        o[n++] = in[ip + 1];
        ip += 2;
    }
    while (ip < in_len) {
        unsigned enc = in[ip++];
        cur = (cur + 1) % channels;
        if (enc == 0x80) {
            if (step[cur] > 0)
                step[cur]--;
        } else if (enc == 0x81) {
            step[cur] += 8;
            if (step[cur] > 88)
                step[cur] = 88;
            cur = (cur + 1) % channels;
            continue;
        } else {
            int32_t ss = ref_step_size[step[cur]];
            int32_t diff = ss >> (int)shift;
            if (enc & 0x01) diff += ss >> 0;
            if (enc & 0x02) diff += ss >> 1;
            if (enc & 0x04) diff += ss >> 2;
            if (enc & 0x08) diff += ss >> 3;
            if (enc & 0x10) diff += ss >> 4;
            if (enc & 0x20) diff += ss >> 5;
            int32_t s2 = pred[cur];
            s2 += (enc & 0x40) ? -diff : diff;
            if (s2 > 32767) s2 = 32767;
            if (s2 < -32768) s2 = -32768;
            pred[cur] = s2;
            step[cur] += ref_next_step[enc & 0x1F];
            if (step[cur] < 0) step[cur] = 0;
            if (step[cur] > 88) step[cur] = 88;
        }
        o[n++] = (uint8_t)(pred[cur] & 0xFF);
        o[n++] = (uint8_t)((pred[cur] >> 8) & 0xFF);
    }
    *out = o;
    *out_len = n;
}

/* ------------------------------------------------------------------ *
 * 1. published hash constants (validates the writer's crypt table;
 *    the reader's table is validated by reading these archives)
 * ------------------------------------------------------------------ */

static void test_known_hashes(void) {
    t_crypt_init();
    CHECK(t_hash("(hash table)", 3) == 0xC3AF3770u);
    CHECK(t_hash("(block table)", 3) == 0xEC83B3A3u);
    CHECK(t_hash("(listfile)", 3) == 0x2D2F0A94u); /* per tools/mpq.py */
    CHECK(d2r_mpq_hash_string("(hash table)", 3) == 0xC3AF3770u);
    CHECK(d2r_mpq_hash_string("(block table)", 3) == 0xEC83B3A3u);
    CHECK(d2r_mpq_hash_string("DATA/TEST", 1) ==
          d2r_mpq_hash_string("data\\test", 1));
    puts("mpq: published HashString constants (0xC3AF3770/0xEC83B3A3) ok");
}

/* ------------------------------------------------------------------ *
 * 2. main synthetic archive: every codec + flag combination
 * ------------------------------------------------------------------ */

static void expect_file(const d2r_mpq_archive *a, const char *name,
                        const uint8_t *want, uint64_t wsize) {
    uint8_t *got = NULL;
    uint64_t got_size = 0;
    int rc = d2r_mpq_read_file(a, name, &got, &got_size);
    if (rc != D2R_MPQ_OK) {
        fprintf(stderr, "FAIL: read %s: %s\n", name, d2r_mpq_errstr(rc));
        exit(1);
    }
    if (got_size != wsize || (wsize && memcmp(got, want, (size_t)wsize))) {
        fprintf(stderr, "FAIL: content mismatch on %s (%" PRIu64
                        " vs %" PRIu64 " bytes)\n",
                name, got_size, wsize);
        for (uint64_t i = 0; i < wsize && i < got_size && i < 24; i++)
            fprintf(stderr, "  [%02" PRIu64 "] got %02x want %02x%s\n", i,
                    got[i], want[i], got[i] == want[i] ? "" : "  <--");
        exit(1);
    }
    if (got[wsize] != 0) { /* zero terminator past the payload */
        fprintf(stderr, "FAIL: %s missing zero terminator\n", name);
        exit(1);
    }
    free(got);
}

/* Independently generated streams, with synthetic inputs only. The ignored
 * verification oracle is StormLib at 44ebfbfc109d76e2a85bbd5d8b0c949df7e65c6f.
 * Only encoder output and independently decoded synthetic ADPCM expectations
 * are retained here, never oracle source or game bytes. See MPQ_NATIVE.md. */
static uint8_t *t_hex(const char *hex, size_t *size) {
    *size = strlen(hex) / 2;
    CHECK(strlen(hex) == *size * 2);
    uint8_t *out = malloc(*size ? *size : 1);
    CHECK(out);
    for (size_t i = 0; i < *size; i++) {
        unsigned value;
        CHECK(sscanf(hex + i * 2, "%2x", &value) == 1);
        out[i] = (uint8_t)value;
    }
    return out;
}

static void test_independent_codecs(void) {
    static const char *const huff_hex[9] = {
        "0100ffffffffffffffffffffffffffffff7ff8ffffffffffffffffffffffffffffffff65",
        "010177777777777777777777777777777777777777777777777777777777777777777777"
        "777777777777777777777777777777777777777777777777777777777747bfbbbbbbbbbb"
        "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
        "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb3b7a8c",
        "0102aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa6a39fe"
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa2a8b7201",
        "0103ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f25ff"
        "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f259503",
        "0104dbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddb"
        "b66ddbb66ddbb66ddbb66ddbb6cdc57fdbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb6"
        "6ddbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb66ddbb6b9b802",
        "010522222222222222222222222222222222222222222222222222222222222222222222"
        "2222222222222222222222222222222222222222222222222222222222f20cfe22222222"
        "222222222222222222222222222222222222222222222222222222222222222222222222"
        "2222222222222222222222222222222222222222222222021bd802",
        "010692244992244992244992244992244992244992244992244992244992244992244992"
        "24499224499224499224499224c9c45f9224499224499224499224499224499224499224"
        "499224499224499224499224499224499224499224499224499224d9d802",
        "0107aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa5a8abfaaaaaaaa"
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa76d229",
        "0108de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbd"
        "f7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbdf7"
        "de7befbdf7de7befbd8f8abff7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7bef"
        "bdf7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbdf7de7befbd"
        "f7de7befbdf7de7befbdf7de7befbdf7de7befe3135f"
    };
    static const char *const dcl_hex[6] = {
        "00049c84a193c64e19104da0440191c60d993270ca3e7143070491214c40984983874e1d"
        "39655c28845e0d2c6eb0423d5d68d6c80a8e6103f8d305f01327801ff003453501ff",
        "00059c84a193c64e19104da0440191c60d993270ca3ee1860e08224398803093060f9d3a"
        "72cab85008bd1eb0b8c10af53aa1d9435670cc2b80bf4e00bf3c02f8a93b50d423e01f",
        "00069c84a193c64e19104da0440191c60d993270ca3ec10d1d104486300161260d1e3a75"
        "e49471a1107a8fb0b8c10af53e42f3515670ec3580bf8f007e770ce057b740d163c03f",
        "01043c47b120d81e190944bd65d06d92fdc950bc50c4f7340bbc226b361e71e8d5806e80"
        "1eeae942b306b4e01836803f5d003f7102f8013f505413f00f",
        "01053c47b120d81e190944bd65d06d92fd89a178a188ef69167845d66c3ce2d0eb01ba01"
        "7aa8d709cd1ea005c7bc02f8eb04f0cb23809fba03453d02fe01",
        "01063c47b120d81e190944bd65d06d92fd0943f14211dfd32cf08aacd978c4a1f708ba01"
        "7aa8f7119a8fa005c75e03f8fb08e077c7007e750b143d06fc03"
    };
    static const uint8_t fills[9] = {0, 0, 32, 0, 0, 0, 4, 14, 94};
    static const uint8_t mono[] = {0x40,0,3,0,0,0x7f,0x7f,0x41,0x7f};
    static const uint8_t stereo[] = {0x80,0,3,0x34,0x12,0xb8,0x0b,
        0x81,0x01,0x42,0x80,0x81,0x7f,0x00,0x80,0x03,0x40};
    tspec files[18] = {{0}};
    char names[18][32];
    size_t hn[9], dn[6];
    for (unsigned i = 0; i < 9; i++) {
        snprintf(names[i], sizeof names[i], "huffman-%u.bin", i);
        uint8_t *raw = t_hex(huff_hex[i], &hn[i]);
        files[i] = (tspec){names[i], raw, hn[i], 256, TM_MASK_UNIT, 0};
    }
    for (unsigned i = 0; i < 6; i++) {
        snprintf(names[9+i], sizeof names[9+i], "dcl-%u.bin", i);
        uint8_t *raw = t_hex(dcl_hex[i], &dn[i]);
        files[9+i] = (tspec){names[9+i], raw, dn[i], 2048, TM_IMPLODE_UNIT, 0};
    }
    size_t mn, sn;
    uint8_t *mono_out = t_hex("0000f9fb4ff353e9bed6", &mn);
    uint8_t *stereo_out = t_hex("3412b80bdc16840adc16a6025417a602e31cbc01", &sn);
    files[15] = (tspec){"independent-mono.wav", mono, sizeof mono, mn, TM_MASK_UNIT, 0};
    files[16] = (tspec){"independent-stereo.wav", stereo, sizeof stereo, sn, TM_MASK_UNIT, 0};

    /* Three stages: bzip2 -> zlib -> Huffman, all produced by external
     * encoders. This exercises both scratch buffers and the fixed order. */
    uint8_t zbuf[1024], chain[2048];
    size_t zn = t_zlib(zbuf, sizeof zbuf, files[2].raw + 1, hn[2] - 1);
    chain[0] = D2R_MPQ_MASK_BZIP2 | D2R_MPQ_MASK_ZLIB | D2R_MPQ_MASK_HUFFMAN;
    size_t cn = t_bz2(chain + 1, sizeof chain - 1, zbuf, zn) + 1;
    CHECK(cn < 256);
    files[17] = (tspec){"independent-chain.bin", chain, cn, 256, TM_MASK_UNIT, 0};
    size_t img_len;
    uint8_t *img = t_build(1, 0, NULL, 0, 3, files, 18, &img_len);
    t_write(tpath("independent-codecs.mpq"), img, img_len);
    d2r_mpq_archive *a = NULL;
    CHECK(d2r_mpq_open(&a, tpath("independent-codecs.mpq")) == D2R_MPQ_OK);
    uint8_t expected[256], dcl_expected[2048];
    for (unsigned i = 0; i < 9; i++) {
        memset(expected, fills[i], sizeof expected);
        expected[127] = expected[255] = 254;
        expect_file(a, files[i].name, expected, sizeof expected);
    }
    static const char pattern[] = "Native MPQ independent DCL fixture.\n";
    for (size_t i = 0; i < sizeof dcl_expected; i++)
        dcl_expected[i] = (uint8_t)pattern[i % (sizeof pattern - 1)];
    dcl_expected[91] = 'X'; dcl_expected[93] = 'X'; dcl_expected[222] = 'Y';
    for (unsigned i = 9; i < 15; i++)
        expect_file(a, files[i].name, dcl_expected, sizeof dcl_expected);
    expect_file(a, files[15].name, mono_out, mn);
    expect_file(a, files[16].name, stereo_out, sn);
    memset(expected, fills[2], sizeof expected);
    expected[127] = expected[255] = 254;
    expect_file(a, files[17].name, expected, sizeof expected);
    d2r_mpq_stats stats;
    d2r_mpq_get_stats(a, &stats);
    CHECK(stats.huffman == 10 && stats.pkware == 6);
    CHECK(stats.adpcm_mono == 1 && stats.adpcm_stereo == 1);
    CHECK(stats.zlib == 1 && stats.bzip2 == 1);
    d2r_mpq_close(a);
    free(img); free(mono_out); free(stereo_out);
    for (unsigned i = 0; i < 15; i++) free((void *)files[i].raw);
    puts("mpq: independent Huffman (9 types), DCL (2 modes/3 dictionaries), ADPCM and 3-stage vectors ok");
}

static void test_synthetic(uint32_t version, uint64_t header_at,
                           int embed_pe, const char *fname) {
    t_crypt_init();

    /* ADPCM fixtures (streams whose expected output is fully predictable;
     * each stream expands so the masked unit takes the codec path, not the
     * stored fallback) */
    static const uint8_t adpcm_mono[] = {0x00, 0x03, 0x11, 0x22, 0x81, 0x80,
                                         0x80, 0x80, 0x80, 0x80};
    static const uint8_t adpcm_stereo[] = {0x00, 0x03, 0x34, 0x12, 0xB8, 0x0B,
                                           0x80, 0x80, 0x80, 0x80, 0x80,
                                           0x80, 0x80};
    static const uint8_t adpcm_arith[] = {0x00, 0x03, 0x00, 0x00,
                                          0x7F, 0x7F, 0x41, 0x7F};
    uint8_t *mono_ref, *stereo_ref, *arith_ref;
    size_t mono_ref_n, stereo_ref_n, arith_ref_n;
    t_adpcm_ref(adpcm_mono, sizeof adpcm_mono, 1, &mono_ref, &mono_ref_n);
    t_adpcm_ref(adpcm_stereo, sizeof adpcm_stereo, 2, &stereo_ref,
                &stereo_ref_n);
    t_adpcm_ref(adpcm_arith, sizeof adpcm_arith, 1, &arith_ref, &arith_ref_n);

    /* zlib(adpcm) chained mask 0x42 (two-stage ping-pong); the adpcm
     * stream expands 64 -> 122 bytes so zlib(64B) << decoded size */
    uint8_t *cstream = malloc(64);
    CHECK(cstream);
    cstream[0] = 0x00;
    cstream[1] = 0x03;
    cstream[2] = 0x11;
    cstream[3] = 0x22;
    for (int i = 0; i < 60; i++)
        cstream[4 + i] = 0x80;
    uint8_t *chain_ref;
    size_t chain_ref_n;
    t_adpcm_ref(cstream, 64, 1, &chain_ref, &chain_ref_n);
    uint8_t *chain = malloc(64 + 4096);
    CHECK(chain);
    chain[0] = D2R_MPQ_MASK_ZLIB | D2R_MPQ_MASK_ADPCM_MONO;
    size_t chain_n = t_zlib(chain + 1, 64 + 4095, cstream, 64) + 1;

    /* PKWARE DCL reference vector from zlib's contrib/blast */
    static const uint8_t blast_vec[] = {0x00, 0x04, 0x82, 0x24,
                                        0x25, 0x8f, 0x80, 0x7f};
    static const char blast_out[] = "AIAIAIAIAIAIA";

    /* masked ADPCM units: [mask byte][adpcm stream] — the stream's own
     * leading 0x00 is data, so the unit needs a real mask (0x40/0x80) */
    uint8_t *mmono = malloc(sizeof adpcm_mono + 1);
    uint8_t *mstereo = malloc(sizeof adpcm_stereo + 1);
    uint8_t *marith = malloc(sizeof adpcm_arith + 1);
    CHECK(mmono && mstereo && marith);
    mmono[0] = D2R_MPQ_MASK_ADPCM_MONO;
    memcpy(mmono + 1, adpcm_mono, sizeof adpcm_mono);
    mstereo[0] = D2R_MPQ_MASK_ADPCM_STEREO;
    memcpy(mstereo + 1, adpcm_stereo, sizeof adpcm_stereo);
    marith[0] = D2R_MPQ_MASK_ADPCM_MONO;
    memcpy(marith + 1, adpcm_arith, sizeof adpcm_arith);

    size_t big_n = 10000, med_n = 10000, pal_n = 768, z_n = 5000, b_n = 5000;
    tspec files[] = {
        {"Data\\Global\\palette\\act1\\pal.dat", t_content(1, pal_n), pal_n,
         0, TM_STORED_UNIT, 0},
        {"data\\enc\\plain_enc.bin", t_content(8, 2222), 2222, 0,
         TM_STORED_UNIT, D2R_MPQ_FLAG_ENCRYPTED},
        {"data\\empty.txt", t_dup("", 0), 0, 0, TM_STORED_UNIT, 0},
        {"data\\zlib\\readme.txt", t_pattern(2, z_n), z_n, 0, TM_ZLIB_UNIT,
         0},
        {"data\\bz2\\notes.txt", t_pattern(3, b_n), b_n, 0, TM_BZ2_UNIT, 0},
        {"data\\explode\\blast.bin", t_dup(blast_vec, sizeof blast_vec),
         sizeof blast_vec, sizeof blast_out - 1, TM_IMPLODE_UNIT, 0},
        {"data\\enc\\secret.txt", t_pattern(4, 2222), 2222, 0, TM_ZLIB_UNIT,
         D2R_MPQ_FLAG_ENCRYPTED},
        {"data\\enc\\adjusted.txt", t_pattern(5, 2222), 2222, 0, TM_ZLIB_UNIT,
         D2R_MPQ_FLAG_ENCRYPTED | D2R_MPQ_FLAG_KEY_ADJUSTED},
        {"data\\wav\\mono.wav", mmono, sizeof adpcm_mono + 1, 0,
         TM_MASK_UNIT, 0},
        {"data\\wav\\stereo.wav", mstereo, sizeof adpcm_stereo + 1, 0,
         TM_MASK_UNIT, 0},
        {"data\\wav\\arith.wav", marith, sizeof adpcm_arith + 1, 0,
         TM_MASK_UNIT, 0},
        {"data\\wav\\chain.wav", chain, chain_n, 0, TM_MASK_UNIT, 0},
        {"data\\sect\\stored.bin", t_content(7, big_n), big_n, 0,
         TM_STORED_SECT, 0},
        {"data\\sect\\stored_enc.bin", t_content(7, big_n), big_n, 0,
         TM_STORED_SECT, D2R_MPQ_FLAG_ENCRYPTED},
        {"data\\sect\\comp.bin", t_pattern(9, med_n), med_n, 0, TM_COMP_SECT,
         0},
        {"data\\sect\\comp_enc.bin", t_pattern(9, med_n), med_n, 0,
         TM_COMP_SECT, D2R_MPQ_FLAG_ENCRYPTED},
        {"data\\sect\\comp_adj_crc.bin", t_pattern(9, med_n), med_n, 0,
         TM_COMP_SECT,
         D2R_MPQ_FLAG_ENCRYPTED | D2R_MPQ_FLAG_KEY_ADJUSTED |
             D2R_MPQ_FLAG_SECTOR_CRC},
    };
    size_t nf = sizeof files / sizeof files[0];
    /* mask units: fsize is the DECODED size (payload stores compressed) */
    files[8].fsize = mono_ref_n;   /* mono.wav   */
    files[9].fsize = stereo_ref_n; /* stereo.wav */
    files[10].fsize = arith_ref_n; /* arith.wav  */
    files[11].fsize = chain_ref_n; /* chain.wav  */

    uint8_t pfx[0x1E0];
    if (embed_pe) { /* embedded-in-PE style junk in front of the header */
        for (size_t i = 0; i < sizeof pfx; i++)
            pfx[i] = (uint8_t)(i * 7 + 0x40);
        memcpy(pfx, "MZ", 2);
    }

    size_t img_len = 0;
    uint8_t *img = t_build(version, header_at, embed_pe ? pfx : NULL,
                           embed_pe ? sizeof pfx : 0, 3 /* 4096 sectors */,
                           files, nf, &img_len);
    t_write(tpath(fname), img, img_len);

    d2r_mpq_archive *a = NULL;
    int rc = d2r_mpq_open(&a, tpath(fname));
    if (rc != D2R_MPQ_OK) {
        fprintf(stderr, "FAIL: open %s: %s\n", fname, d2r_mpq_errstr(rc));
        exit(1);
    }

    d2r_mpq_info info;
    CHECK(d2r_mpq_get_info(a, &info) == D2R_MPQ_OK);
    CHECK(info.format_version == version - 1);
    CHECK(info.header_offset == header_at);
    CHECK(info.sector_size == 4096);
    CHECK(info.file_count == nf + 1); /* + (listfile) */

    expect_file(a, "Data\\Global\\palette\\act1\\pal.dat", files[0].raw,
                pal_n);
    expect_file(a, "data/global/palette/act1/pal.dat", files[0].raw,
                pal_n); /* '/' slashes, same file */
    expect_file(a, "DATA\\EMPTY.TXT", NULL, 0); /* upper case, empty */
    expect_file(a, "data\\enc\\plain_enc.bin", files[1].raw, 2222);
    expect_file(a, "data\\zlib\\readme.txt", files[3].raw, z_n);
    expect_file(a, "data\\bz2\\notes.txt", files[4].raw, b_n);
    expect_file(a, "data\\explode\\blast.bin", S(blast_out)); /* DCL vector */
    expect_file(a, "data\\enc\\secret.txt", files[6].raw, 2222);
    expect_file(a, "data\\enc\\adjusted.txt", files[7].raw, 2222);
    expect_file(a, "data\\wav\\mono.wav", mono_ref, mono_ref_n);
    expect_file(a, "data\\wav\\stereo.wav", stereo_ref, stereo_ref_n);
    expect_file(a, "data\\wav\\arith.wav", arith_ref, arith_ref_n);
    expect_file(a, "data\\wav\\chain.wav", chain_ref, chain_ref_n);
    expect_file(a, "data\\sect\\stored.bin", files[12].raw, big_n);
    expect_file(a, "data\\sect\\stored_enc.bin", files[13].raw, big_n);
    expect_file(a, "data\\sect\\comp.bin", files[14].raw, med_n);
    expect_file(a, "data\\sect\\comp_enc.bin", files[15].raw, med_n);
    expect_file(a, "data\\sect\\comp_adj_crc.bin", files[16].raw, med_n);

    /* size query + has_file + misses */
    uint64_t sz = 0;
    CHECK(d2r_mpq_file_size(a, "data\\sect\\stored.bin", &sz) == D2R_MPQ_OK);
    CHECK(sz == big_n);
    CHECK(d2r_mpq_file_size(a, "data\\nope.bin", &sz) ==
          D2R_MPQ_ERR_NOT_FOUND);
    CHECK(d2r_mpq_has_file(a, "data\\sect\\comp.bin") == 1);
    CHECK(d2r_mpq_has_file(a, "data\\nope.bin") == 0);
    CHECK(d2r_mpq_has_file(a, "stale\\gone.txt") == 0);
    uint8_t *junk = NULL;
    CHECK_ERR(D2R_MPQ_ERR_NOT_FOUND,
              d2r_mpq_read_file(a, "data\\nope.bin", &junk, &sz), "miss");
    CHECK(junk == NULL);

    /* enumeration: every real name resolves, the stale line is skipped */
    d2r_mpq_enum *e = NULL;
    CHECK(d2r_mpq_enum_open(&e, a) == D2R_MPQ_OK);
    char *seen = calloc(nf + 2, 1);
    CHECK(seen);
    unsigned count = 0;
    for (const char *name = d2r_mpq_enum_next(e); name;
         name = d2r_mpq_enum_next(e)) {
        count++;
        CHECK(strcmp(name, "stale\\gone.txt") != 0);
        for (size_t i = 0; i < nf; i++)
            if (strcmp(name, files[i].name) == 0)
                seen[i] = 1;
    }
    d2r_mpq_enum_close(e);
    CHECK(count == nf + 1); /* + (listfile) itself */
    for (size_t i = 0; i < nf; i++)
        CHECK(seen[i]);
    free(seen);

    d2r_mpq_stats st;
    d2r_mpq_get_stats(a, &st);
    CHECK(st.files_read >= nf + 1);
    CHECK(st.zlib >= 1);
    CHECK(st.bzip2 >= 1);
    CHECK(st.pkware >= 1);
    CHECK(st.adpcm_mono >= 2); /* mono + chained */
    CHECK(st.adpcm_stereo >= 1);
    CHECK(st.bytes_out >= big_n + med_n);

    d2r_mpq_close(a);
    free(img);
    for (size_t i = 0; i < nf; i++)
        free((void *)files[i].raw);
    free(mono_ref);
    free(stereo_ref);
    free(arith_ref);
    free(chain_ref);
    free(cstream);
    puts("mpq: synthetic archive (stored/zlib/bzip2/DCL/ADPCM, encrypted/sectored "
         "flags) round-trips");
}

/* ------------------------------------------------------------------ *
 * 3. contractual error codes
 * ------------------------------------------------------------------ */

static void test_errors(void) {
    t_crypt_init();
    int rc;
    uint64_t sz;
    uint8_t *data;
    d2r_mpq_archive *a = NULL;

    /* v4 header -> UNSUPPORTED */
    uint8_t v4[0x100];
    memset(v4, 0, sizeof v4);
    memcpy(v4, "MPQ\x1a", 4);
    uint32_t hs = 0xD0;
    memcpy(v4 + 0x04, &hs, 4);
    v4[0x0C] = 3; /* format version 3 == MPQ v4 */
    t_write(tpath("v4.mpq"), v4, sizeof v4);
    CHECK_ERR(D2R_MPQ_ERR_UNSUPPORTED, d2r_mpq_open(&a, tpath("v4.mpq")),
              "v4 open");
    CHECK(a == NULL);

    /* v3 is also unsupported; do not imply v3 compatibility from v2. */
    v4[0x0C] = 2;
    t_write(tpath("v3.mpq"), v4, sizeof v4);
    CHECK_ERR(D2R_MPQ_ERR_UNSUPPORTED, d2r_mpq_open(&a, tpath("v3.mpq")),
              "v3 open");

    /* garbage -> NO_HEADER */
    for (int i = 0; i < (int)sizeof v4; i++)
        v4[i] = (uint8_t)(i * 7 + 1);
    t_write(tpath("garbage.bin"), v4, sizeof v4);
    CHECK_ERR(D2R_MPQ_ERR_NO_HEADER, d2r_mpq_open(&a, tpath("garbage.bin")),
              "garbage open");

    /* missing file -> IO; NULL args -> ARG */
    CHECK_ERR(D2R_MPQ_ERR_IO, d2r_mpq_open(&a, "build/no_such.mpq"), "io");
    CHECK_ERR(D2R_MPQ_ERR_ARG, d2r_mpq_open(NULL, "x"), "arg");
    CHECK_ERR(D2R_MPQ_ERR_ARG, d2r_mpq_read_file(NULL, "x", &data, &sz),
              "arg");

    /* sparse (0x20) and LZMA (0x12) masks -> UNSUPPORTED */
    static const uint8_t sparse_unit[] = {0x20, 1, 2, 3, 4};
    static const uint8_t lzma_unit[] = {0x12, 1, 2, 3, 4};
    tspec masks[] = {
        {"a\\sparse.dat", t_dup(sparse_unit, sizeof sparse_unit),
         sizeof sparse_unit, 999, TM_MASK_UNIT, 0},
        {"a\\lzma.dat", t_dup(lzma_unit, sizeof lzma_unit),
         sizeof lzma_unit, 999, TM_MASK_UNIT, 0},
    };
    size_t img_len;
    uint8_t *img = t_build(1, 0, NULL, 0, 3, masks, 2, &img_len);
    t_write(tpath("masks.mpq"), img, img_len);
    CHECK(d2r_mpq_open(&a, tpath("masks.mpq")) == D2R_MPQ_OK);
    CHECK_ERR(D2R_MPQ_ERR_UNSUPPORTED,
              d2r_mpq_read_file(a, "a\\sparse.dat", &data, &sz), "sparse");
    CHECK_ERR(D2R_MPQ_ERR_UNSUPPORTED,
              d2r_mpq_read_file(a, "a\\lzma.dat", &data, &sz), "lzma");
    d2r_mpq_close(a);
    free(img);
    free((void *)masks[0].raw);
    free((void *)masks[1].raw);

    /* patch flag -> UNSUPPORTED */
    tspec pf[] = {
        {"a\\patch.dat", S("x"), 1, TM_STORED_UNIT, D2R_MPQ_FLAG_PATCH},
    };
    img = t_build(1, 0, NULL, 0, 3, pf, 1, &img_len);
    t_write(tpath("patch.mpq"), img, img_len);
    CHECK(d2r_mpq_open(&a, tpath("patch.mpq")) == D2R_MPQ_OK);
    CHECK_ERR(D2R_MPQ_ERR_UNSUPPORTED,
              d2r_mpq_read_file(a, "a\\patch.dat", &data, &sz), "patch");
    d2r_mpq_close(a);
    free(img);

    /* wrong encryption key -> decode failure, not a crash */
    tspec wf[] = {
        {"a\\encrypted.bin", t_pattern(11, 400), 400, 0, TM_ZLIB_UNIT,
         D2R_MPQ_FLAG_ENCRYPTED},
    };
    img = t_build(1, 0, NULL, 0, 3, wf, 1, &img_len);
    /* Wrong-key regression, confined to this unit's actual payload. */
    uint8_t badco[1024];
    size_t badn = t_zlib(badco, sizeof badco, wf[0].raw, wf[0].rsize) + 1;
    CHECK(badn < wf[0].rsize);
    t_encrypt_blob(img + 0x20, badn, 0x5A5A5A5Au);
    t_write(tpath("badkey.mpq"), img, img_len);
    CHECK(d2r_mpq_open(&a, tpath("badkey.mpq")) == D2R_MPQ_OK);
    rc = d2r_mpq_read_file(a, "a\\encrypted.bin", &data, &sz);
    CHECK(rc == D2R_MPQ_ERR_DECOMPRESS || rc == D2R_MPQ_ERR_UNSUPPORTED);
    d2r_mpq_close(a);
    free(img);
    free((void *)wf[0].raw);

    /* truncated tables -> error, never a crash */
    tspec gf[] = {
        {"a\\f.bin", t_content(13, 900), 900, 0, TM_COMP_SECT, 0},
    };
    size_t good_len;
    uint8_t *good = t_build(1, 0, NULL, 0, 3, gf, 1, &good_len);
    t_write(tpath("trunc.mpq"), good, good_len - 8); /* inside the tables */
    rc = d2r_mpq_open(&a, tpath("trunc.mpq"));
    CHECK(rc != D2R_MPQ_OK && a == NULL);
    t_write(tpath("trunc2.mpq"), good, 0x10); /* inside the header */
    CHECK_ERR(D2R_MPQ_ERR_NO_HEADER, d2r_mpq_open(&a, tpath("trunc2.mpq")),
              "short");
    free(good);
    free((void *)gf[0].raw);

    /* CRC layout is mandatory even when a file occupies one sector. */
    tspec crc[] = {{"crc.bin", t_content(14, 128), 128, 0, TM_COMP_SECT,
                    D2R_MPQ_FLAG_SECTOR_CRC}};
    img = t_build(1, 0, NULL, 0, 3, crc, 1, &img_len);
    t_put32(img + 0x20, 0); /* malformed first sector offset */
    t_write(tpath("bad-crc-layout.mpq"), img, img_len);
    CHECK(d2r_mpq_open(&a, tpath("bad-crc-layout.mpq")) == D2R_MPQ_OK);
    CHECK_ERR(D2R_MPQ_ERR_DECOMPRESS,
              d2r_mpq_read_file(a, "crc.bin", &data, &sz), "CRC layout");
    CHECK(data == NULL && sz == 0);
    d2r_mpq_close(a);
    free(img);
    free((void *)crc[0].raw);

    /* absurd declared table size -> rejected, no giant allocation */
    uint8_t hdr[0x200];
    memset(hdr, 0, sizeof hdr);
    memcpy(hdr, "MPQ\x1a", 4);
    hs = 0x20;
    memcpy(hdr + 0x04, &hs, 4);
    hdr[0x0E] = 3;
    uint32_t bogus = 0xFFFFFFF0u;
    memcpy(hdr + 0x10, &bogus, 4); /* hash table beyond EOF */
    memcpy(hdr + 0x18, &bogus, 4); /* absurd hash entry count */
    t_write(tpath("bogus.mpq"), hdr, sizeof hdr);
    rc = d2r_mpq_open(&a, tpath("bogus.mpq"));
    CHECK(rc != D2R_MPQ_OK && a == NULL);

    puts("mpq: error codes (v3/v4/patch/sparse/lzma/miss/key/CRC/truncation) ok");
}

static void test_userdata(void) {
    tspec file[] = {{"hello.bin", S("hello MPQ"), 0, TM_STORED_UNIT, 0}};
    size_t n;
    /* The wrapper's pointer can reference a header off the scan grid. */
    uint8_t *img = t_build(1, 0x37, NULL, 0, 3, file, 1, &n);
    memcpy(img, "MPQ\x1b", 4);
    t_put32(img + 4, 0x27);
    t_put32(img + 8, 0x37);
    t_put32(img + 12, 0x10);
    t_write(tpath("userdata.mpq"), img, n);
    free(img);
    d2r_mpq_archive *a = NULL;
    CHECK(d2r_mpq_open(&a, tpath("userdata.mpq")) == D2R_MPQ_OK);
    d2r_mpq_info info;
    CHECK(d2r_mpq_get_info(a, &info) == D2R_MPQ_OK);
    CHECK(info.header_offset == 0x37 && info.format_version == 0);
    expect_file(a, "hello.bin", S("hello MPQ"));
    d2r_mpq_close(a);
    puts("mpq: user-data header pointer ok");
}

/* ------------------------------------------------------------------ *
 * 4. priority stack (later wins, Storm-style)
 * ------------------------------------------------------------------ */

static void test_stack(void) {
    t_crypt_init();
    tspec base_f[] = {
        {"common.txt", S("base version"), 13, TM_STORED_UNIT, 0},
        {"only-base.txt", S("b"), 1, TM_STORED_UNIT, 0},
    };
    tspec patch_f[] = {
        {"common.txt", S("patched version"), 15, TM_STORED_UNIT, 0},
        {"only-patch.txt", S("p"), 1, TM_STORED_UNIT, 0},
    };
    size_t n;
    uint8_t *bi = t_build(1, 0, NULL, 0, 3, base_f, 2, &n);
    t_write(tpath("stack_base.mpq"), bi, n);
    free(bi);
    bi = t_build(1, 0, NULL, 0, 3, patch_f, 2, &n);
    t_write(tpath("stack_patch.mpq"), bi, n);
    free(bi);

    d2r_mpq_stack *s = NULL;
    CHECK(d2r_mpq_stack_create(&s) == D2R_MPQ_OK);
    uint8_t *data = NULL;
    uint64_t sz = 123;
    CHECK_ERR(D2R_MPQ_ERR_NOT_FOUND,
              d2r_mpq_stack_read(s, "common.txt", &data, &sz), "empty stack");
    CHECK(data == NULL && sz == 0);
    CHECK(d2r_mpq_stack_push(s, tpath("stack_base.mpq")) == D2R_MPQ_OK);
    CHECK(d2r_mpq_stack_push(s, tpath("stack_patch.mpq")) == D2R_MPQ_OK);
    CHECK(d2r_mpq_stack_count(s) == 2);

    CHECK(d2r_mpq_stack_read(s, "common.txt", &data, &sz) == D2R_MPQ_OK);
    CHECK(sz == 15 && memcmp(data, "patched version", 15) == 0);
    free(data);

    CHECK(d2r_mpq_stack_has(s, "only-base.txt") == 1);
    CHECK(d2r_mpq_stack_has(s, "only-patch.txt") == 1);
    CHECK(d2r_mpq_stack_has(s, "nope.txt") == 0);
    CHECK(d2r_mpq_stack_size(s, "only-base.txt", &sz) == D2R_MPQ_OK &&
          sz == 1);
    CHECK_ERR(D2R_MPQ_ERR_NOT_FOUND,
              d2r_mpq_stack_read(s, "nope.txt", &data, &sz), "stack miss");

    CHECK_ERR(D2R_MPQ_ERR_IO,
              d2r_mpq_stack_push(s, "build/no_such.mpq"), "failed mount");
    CHECK(d2r_mpq_stack_count(s) == 2);
    tspec bad_f[] = {{"common.txt", S("patch"), 0, TM_STORED_UNIT,
                     D2R_MPQ_FLAG_PATCH}};
    bi = t_build(1, 0, NULL, 0, 3, bad_f, 1, &n);
    t_write(tpath("stack_unsupported.mpq"), bi, n);
    free(bi);
    CHECK(d2r_mpq_stack_push(s, tpath("stack_unsupported.mpq")) == D2R_MPQ_OK);
    CHECK_ERR(D2R_MPQ_ERR_UNSUPPORTED,
              d2r_mpq_stack_read(s, "common.txt", &data, &sz), "top error");
    CHECK(data == NULL && sz == 0); /* no fallback to stale lower bytes */

    d2r_mpq_stack_destroy(s);
    puts("mpq: archive priority stack (later wins, missing falls through, errors stop) ok");
}

/* ------------------------------------------------------------------ *
 * 5. threads: concurrent opens (once-init) + concurrent reads
 * ------------------------------------------------------------------ */

enum { NTHREADS = 8, ROUNDS = 40 };

struct targs {
    const d2r_mpq_archive *a; /* NULL: each thread opens its own */
    const char *path;
    const uint8_t *expect;
    uint64_t expect_n;
    int fail;
};

static void *thread_worker(void *p) {
    struct targs *ta = p;
    d2r_mpq_archive *owned = NULL;
    const d2r_mpq_archive *a = ta->a;
    if (!a) {
        if (d2r_mpq_open(&owned, ta->path) != D2R_MPQ_OK) {
            ta->fail = 1;
            return NULL;
        }
        a = owned;
    }
    for (int i = 0; i < ROUNDS; i++) {
        uint8_t *data = NULL;
        uint64_t sz = 0;
        if (d2r_mpq_read_file(a, "data\\sect\\comp.bin", &data, &sz) !=
                D2R_MPQ_OK ||
            sz != ta->expect_n || memcmp(data, ta->expect, (size_t)sz)) {
            ta->fail = 1;
            free(data);
            break;
        }
        free(data);
    }
    d2r_mpq_close(owned);
    return NULL;
}

static void test_threads(void) {
    t_crypt_init();
    size_t cn = 3000;
    uint8_t *c = t_pattern(21, cn);
    tspec f[] = {
        {"data\\sect\\comp.bin", c, cn, 0, TM_COMP_SECT, 0},
        {"plain.bin", c, cn, 0, TM_STORED_UNIT, 0},
    };
    size_t n;
    uint8_t *img = t_build(1, 0, NULL, 0, 3, f, 2, &n);
    t_write(tpath("threads.mpq"), img, n);
    free(img);

    struct targs ta[NTHREADS];
    pthread_t th[NTHREADS];

    /* (a) simultaneous first-open: exercises the once-init lock */
    for (int i = 0; i < NTHREADS; i++) {
        ta[i].a = NULL;
        ta[i].path = tpath("threads.mpq");
        ta[i].expect = c;
        ta[i].expect_n = cn;
        ta[i].fail = 0;
    }
    for (int i = 0; i < NTHREADS; i++)
        CHECK(pthread_create(&th[i], NULL, thread_worker, &ta[i]) == 0);
    for (int i = 0; i < NTHREADS; i++)
        pthread_join(th[i], NULL);
    for (int i = 0; i < NTHREADS; i++)
        CHECK(!ta[i].fail);

    /* (b) one shared archive, concurrent reads */
    d2r_mpq_archive *a = NULL;
    CHECK(d2r_mpq_open(&a, tpath("threads.mpq")) == D2R_MPQ_OK);
    for (int i = 0; i < NTHREADS; i++) {
        ta[i].a = a;
        ta[i].fail = 0;
    }
    for (int i = 0; i < NTHREADS; i++)
        CHECK(pthread_create(&th[i], NULL, thread_worker, &ta[i]) == 0);
    for (int i = 0; i < NTHREADS; i++)
        pthread_join(th[i], NULL);
    for (int i = 0; i < NTHREADS; i++)
        CHECK(!ta[i].fail);
    d2r_mpq_close(a);
    free(c);
    puts("mpq: 8 threads x concurrent open+read ok");
}

/* ------------------------------------------------------------------ *
 * 6. truncation / corruption robustness sweep (ASan/UBSan eyes)
 * ------------------------------------------------------------------ */

static void test_robustness(void) {
    t_crypt_init();
    size_t bn = 8200;
    uint8_t *big = t_content(31, bn);
    tspec f[] = {
        {"r\\one.bin", big, bn, 0, TM_COMP_SECT, D2R_MPQ_FLAG_ENCRYPTED},
        {"r\\two.bin", S("hello"), 5, TM_STORED_UNIT, 0},
    };
    size_t n;
    uint8_t *img = t_build(2, 0x200, S("MZ\x90\x00"), 3, f, 2, &n);
    t_write(tpath("robust.mpq"), img, n);

    /* every truncation point must fail cleanly or (never) crash */
    size_t cuts[] = {0, 1, 0x0f, 0x1f, 0x20, 0x21, 0x1ff, 0x200, 0x21f,
                     0x220, n / 4, n / 2, n - 300, n - 40, n - 1};
    for (size_t i = 0; i < sizeof cuts / sizeof cuts[0]; i++) {
        FILE *fp = fopen(tpath("cut.mpq"), "wb");
        CHECK(fp);
        if (cuts[i])
            fwrite(img, 1, cuts[i], fp);
        fclose(fp);
        d2r_mpq_archive *a = NULL;
        if (d2r_mpq_open(&a, tpath("cut.mpq")) == D2R_MPQ_OK) {
            /* survived: reads must still be safe */
            uint8_t *data = NULL;
            uint64_t sz = 0;
            if (d2r_mpq_read_file(a, "r\\one.bin", &data, &sz) == D2R_MPQ_OK)
                free(data);
            d2r_mpq_enum *e = NULL;
            if (d2r_mpq_enum_open(&e, a) == D2R_MPQ_OK) {
                while (d2r_mpq_enum_next(e) != NULL) {
                }
                d2r_mpq_enum_close(e);
            }
            d2r_mpq_close(a);
        }
    }

    /* single-byte corruption at structurally interesting spots */
    static const size_t spots[] = {0x200 + 0x00, 0x200 + 0x04, 0x200 + 0x08,
                                   0x200 + 0x0c, 0x200 + 0x10, 0x200 + 0x14,
                                   0x200 + 0x18, 0x200 + 0x1c};
    for (size_t i = 0; i < sizeof spots / sizeof spots[0]; i++) {
        uint8_t *copy = t_dup(img, n);
        copy[spots[i]] ^= 0xA5;
        t_write(tpath("corrupt.mpq"), copy, n);
        d2r_mpq_archive *a = NULL;
        if (d2r_mpq_open(&a, tpath("corrupt.mpq")) == D2R_MPQ_OK) {
            uint8_t *data = NULL;
            uint64_t sz = 0;
            if (d2r_mpq_read_file(a, "r\\one.bin", &data, &sz) == D2R_MPQ_OK)
                free(data);
            d2r_mpq_close(a);
        }
        free(copy);
    }

    free(img);
    free(big);
    puts("mpq: truncation/corruption sweep clean");
}

/* ------------------------------------------------------------------ *
 * 7. real-archive smoke: argv = archives [+ names to filter]
 * ------------------------------------------------------------------ */

static int smoke_archive(const char *path, char **only, int only_n) {
    d2r_mpq_archive *a = NULL;
    int rc = d2r_mpq_open(&a, path);
    if (rc != D2R_MPQ_OK) {
        fprintf(stderr, "%s: open failed: %s\n", path, d2r_mpq_errstr(rc));
        return 1;
    }
    d2r_mpq_info info;
    d2r_mpq_get_info(a, &info);
    printf("%s: v%u header@0x%" PRIx64 " sector=%" PRIu64 " hash=%" PRIu64
           " block=%" PRIu64 " files=%" PRIu64 "\n",
           path, info.format_version, info.header_offset, info.sector_size,
           info.hash_entries, info.block_entries, info.file_count);

    const char *dump = getenv("MPQ_TEST_DUMP");
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    unsigned total = 0, failed = 0, dumped = 0;

    d2r_mpq_enum *e = NULL;
    if (!only_n) {
        rc = d2r_mpq_enum_open(&e, a);
        if (rc != D2R_MPQ_OK) {
            printf("  no (listfile): %s\n", d2r_mpq_errstr(rc));
            d2r_mpq_close(a);
            return rc == D2R_MPQ_ERR_NOT_FOUND ? 0 : 1;
        }
    }
    int next_name = 0;
    for (;;) {
        const char *name = only_n ? (next_name < only_n ? only[next_name++] : NULL)
                                 : d2r_mpq_enum_next(e);
        if (!name)
            break;
        total++;
        uint8_t *data = NULL;
        uint64_t sz = 0;
        rc = d2r_mpq_read_file(a, name, &data, &sz);
        if (rc != D2R_MPQ_OK) {
            failed++;
            printf("  FAIL %s: %s\n", name, d2r_mpq_errstr(rc));
            continue;
        }
        if (dump) {
            char pbuf[2048];
            char *rel = strdup(name);
            CHECK(rel);
            for (char *q = rel; *q; q++)
                if (*q == '\\')
                    *q = '/';
            CHECK(rel[0] != '/' && !strchr(rel, ':'));
            for (const char *part = rel; *part;) {
                size_t n = strcspn(part, "/");
                CHECK(n != 0 && !(n == 2 && part[0] == '.' && part[1] == '.'));
                part += n;
                if (*part) part++;
            }
            CHECK(snprintf(pbuf, sizeof pbuf, "%s/%s", dump, rel) <
                  (int)sizeof pbuf);
            char *slash = strrchr(pbuf, '/');
            CHECK(slash);
            *slash = 0;
            CHECK(t_mkdir_p(pbuf) == 0);
            *slash = '/';
            FILE *f = fopen(pbuf, "wb");
            CHECK(f);
            CHECK(fwrite(data, 1, (size_t)sz, f) == sz);
            CHECK(fclose(f) == 0);
            dumped++;
            free(rel);
        }
        free(data);
    }
    d2r_mpq_enum_close(e);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double secs = (double)(t1.tv_sec - t0.tv_sec) +
                  (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
    d2r_mpq_stats st;
    d2r_mpq_get_stats(a, &st);
    printf("  extracted %u files (%u failed) in %.2fs; dumped %u\n", total,
           failed, secs, dumped);
    printf("  stats: stored=%" PRIu64 " zlib=%" PRIu64 " bzip2=%" PRIu64
           " pkware=%" PRIu64 " huffman=%" PRIu64 " adpcm=%" PRIu64 "/%"
           PRIu64 " bytes=%" PRIu64 "\n",
           st.stored, st.zlib, st.bzip2, st.pkware, st.huffman,
           st.adpcm_mono, st.adpcm_stereo, st.bytes_out);
    d2r_mpq_close(a);
    return failed ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc > 1) {
        mkdir("build", 0777); /* harmless in smoke mode */
        int bad = 0;
        if (strcmp(argv[1], "--files") == 0) {
            if (argc < 4) {
                fprintf(stderr, "usage: %s --files archive.mpq name [...]\n", argv[0]);
                return 2;
            }
            bad |= smoke_archive(argv[2], &argv[3], argc - 3);
        }
        else if (argc == 3 && argv[2][0] != '-') {
            struct stat st;
            if (stat(argv[2], &st) == 0 && S_ISREG(st.st_mode)) {
                bad |= smoke_archive(argv[1], NULL, 0);
                bad |= smoke_archive(argv[2], NULL, 0);
            } else
                bad |= smoke_archive(argv[1], &argv[2], 1);
        }
        else
            for (int i = 1; i < argc; i++)
                bad |= smoke_archive(argv[i], NULL, 0);
        return bad;
    }

    mkdir("build", 0777);
    CHECK(t_mkdir_p("build/codex-mpq-finish") == 0);
    t_crypt_init();
    test_threads(); /* Must exercise the production initializer first. */
    test_known_hashes();
    test_independent_codecs();
    test_userdata();
    test_synthetic(1, 0, 0, "syn_v1.mpq");
    test_synthetic(2, 0x200, 1, "syn_v2.mpq");
    test_errors();
    test_stack();
    test_robustness();
    puts("mpq_test: all synthetic tests passed");
    return 0;
}
