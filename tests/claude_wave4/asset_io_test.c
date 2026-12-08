/* asset_io_test.c — synthetic tests for the MPQ overlay (d2r/asset_io.h).
 *
 * Fixtures are independently authored MPQ v1 archives written by the
 * small writer below (public format: header, encrypted hash/block tables,
 * single-unit files). No game bytes are used. Archives are written to
 * argv[1] (default build/claude-wave4/asset_io).
 */
#include "d2r/asset_io.h"
#include "d2r/mpq.h"

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>

static int g_fail, g_pass;

#define CHECK(cond)                                                         \
    do {                                                                    \
        if (cond) {                                                         \
            g_pass++;                                                       \
        } else {                                                            \
            g_fail++;                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                   \
    } while (0)

#define CHECK_RC(expr, want)                                                \
    do {                                                                    \
        int rc_ = (expr);                                                   \
        if (rc_ == (want)) {                                                \
            g_pass++;                                                       \
        } else {                                                            \
            g_fail++;                                                       \
            fprintf(stderr, "FAIL %s:%d: %s = %d (%s), want %d\n",          \
                    __FILE__, __LINE__, #expr, rc_, d2r_asset_errstr(rc_),  \
                    (int)(want));                                           \
        }                                                                   \
    } while (0)

/* ------------------------------------------------------------------ *
 * Minimal MPQ v1 writer (public format)
 * ------------------------------------------------------------------ */

static uint32_t crypt_tab[0x500];

static void crypt_init(void) {
    uint32_t seed = 0x00100001u;
    for (unsigned i = 0; i < 0x100; i++)
        for (unsigned k = 0, j = i; k < 5; k++, j += 0x100) {
            seed = (seed * 125 + 3) % 0x2AAAAB;
            uint32_t hi = (seed & 0xFFFF) << 16;
            seed = (seed * 125 + 3) % 0x2AAAAB;
            crypt_tab[j] = hi | (seed & 0xFFFF);
        }
}

static uint32_t hstr(const char *s, uint32_t type) {
    uint32_t s1 = 0x7FED7FEDu, s2 = 0xEEEEEEEEu;
    for (; *s; s++) {
        uint32_t c = (unsigned char)*s;
        if (c == '/')
            c = '\\';
        if (c >= 'a' && c <= 'z')
            c -= 0x20;
        s1 = crypt_tab[(type << 8) + c] ^ (s1 + s2);
        s2 = c + s1 + s2 + (s2 << 5) + 3;
    }
    return s1;
}

static void encrypt_words(uint32_t *w, size_t n, uint32_t key) {
    uint32_t s2 = 0xEEEEEEEEu;
    for (size_t i = 0; i < n; i++) {
        s2 += crypt_tab[0x400 + (key & 0xFF)];
        uint32_t plain = w[i];
        w[i] = plain ^ (key + s2);
        key = ((~key << 21) + 0x11111111u) | (key >> 11);
        s2 = plain + s2 + (s2 << 5) + 3;
    }
}

enum fx_kind {
    FX_STORED,     /* plain single unit                          */
    FX_ZLIB,       /* valid zlib-compressed single unit          */
    FX_BAD_ZLIB,   /* COMPRESS flag, mask 0x02, garbage payload   */
    FX_PATCH,      /* PATCH flag (unsupported by the reader)      */
    FX_DELETED,    /* EXISTS|DELETE marker                        */
    FX_TRUNCATED,  /* csize runs past end of archive              */
};

typedef struct fx_file {
    const char *name;
    enum fx_kind kind;
    const uint8_t *data;
    uint32_t size;
} fx_file;

#define FX_HASH_ENTRIES 16u

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static int write_archive(const char *path, const fx_file *files, unsigned n) {
    uint8_t *buf = calloc(1, 1u << 20);
    if (!buf)
        return -1;
    uint32_t pos = 0x20;
    uint32_t hash[FX_HASH_ENTRIES * 4];
    uint32_t *blk = calloc(n ? n : 1, 16);
    for (unsigned i = 0; i < FX_HASH_ENTRIES; i++) {
        hash[i * 4 + 0] = hash[i * 4 + 1] = 0xFFFFFFFFu;
        hash[i * 4 + 2] = 0xFFFFFFFFu; /* locale 0xFFFF, platform 0xFFFF */
        hash[i * 4 + 3] = 0xFFFFFFFFu;
    }
    for (unsigned b = 0; b < n; b++) {
        const fx_file *f = &files[b];
        uint32_t off = pos, csize = 0, fsize = f->size;
        uint32_t flags = 0x80000000u | 0x01000000u; /* EXISTS|SINGLE_UNIT */
        switch (f->kind) {
        case FX_STORED:
        case FX_PATCH:
            if (f->size)
                memcpy(buf + pos, f->data, f->size);
            csize = f->size;
            if (f->kind == FX_PATCH)
                flags |= 0x00100000u;
            break;
        case FX_ZLIB: {
            uLongf zl = compressBound(f->size);
            buf[pos] = 0x02;
            if (compress(buf + pos + 1, &zl, f->data, f->size) != Z_OK) {
                free(buf);
                free(blk);
                return -1;
            }
            csize = (uint32_t)zl + 1;
            flags |= 0x00000200u;
            break;
        }
        case FX_BAD_ZLIB: /* needs csize (16) < fsize, else "stored" */
            buf[pos] = 0x02;
            memset(buf + pos + 1, 0xA5, 15);
            csize = 16;
            flags |= 0x00000200u;
            break;
        case FX_DELETED:
            flags = 0x80000000u | 0x02000000u;
            fsize = 0;
            break;
        case FX_TRUNCATED:
            csize = 0x00800000u; /* far beyond the archive */
            break;
        }
        pos += csize < 0x1000 ? csize : 0;
        blk[b * 4 + 0] = off;
        blk[b * 4 + 1] = csize;
        blk[b * 4 + 2] = fsize;
        blk[b * 4 + 3] = flags;

        uint32_t i = hstr(f->name, 0) & (FX_HASH_ENTRIES - 1);
        while (hash[i * 4 + 3] != 0xFFFFFFFFu)
            i = (i + 1) & (FX_HASH_ENTRIES - 1);
        hash[i * 4 + 0] = hstr(f->name, 1);
        hash[i * 4 + 1] = hstr(f->name, 2);
        hash[i * 4 + 2] = 0;  /* locale 0, platform 0 */
        hash[i * 4 + 3] = b;
    }
    encrypt_words(hash, FX_HASH_ENTRIES * 4, hstr("(hash table)", 3));
    encrypt_words(blk, (size_t)n * 4, hstr("(block table)", 3));

    uint32_t hash_pos = pos;
    for (unsigned i = 0; i < FX_HASH_ENTRIES * 4; i++, pos += 4)
        put32(buf + pos, hash[i]);
    uint32_t block_pos = pos;
    for (unsigned i = 0; i < n * 4; i++, pos += 4)
        put32(buf + pos, blk[i]);

    memcpy(buf, "MPQ\x1a", 4);
    put32(buf + 0x04, 0x20);
    put32(buf + 0x08, pos);
    buf[0x0C] = 0;          /* format v1 */
    buf[0x0E] = 3;          /* sector shift: 4096 */
    put32(buf + 0x10, hash_pos);
    put32(buf + 0x14, block_pos);
    put32(buf + 0x18, FX_HASH_ENTRIES);
    put32(buf + 0x1C, n);

    FILE *fp = fopen(path, "wb");
    int ok = fp && fwrite(buf, 1, pos, fp) == pos;
    if (fp && fclose(fp) != 0)
        ok = 0;
    free(buf);
    free(blk);
    return ok ? 0 : -1;
}

/* ------------------------------------------------------------------ *
 * Fixture contents
 * ------------------------------------------------------------------ */

static uint8_t pat_base[300], pat_patch[777], pat_big[20000];
static const uint8_t txt_base_a[] = "base-a";
static const uint8_t txt_c_a[] = "c-a";
static const uint8_t txt_only_base[] = "only in base";
static const uint8_t txt_good[] = "good lower copy";

static char p_base[512], p_patch[512], p_c[512], p_junk[512], p_missing[512];

static int make_fixtures(const char *dir) {
    for (unsigned i = 0; i < sizeof pat_base; i++)
        pat_base[i] = (uint8_t)(i * 7 + 1);
    for (unsigned i = 0; i < sizeof pat_patch; i++)
        pat_patch[i] = (uint8_t)(i * 13 + 5);
    for (unsigned i = 0; i < sizeof pat_big; i++)
        pat_big[i] = (uint8_t)((i / 97) ^ (i & 3));

    snprintf(p_base, sizeof p_base, "%s/base.mpq", dir);
    snprintf(p_patch, sizeof p_patch, "%s/patch.mpq", dir);
    snprintf(p_c, sizeof p_c, "%s/same_prio.mpq", dir);
    snprintf(p_junk, sizeof p_junk, "%s/junk.bin", dir);
    snprintf(p_missing, sizeof p_missing, "%s/does_not_exist.mpq", dir);

    const fx_file base[] = {
        {"data\\a.txt", FX_STORED, txt_base_a, sizeof txt_base_a - 1},
        {"data\\shared.bin", FX_STORED, pat_base, sizeof pat_base},
        {"data\\only_base.txt", FX_STORED, txt_only_base,
         sizeof txt_only_base - 1},
        {"data\\big.bin", FX_ZLIB, pat_big, sizeof pat_big},
        {"data\\bad.dat", FX_STORED, txt_good, sizeof txt_good - 1},
        {"data\\patchy.dat", FX_STORED, txt_good, sizeof txt_good - 1},
        {"data\\trunc.dat", FX_STORED, txt_good, sizeof txt_good - 1},
        {"data\\gone.txt", FX_STORED, txt_good, sizeof txt_good - 1},
        {"data\\empty.bin", FX_STORED, NULL, 0},
    };
    const fx_file patch[] = {
        {"data\\shared.bin", FX_STORED, pat_patch, sizeof pat_patch},
        {"data\\bad.dat", FX_BAD_ZLIB, pat_base, sizeof pat_base},
        {"data\\patchy.dat", FX_PATCH, txt_good, sizeof txt_good - 1},
        {"data\\trunc.dat", FX_TRUNCATED, txt_good, sizeof txt_good - 1},
        {"data\\gone.txt", FX_DELETED, NULL, 0},
    };
    const fx_file same[] = {
        {"data\\a.txt", FX_STORED, txt_c_a, sizeof txt_c_a - 1},
    };
    if (write_archive(p_base, base, sizeof base / sizeof base[0]) ||
        write_archive(p_patch, patch, sizeof patch / sizeof patch[0]) ||
        write_archive(p_c, same, 1))
        return -1;
    FILE *fp = fopen(p_junk, "wb");
    if (!fp)
        return -1;
    for (int i = 0; i < 4096; i++)
        fputc(i & 0x7F, fp);
    fclose(fp);
    remove(p_missing);
    return 0;
}

/* ------------------------------------------------------------------ *
 * Helpers
 * ------------------------------------------------------------------ */

/* Open `name` and read it whole into a fresh buffer. */
static int slurp(d2r_asset_vfs *v, const char *name, uint8_t **out,
                 size_t *len, uint32_t *mount) {
    d2r_asset_handle h;
    int rc = d2r_asset_open(v, name, &h, NULL);
    if (rc)
        return rc;
    uint64_t sz;
    d2r_asset_size(v, h, &sz);
    *out = malloc(sz + 1);
    size_t got = 0, total = 0;
    while ((rc = d2r_asset_read(v, h, *out + total, 64, &got)) == 0 && got)
        total += got;
    *len = total;
    if (mount)
        d2r_asset_handle_mount(v, h, mount);
    d2r_asset_close(v, h);
    return rc;
}

/* Standard overlay: patch (prio 10) mounted FIRST, base (prio 0), then
 * same_prio (prio 0) — exercises priority beating mount order and
 * later-mount-wins on ties. */
static d2r_asset_vfs *standard_vfs(uint32_t *id_patch, uint32_t *id_base,
                                   uint32_t *id_c, unsigned max_handles) {
    d2r_asset_vfs *v = NULL;
    if (d2r_asset_vfs_create(&v, max_handles))
        return NULL;
    if (d2r_asset_vfs_mount(v, p_patch, 10, id_patch, NULL) ||
        d2r_asset_vfs_mount(v, p_base, 0, id_base, NULL) ||
        d2r_asset_vfs_mount(v, p_c, 0, id_c, NULL) ||
        d2r_asset_vfs_freeze(v)) {
        d2r_asset_vfs_destroy(v);
        return NULL;
    }
    return v;
}

/* ------------------------------------------------------------------ *
 * Tests
 * ------------------------------------------------------------------ */

static void test_writer_selfcheck(void) {
    CHECK(hstr("(hash table)", 3) == d2r_mpq_hash_string("(hash table)", 3));
    CHECK(hstr("data\\a.txt", 1) == d2r_mpq_hash_string("DATA/A.TXT", 1));
    d2r_mpq_archive *a = NULL;
    CHECK_RC(d2r_mpq_open(&a, p_base), D2R_MPQ_OK);
    d2r_mpq_info info;
    if (a && d2r_mpq_get_info(a, &info) == D2R_MPQ_OK)
        CHECK(info.file_count == 9);
    d2r_mpq_close(a);
}

static void test_create_and_setup(void) {
    d2r_asset_vfs *v = NULL;
    CHECK_RC(d2r_asset_vfs_create(NULL, 0), D2R_ASSET_ERR_ARG);
    CHECK_RC(d2r_asset_vfs_create(&v, D2R_ASSET_MAX_HANDLES_LIMIT + 1),
             D2R_ASSET_ERR_ARG);
    CHECK(v == NULL);
    CHECK_RC(d2r_asset_vfs_create(&v, 0), D2R_ASSET_OK);

    d2r_asset_origin o;
    uint32_t id = 99;
    CHECK_RC(d2r_asset_vfs_mount(v, p_missing, 0, &id, &o),
             D2R_ASSET_ERR_ARCHIVE);
    CHECK(id == 0 && o.mount_id == 0 && o.mpq_err == D2R_MPQ_ERR_IO);
    CHECK_RC(d2r_asset_vfs_mount(v, p_junk, 0, &id, &o),
             D2R_ASSET_ERR_ARCHIVE);
    CHECK(o.mpq_err == D2R_MPQ_ERR_NO_HEADER);
    CHECK(d2r_asset_vfs_mount_count(v) == 0);

    uint32_t a = 0, b = 0;
    CHECK_RC(d2r_asset_vfs_mount(v, p_base, 0, &a, &o), D2R_ASSET_OK);
    CHECK(a != 0 && o.mount_id == a && o.mpq_err == 0);
    CHECK_RC(d2r_asset_vfs_mount(v, p_patch, 5, &b, NULL), D2R_ASSET_OK);
    CHECK(b != 0 && b != a);
    CHECK(d2r_asset_vfs_mount_count(v) == 2);

    d2r_asset_handle h = 7;
    uint64_t sz;
    CHECK_RC(d2r_asset_open(v, "data\\a.txt", &h, NULL),
             D2R_ASSET_ERR_NOT_FROZEN);
    CHECK(h == 0);
    CHECK_RC(d2r_asset_stat(v, "data\\a.txt", &sz, NULL),
             D2R_ASSET_ERR_NOT_FROZEN);

    /* Unmount during setup: patch disappears from lookups. */
    CHECK_RC(d2r_asset_vfs_unmount(v, b), D2R_ASSET_OK);
    CHECK_RC(d2r_asset_vfs_unmount(v, b), D2R_ASSET_ERR_ARG);
    CHECK_RC(d2r_asset_vfs_unmount(v, 0), D2R_ASSET_ERR_ARG);
    CHECK(d2r_asset_vfs_mount_count(v) == 1);

    CHECK_RC(d2r_asset_vfs_freeze(v), D2R_ASSET_OK);
    CHECK_RC(d2r_asset_vfs_freeze(v), D2R_ASSET_OK); /* idempotent */
    CHECK_RC(d2r_asset_vfs_mount(v, p_patch, 0, NULL, NULL),
             D2R_ASSET_ERR_FROZEN);
    CHECK_RC(d2r_asset_vfs_unmount(v, a), D2R_ASSET_ERR_FROZEN);

    d2r_asset_origin so;
    CHECK_RC(d2r_asset_stat(v, "data\\shared.bin", &sz, &so), D2R_ASSET_OK);
    CHECK(sz == sizeof pat_base && so.mount_id == a);
    d2r_asset_vfs_destroy(v);
    d2r_asset_vfs_destroy(NULL);
}

static void test_priority(void) {
    uint32_t ip, ib, ic;
    d2r_asset_vfs *v = standard_vfs(&ip, &ib, &ic, 0);
    CHECK(v != NULL);
    if (!v)
        return;
    CHECK(d2r_asset_vfs_mount_count(v) == 3);

    uint8_t *d;
    size_t n;
    uint32_t m;
    /* Higher priority wins although mounted first. */
    CHECK_RC(slurp(v, "data\\shared.bin", &d, &n, &m), D2R_ASSET_OK);
    CHECK(n == sizeof pat_patch && memcmp(d, pat_patch, n) == 0 && m == ip);
    free(d);
    /* Equal priority: later mount (same_prio.mpq) wins. Name matching
     * is case-insensitive with '/' == '\\'. */
    CHECK_RC(slurp(v, "DATA/A.TXT", &d, &n, &m), D2R_ASSET_OK);
    CHECK(n == 3 && memcmp(d, "c-a", 3) == 0 && m == ic);
    free(d);
    /* NOT_FOUND falls through to the lowest archive. */
    CHECK_RC(slurp(v, "data\\only_base.txt", &d, &n, &m), D2R_ASSET_OK);
    CHECK(n == sizeof txt_only_base - 1 && m == ib);
    free(d);
    /* zlib-coded file decodes through the overlay. */
    CHECK_RC(slurp(v, "data\\big.bin", &d, &n, &m), D2R_ASSET_OK);
    CHECK(n == sizeof pat_big && memcmp(d, pat_big, n) == 0 && m == ib);
    free(d);
    /* Deleted marker in the upper archive is NOT_FOUND there and falls
     * through (same rule as d2r_mpq_stack). */
    CHECK_RC(slurp(v, "data\\gone.txt", &d, &n, &m), D2R_ASSET_OK);
    CHECK(m == ib && n == sizeof txt_good - 1);
    free(d);

    d2r_asset_origin o;
    d2r_asset_handle h = 5;
    CHECK_RC(d2r_asset_open(v, "data\\nope.txt", &h, &o),
             D2R_ASSET_ERR_NOT_FOUND);
    CHECK(h == 0 && o.mount_id == 0 && o.mpq_err == D2R_MPQ_ERR_NOT_FOUND);
    uint64_t sz = 1;
    CHECK_RC(d2r_asset_stat(v, "data\\nope.txt", &sz, &o),
             D2R_ASSET_ERR_NOT_FOUND);
    CHECK(sz == 0);
    CHECK_RC(d2r_asset_stat(v, "data\\shared.bin", &sz, &o), D2R_ASSET_OK);
    CHECK(sz == sizeof pat_patch && o.mount_id == ip);
    CHECK(d2r_asset_open_count(v) == 0);
    d2r_asset_vfs_destroy(v);
}

static void test_errors_no_fallback(void) {
    uint32_t ip, ib, ic;
    d2r_asset_vfs *v = standard_vfs(&ip, &ib, &ic, 0);
    if (!v) {
        CHECK(0);
        return;
    }
    d2r_asset_origin o;
    d2r_asset_handle h = 1;
    /* Corrupt zlib in the patch: error, NOT the good base copy. */
    CHECK_RC(d2r_asset_open(v, "data\\bad.dat", &h, &o),
             D2R_ASSET_ERR_ARCHIVE);
    CHECK(h == 0 && o.mount_id == ip && o.mpq_err == D2R_MPQ_ERR_DECOMPRESS);
    /* Patch-flagged file: unsupported, no fallback. */
    CHECK_RC(d2r_asset_open(v, "data\\patchy.dat", &h, &o),
             D2R_ASSET_ERR_ARCHIVE);
    CHECK(o.mount_id == ip && o.mpq_err == D2R_MPQ_ERR_UNSUPPORTED);
    /* Data range beyond the archive: truncated, no fallback. */
    CHECK_RC(d2r_asset_open(v, "data\\trunc.dat", &h, &o),
             D2R_ASSET_ERR_ARCHIVE);
    CHECK(o.mount_id == ip && o.mpq_err == D2R_MPQ_ERR_TRUNCATED);
    /* stat is metadata only; codec, patch and truncation errors surface
     * at open, without falling back to the readable lower copy. */
    uint64_t sz = 0;
    CHECK_RC(d2r_asset_stat(v, "data\\bad.dat", &sz, &o), D2R_ASSET_OK);
    CHECK(o.mount_id == ip && sz == sizeof pat_base);
    CHECK_RC(d2r_asset_stat(v, "data\\patchy.dat", &sz, &o), D2R_ASSET_OK);
    CHECK(o.mount_id == ip && sz == sizeof txt_good - 1 && o.mpq_err == 0);
    CHECK_RC(d2r_asset_stat(v, "data\\trunc.dat", &sz, &o), D2R_ASSET_OK);
    CHECK(o.mount_id == ip && sz == sizeof txt_good - 1 && o.mpq_err == 0);
    CHECK(d2r_asset_open_count(v) == 0);

    /* Argument errors. */
    CHECK_RC(d2r_asset_open(v, NULL, &h, NULL), D2R_ASSET_ERR_ARG);
    CHECK_RC(d2r_asset_open(v, "data\\a.txt", NULL, NULL), D2R_ASSET_ERR_ARG);
    CHECK_RC(d2r_asset_open(NULL, "data\\a.txt", &h, NULL),
             D2R_ASSET_ERR_ARG);
    CHECK_RC(d2r_asset_stat(v, "data\\a.txt", NULL, NULL), D2R_ASSET_ERR_ARG);
    d2r_asset_vfs_destroy(v);
}

static void test_handles(void) {
    d2r_asset_vfs *v = standard_vfs(NULL, NULL, NULL, 2);
    if (!v) {
        CHECK(0);
        return;
    }
    d2r_asset_handle h1, h2, h3 = 9;
    CHECK_RC(d2r_asset_open(v, "data\\a.txt", &h1, NULL), D2R_ASSET_OK);
    CHECK_RC(d2r_asset_open(v, "data\\a.txt", &h2, NULL), D2R_ASSET_OK);
    CHECK(h1 != 0 && h2 != 0 && h1 != h2);
    CHECK(d2r_asset_open_count(v) == 2);

    /* Table full (max 2): LIMIT, no leak, *out = 0. */
    d2r_asset_origin o;
    CHECK_RC(d2r_asset_open(v, "data\\only_base.txt", &h3, &o),
             D2R_ASSET_ERR_LIMIT);
    CHECK(h3 == 0 && d2r_asset_open_count(v) == 2);

    /* Independent cursors on two handles to the same file. */
    char c;
    size_t got;
    CHECK_RC(d2r_asset_read(v, h1, &c, 1, &got), D2R_ASSET_OK);
    uint64_t p1, p2;
    d2r_asset_tell(v, h1, &p1);
    d2r_asset_tell(v, h2, &p2);
    CHECK(p1 == 1 && p2 == 0);

    /* Close: handle becomes stale; slot reuse yields a new value. */
    CHECK_RC(d2r_asset_close(v, h1), D2R_ASSET_OK);
    CHECK(d2r_asset_open_count(v) == 1);
    CHECK_RC(d2r_asset_close(v, h1), D2R_ASSET_ERR_BAD_HANDLE);
    CHECK_RC(d2r_asset_read(v, h1, &c, 1, &got), D2R_ASSET_ERR_BAD_HANDLE);
    CHECK(got == 0);
    CHECK_RC(d2r_asset_seek(v, h1, 0, D2R_ASSET_SEEK_SET, NULL),
             D2R_ASSET_ERR_BAD_HANDLE);
    CHECK_RC(d2r_asset_tell(v, h1, &p1), D2R_ASSET_ERR_BAD_HANDLE);
    CHECK_RC(d2r_asset_size(v, h1, &p1), D2R_ASSET_ERR_BAD_HANDLE);
    uint32_t mid;
    CHECK_RC(d2r_asset_handle_mount(v, h1, &mid), D2R_ASSET_ERR_BAD_HANDLE);

    CHECK_RC(d2r_asset_open(v, "data\\only_base.txt", &h3, NULL),
             D2R_ASSET_OK);
    CHECK(h3 != 0 && h3 != h1 && h3 != h2);
    CHECK_RC(d2r_asset_read(v, h1, &c, 1, &got), D2R_ASSET_ERR_BAD_HANDLE);

    /* Cycling one slot many times never repeats a recent value. */
    d2r_asset_handle prev = h3;
    int distinct = 1;
    for (int i = 0; i < 1000; i++) {
        d2r_asset_close(v, prev);
        d2r_asset_handle nh;
        if (d2r_asset_open(v, "data\\a.txt", &nh, NULL) != 0 || nh == 0 ||
            nh == prev || nh == h1) {
            distinct = 0;
            break;
        }
        prev = nh;
    }
    CHECK(distinct);

    /* Junk handles. */
    CHECK_RC(d2r_asset_close(v, 0), D2R_ASSET_ERR_BAD_HANDLE);
    CHECK_RC(d2r_asset_close(v, 0xFFFFFFFFu), D2R_ASSET_ERR_BAD_HANDLE);
    CHECK_RC(d2r_asset_close(v, 3u), D2R_ASSET_ERR_BAD_HANDLE); /* idx 2 */
    CHECK_RC(d2r_asset_close(v, h2 ^ (1u << 12)), D2R_ASSET_ERR_BAD_HANDLE);
    CHECK(d2r_asset_open_count(v) == 2);
    CHECK_RC(d2r_asset_close(NULL, h2), D2R_ASSET_ERR_ARG);

    /* Destroy with handles still open: ASan/LSan verifies cleanup. */
    d2r_asset_vfs_destroy(v);
}

static void test_cursor(void) {
    uint32_t ip;
    d2r_asset_vfs *v = standard_vfs(&ip, NULL, NULL, 0);
    if (!v) {
        CHECK(0);
        return;
    }
    d2r_asset_handle h;
    CHECK_RC(d2r_asset_open(v, "data\\shared.bin", &h, NULL), D2R_ASSET_OK);
    uint64_t sz = 0, pos = 0;
    CHECK_RC(d2r_asset_size(v, h, &sz), D2R_ASSET_OK);
    CHECK(sz == 777);
    uint32_t mid = 0;
    CHECK_RC(d2r_asset_handle_mount(v, h, &mid), D2R_ASSET_OK);
    CHECK(mid == ip);

    uint8_t buf[1024];
    size_t got = 0;
    CHECK_RC(d2r_asset_read(v, h, buf, 700, &got), D2R_ASSET_OK);
    CHECK(got == 700 && memcmp(buf, pat_patch, 700) == 0);
    /* Short read at EOF, then 0-byte success. */
    CHECK_RC(d2r_asset_read(v, h, buf, 700, &got), D2R_ASSET_OK);
    CHECK(got == 77 && memcmp(buf, pat_patch + 700, 77) == 0);
    CHECK_RC(d2r_asset_read(v, h, buf, 10, &got), D2R_ASSET_OK);
    CHECK(got == 0);
    CHECK_RC(d2r_asset_read(v, h, NULL, 0, &got), D2R_ASSET_OK);
    CHECK_RC(d2r_asset_read(v, h, NULL, 1, &got), D2R_ASSET_ERR_ARG);
    CHECK_RC(d2r_asset_read(v, h, buf, 1, NULL), D2R_ASSET_ERR_ARG);

    /* Seeks. */
    CHECK_RC(d2r_asset_seek(v, h, 100, D2R_ASSET_SEEK_SET, &pos),
             D2R_ASSET_OK);
    CHECK(pos == 100);
    CHECK_RC(d2r_asset_seek(v, h, 50, D2R_ASSET_SEEK_CUR, &pos),
             D2R_ASSET_OK);
    CHECK(pos == 150);
    CHECK_RC(d2r_asset_read(v, h, buf, 4, &got), D2R_ASSET_OK);
    CHECK(got == 4 && memcmp(buf, pat_patch + 150, 4) == 0);
    CHECK_RC(d2r_asset_seek(v, h, -10, D2R_ASSET_SEEK_CUR, &pos),
             D2R_ASSET_OK);
    CHECK(pos == 144);
    CHECK_RC(d2r_asset_seek(v, h, -7, D2R_ASSET_SEEK_END, &pos),
             D2R_ASSET_OK);
    CHECK(pos == 770);
    CHECK_RC(d2r_asset_read(v, h, buf, 100, &got), D2R_ASSET_OK);
    CHECK(got == 7 && memcmp(buf, pat_patch + 770, 7) == 0);
    /* Seeking to exactly EOF is allowed; one past is not. */
    CHECK_RC(d2r_asset_seek(v, h, 0, D2R_ASSET_SEEK_END, &pos),
             D2R_ASSET_OK);
    CHECK(pos == 777);
    CHECK_RC(d2r_asset_seek(v, h, 777, D2R_ASSET_SEEK_SET, &pos),
             D2R_ASSET_OK);

    /* Failed seeks leave the cursor and *pos_out untouched. */
    CHECK_RC(d2r_asset_seek(v, h, 10, D2R_ASSET_SEEK_SET, NULL),
             D2R_ASSET_OK);
    pos = 12345;
    CHECK_RC(d2r_asset_seek(v, h, 778, D2R_ASSET_SEEK_SET, &pos),
             D2R_ASSET_ERR_SEEK);
    CHECK_RC(d2r_asset_seek(v, h, -1, D2R_ASSET_SEEK_SET, &pos),
             D2R_ASSET_ERR_SEEK);
    CHECK_RC(d2r_asset_seek(v, h, -11, D2R_ASSET_SEEK_CUR, &pos),
             D2R_ASSET_ERR_SEEK);
    CHECK_RC(d2r_asset_seek(v, h, 1, D2R_ASSET_SEEK_END, &pos),
             D2R_ASSET_ERR_SEEK);
    CHECK_RC(d2r_asset_seek(v, h, INT64_MIN, D2R_ASSET_SEEK_END, &pos),
             D2R_ASSET_ERR_SEEK);
    CHECK_RC(d2r_asset_seek(v, h, INT64_MAX, D2R_ASSET_SEEK_CUR, &pos),
             D2R_ASSET_ERR_SEEK);
    CHECK_RC(d2r_asset_seek(v, h, 0, 3, &pos), D2R_ASSET_ERR_ARG);
    CHECK_RC(d2r_asset_seek(v, h, 0, -1, &pos), D2R_ASSET_ERR_ARG);
    CHECK(pos == 12345);
    CHECK_RC(d2r_asset_tell(v, h, &pos), D2R_ASSET_OK);
    CHECK(pos == 10);
    CHECK_RC(d2r_asset_tell(v, h, NULL), D2R_ASSET_ERR_ARG);
    CHECK_RC(d2r_asset_close(v, h), D2R_ASSET_OK);

    /* Empty file. */
    CHECK_RC(d2r_asset_open(v, "data\\empty.bin", &h, NULL), D2R_ASSET_OK);
    CHECK_RC(d2r_asset_size(v, h, &sz), D2R_ASSET_OK);
    CHECK(sz == 0);
    CHECK_RC(d2r_asset_read(v, h, buf, 8, &got), D2R_ASSET_OK);
    CHECK(got == 0);
    CHECK_RC(d2r_asset_seek(v, h, 0, D2R_ASSET_SEEK_END, &pos),
             D2R_ASSET_OK);
    CHECK_RC(d2r_asset_seek(v, h, 1, D2R_ASSET_SEEK_SET, &pos),
             D2R_ASSET_ERR_SEEK);
    CHECK_RC(d2r_asset_close(v, h), D2R_ASSET_OK);
    CHECK(d2r_asset_open_count(v) == 0);
    d2r_asset_vfs_destroy(v);
}

/* Concurrent open/read/seek/close after freeze. */
typedef struct worker_arg {
    d2r_asset_vfs *v;
    int errors;
} worker_arg;

static void *worker(void *p) {
    worker_arg *w = p;
    uint8_t buf[512];
    for (int it = 0; it < 200; it++) {
        d2r_asset_handle h;
        const char *name = (it & 1) ? "data\\big.bin" : "data\\shared.bin";
        const uint8_t *want = (it & 1) ? pat_big : pat_patch;
        uint64_t want_n = (it & 1) ? sizeof pat_big : sizeof pat_patch;
        if (d2r_asset_open(w->v, name, &h, NULL)) {
            w->errors++;
            continue;
        }
        uint64_t off = (uint64_t)(it * 37) % want_n;
        size_t got = 0;
        if (d2r_asset_seek(w->v, h, (int64_t)off, D2R_ASSET_SEEK_SET, NULL) ||
            d2r_asset_read(w->v, h, buf, sizeof buf, &got) ||
            got != (want_n - off < sizeof buf ? want_n - off : sizeof buf) ||
            memcmp(buf, want + off, got) != 0)
            w->errors++;
        if (d2r_asset_close(w->v, h))
            w->errors++;
    }
    return NULL;
}

static void test_threads(void) {
    d2r_asset_vfs *v = standard_vfs(NULL, NULL, NULL, 16);
    if (!v) {
        CHECK(0);
        return;
    }
    enum { N = 6 };
    pthread_t t[N];
    worker_arg a[N];
    for (int i = 0; i < N; i++) {
        a[i].v = v;
        a[i].errors = 0;
        CHECK(pthread_create(&t[i], NULL, worker, &a[i]) == 0);
    }
    int errs = 0;
    for (int i = 0; i < N; i++) {
        pthread_join(t[i], NULL);
        errs += a[i].errors;
    }
    CHECK(errs == 0);
    CHECK(d2r_asset_open_count(v) == 0);
    d2r_asset_vfs_destroy(v);
}

static void test_errstr(void) {
    for (int e = D2R_ASSET_OK; e <= D2R_ASSET_ERR_NOMEM; e++)
        CHECK(strcmp(d2r_asset_errstr(e), "unknown asset error") != 0);
    CHECK(strcmp(d2r_asset_errstr(-1), "unknown asset error") == 0);
}

static int mkdirs(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++)
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0755) && errno != EEXIST)
                return -1;
            *p = '/';
        }
    return (mkdir(tmp, 0755) && errno != EEXIST) ? -1 : 0;
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "build/claude-wave4/asset_io";
    crypt_init();
    if (mkdirs(dir) || make_fixtures(dir)) {
        fprintf(stderr, "cannot write fixtures under %s\n", dir);
        return 2;
    }
    test_writer_selfcheck();
    test_create_and_setup();
    test_priority();
    test_errors_no_fallback();
    test_handles();
    test_cursor();
    test_threads();
    test_errstr();
    printf("asset_io_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
