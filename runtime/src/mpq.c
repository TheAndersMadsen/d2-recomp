/* d2r/mpq.c — native MPQ v1/v2 archive reader. See d2r/mpq.h for the
 * scope, safety and threading contracts.
 *
 * Layout of this TU:
 *   1. small utilities, bounds-checked readers, error strings
 *   2. one-time tables: MPQ crypt, DCL (implode) decode tables
 *   3. hashing / word decryption
 *   4. PKWARE DCL explode  (written from the DCL format description;
 *      verified against the reference test vector 00 04 82 24 25 8f
 *      80 7f -> "AIAIAIAIAIAIA")
 *   5. adaptive (FGK) huffman  (MPQ flavor: 1-byte data-type header,
 *      symbol 0x100 = end, 0x101 = NYT escape, sparse and predefined
 *      distribution modes)
 *   6. MPQ IMA-ADPCM mono/stereo
 *   7. zlib / bzip2 wrappers + the masked decompression chain
 *      (chain order bzip2 -> pkware -> zlib -> huffman -> adpcm-st ->
 *      adpcm-mono, the exact reverse of the compression order)
 *   8. archive open/close: header search, table decrypt + sanity
 *   9. file lookup, keys, sector decoder
 *  10. public API, enumeration, priority stack
 *
 * Archive byte ranges are checked against the mapped file before access.
 * The self-test exercises truncated and malformed synthetic archives.
 */
#define _POSIX_C_SOURCE 200809L

#include "d2r/mpq.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#include <bzlib.h>
#include <zlib.h>

#if defined(__APPLE__) || defined(__linux__) || defined(__unix__)
#define D2R_MPQ_HAVE_MMAP 1
#include <fcntl.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

/* ------------------------------------------------------------------ *
 * 1. Utilities
 * ------------------------------------------------------------------ */

const char *d2r_mpq_errstr(int err) {
    switch (err) {
    case D2R_MPQ_OK:            return "ok";
    case D2R_MPQ_ERR_ARG:       return "bad argument";
    case D2R_MPQ_ERR_IO:        return "archive i/o error";
    case D2R_MPQ_ERR_NO_HEADER: return "no MPQ header found";
    case D2R_MPQ_ERR_BAD_HEADER:return "bad MPQ header";
    case D2R_MPQ_ERR_TRUNCATED: return "archive truncated";
    case D2R_MPQ_ERR_BAD_TABLE: return "hash/block table failed sanity (wrong key or corrupt)";
    case D2R_MPQ_ERR_NOT_FOUND: return "file not found";
    case D2R_MPQ_ERR_UNSUPPORTED: return "unsupported MPQ feature (patch file / sparse / LZMA / v3/v4)";
    case D2R_MPQ_ERR_DECOMPRESS:return "decompression failed or size mismatch";
    case D2R_MPQ_ERR_NOMEM:     return "out of memory";
    default:                    return "unknown error";
    }
}

static uint32_t rd16(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd64(const uint8_t *p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

/* Sanity caps — nothing D2 ships comes near these; they stop absurd
 * crafted values before any allocation. */
#define D2R_MPQ_MAX_TABLE_ENTRIES (1uLL << 26) /* 64M hash/block entries */
#define D2R_MPQ_MAX_BLOCK_SHIFT   21u          /* sector_size <= 1 GiB   */

/* ------------------------------------------------------------------ *
 * 2. One-time tables
 *
 * Built exactly once even under concurrent d2r_mpq_open(): a flag-guarded
 * critical section. The fast path is a single acquire load; the builder
 * holds an atomic_flag lock so duplicate builders wait instead of racing
 * (concurrent identical writes would still be a C data race). Readers
 * never touch this once an archive exists.
 * ------------------------------------------------------------------ */

static uint32_t g_crypt_table[0x500];
static uint8_t g_dcl_len_peek[256];      /* 8-bit stream value -> length code */
static uint8_t g_dcl_dist_peek[256];     /* 8-bit stream value -> position idx */
static uint16_t g_dcl_lit_tab[1u << 13]; /* 13-bit value -> literal | nbits<<8 */
static atomic_int g_tables_ready;
static atomic_flag g_tables_lock = ATOMIC_FLAG_INIT;

/* PKWARE DCL fixed codes (format constants, shared with mpq_explode).
 * Lengths and distances are Shannon-Fano codes read LSB-first: the low
 * `bits` bits of an 8-bit peek select the symbol, then exactly `bits`
 * are consumed. */
static const uint8_t len_bits[16] = {3,2,3,3,4,4,4,5,5,5,5,6,6,6,7,7};
static const uint8_t len_code[16] = {0x05,0x03,0x01,0x06,0x0A,0x02,0x0C,0x14,
                                     0x04,0x18,0x08,0x30,0x10,0x20,0x40,0x00};
static const uint8_t dist_bits[64] = {
    2,4,4,5,5,5,5,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,7,7,
    7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
    8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,
};
static const uint8_t dist_code[64] = {
    0x03,0x0D,0x05,0x19,0x09,0x11,0x01,0x3E,0x1E,0x2E,0x0E,0x36,
    0x16,0x26,0x06,0x3A,0x1A,0x2A,0x0A,0x32,0x12,0x22,0x42,0x02,
    0x7C,0x3C,0x5C,0x1C,0x6C,0x2C,0x4C,0x0C,0x74,0x34,0x54,0x14,
    0x64,0x24,0x44,0x04,0x78,0x38,0x58,0x18,0x68,0x28,0x48,0x08,
    0xF0,0x70,0xB0,0x30,0xD0,0x50,0x90,0x10,0xE0,0x60,0xA0,0x20,
    0xC0,0x40,0x80,0x00,
};

static void tables_build(void) {
    /* MPQ crypt table, seed 0x00100001 (public algorithm). 5 entries per
     * index1, interleaved column-wise into the 0x500-entry table —
     * identical to tools/mpq.py crypt_table(). */
    uint32_t seed = 0x00100001u;
    for (unsigned index1 = 0; index1 < 0x100; index1++) {
        unsigned index2 = index1;
        for (unsigned k = 0; k < 5; k++) {
            seed = (seed * 125 + 3) % 0x2AAAAB;
            uint32_t temp1 = (seed & 0xFFFF) << 16;
            seed = (seed * 125 + 3) % 0x2AAAAB;
            uint32_t temp2 = seed & 0xFFFF;
            g_crypt_table[index2] = temp1 | temp2;
            index2 += 0x100;
        }
    }

    for (int v = 255; v >= 0; v--) {
        int li = 0, di = 0;
        for (int i = 15; i >= 0; i--) {
            uint32_t mask = (1u << len_bits[i]) - 1;
            if (((uint32_t)v & mask) == ((uint32_t)len_code[i] & mask)) li = i;
        }
        for (int i = 63; i >= 0; i--) {
            uint32_t mask = (1u << dist_bits[i]) - 1;
            if (((uint32_t)v & mask) == ((uint32_t)dist_code[i] & mask)) di = i;
        }
        g_dcl_len_peek[v] = (uint8_t)li;
        g_dcl_dist_peek[v] = (uint8_t)di;
    }

    /* Published ASCII literal codes are already in LSB-first stream
     * order. Expand each prefix over all its 13-bit extensions. */
    static const uint8_t lit_bits[256] = {
        0x0B,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x08,0x07,0x0C,0x0C,0x07,0x0C,0x0C,
        0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0D,0x0C,0x0C,0x0C,0x0C,0x0C,
        0x04,0x0A,0x08,0x0C,0x0A,0x0C,0x0A,0x08,0x07,0x07,0x08,0x09,0x07,0x06,0x07,0x08,
        0x07,0x06,0x07,0x07,0x07,0x07,0x08,0x07,0x07,0x08,0x08,0x0C,0x0B,0x07,0x09,0x0B,
        0x0C,0x06,0x07,0x06,0x06,0x05,0x07,0x08,0x08,0x06,0x0B,0x09,0x06,0x07,0x06,0x06,
        0x07,0x0B,0x06,0x06,0x06,0x07,0x09,0x08,0x09,0x09,0x0B,0x08,0x0B,0x09,0x0C,0x08,
        0x0C,0x05,0x06,0x06,0x06,0x05,0x06,0x06,0x06,0x05,0x0B,0x07,0x05,0x06,0x05,0x05,
        0x06,0x0A,0x05,0x05,0x05,0x05,0x08,0x07,0x08,0x08,0x0A,0x0B,0x0B,0x0C,0x0C,0x0C,
        0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,
        0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,
        0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,
        0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,
        0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,
        0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,
        0x0D,0x0C,0x0D,0x0D,0x0D,0x0C,0x0D,0x0D,0x0D,0x0C,0x0D,0x0D,0x0D,0x0D,0x0C,0x0D,
        0x0D,0x0D,0x0C,0x0C,0x0C,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,0x0D,
    };
    static const uint16_t lit_code[256] = {
        0x0490,0x0FE0,0x07E0,0x0BE0,0x03E0,0x0DE0,0x05E0,0x09E0,
        0x01E0,0x00B8,0x0062,0x0EE0,0x06E0,0x0022,0x0AE0,0x02E0,
        0x0CE0,0x04E0,0x08E0,0x00E0,0x0F60,0x0760,0x0B60,0x0360,
        0x0D60,0x0560,0x1240,0x0960,0x0160,0x0E60,0x0660,0x0A60,
        0x000F,0x0250,0x0038,0x0260,0x0050,0x0C60,0x0390,0x00D8,
        0x0042,0x0002,0x0058,0x01B0,0x007C,0x0029,0x003C,0x0098,
        0x005C,0x0009,0x001C,0x006C,0x002C,0x004C,0x0018,0x000C,
        0x0074,0x00E8,0x0068,0x0460,0x0090,0x0034,0x00B0,0x0710,
        0x0860,0x0031,0x0054,0x0011,0x0021,0x0017,0x0014,0x00A8,
        0x0028,0x0001,0x0310,0x0130,0x003E,0x0064,0x001E,0x002E,
        0x0024,0x0510,0x000E,0x0036,0x0016,0x0044,0x0030,0x00C8,
        0x01D0,0x00D0,0x0110,0x0048,0x0610,0x0150,0x0060,0x0088,
        0x0FA0,0x0007,0x0026,0x0006,0x003A,0x001B,0x001A,0x002A,
        0x000A,0x000B,0x0210,0x0004,0x0013,0x0032,0x0003,0x001D,
        0x0012,0x0190,0x000D,0x0015,0x0005,0x0019,0x0008,0x0078,
        0x00F0,0x0070,0x0290,0x0410,0x0010,0x07A0,0x0BA0,0x03A0,
        0x0240,0x1C40,0x0C40,0x1440,0x0440,0x1840,0x0840,0x1040,
        0x0040,0x1F80,0x0F80,0x1780,0x0780,0x1B80,0x0B80,0x1380,
        0x0380,0x1D80,0x0D80,0x1580,0x0580,0x1980,0x0980,0x1180,
        0x0180,0x1E80,0x0E80,0x1680,0x0680,0x1A80,0x0A80,0x1280,
        0x0280,0x1C80,0x0C80,0x1480,0x0480,0x1880,0x0880,0x1080,
        0x0080,0x1F00,0x0F00,0x1700,0x0700,0x1B00,0x0B00,0x1300,
        0x0DA0,0x05A0,0x09A0,0x01A0,0x0EA0,0x06A0,0x0AA0,0x02A0,
        0x0CA0,0x04A0,0x08A0,0x00A0,0x0F20,0x0720,0x0B20,0x0320,
        0x0D20,0x0520,0x0920,0x0120,0x0E20,0x0620,0x0A20,0x0220,
        0x0C20,0x0420,0x0820,0x0020,0x0FC0,0x07C0,0x0BC0,0x03C0,
        0x0DC0,0x05C0,0x09C0,0x01C0,0x0EC0,0x06C0,0x0AC0,0x02C0,
        0x0CC0,0x04C0,0x08C0,0x00C0,0x0F40,0x0740,0x0B40,0x0340,
        0x0300,0x0D40,0x1D00,0x0D00,0x1500,0x0540,0x0500,0x1900,
        0x0900,0x0940,0x1100,0x0100,0x1E00,0x0E00,0x0140,0x1600,
        0x0600,0x1A00,0x0E40,0x0640,0x0A40,0x0A00,0x1200,0x0200,
        0x1C00,0x0C00,0x1400,0x0400,0x1800,0x0800,0x1000,0x0000,
    };
    for (unsigned lit = 0; lit < 256; lit++) {
        unsigned nbits = lit_bits[lit];
        unsigned code = lit_code[lit] & ((1u << nbits) - 1);
        unsigned shift = 13 - nbits;
        uint16_t entry = (uint16_t)(lit | (nbits << 8));
        for (unsigned ext = 0; ext < (1u << shift); ext++)
            g_dcl_lit_tab[code | (ext << nbits)] = entry;
    }
}

static void tables_init(void) {
    /* Fast path: already built. */
    if (atomic_load_explicit(&g_tables_ready, memory_order_acquire))
        return;
    /* Slow path: one builder inside the flag lock, the rest parked on
     * the ready flag (build cost is microseconds; a plain spin keeps
     * this dependency-free). */
    if (atomic_flag_test_and_set_explicit(&g_tables_lock,
                                          memory_order_acquire)) {
        while (!atomic_load_explicit(&g_tables_ready, memory_order_acquire))
        {
#if defined(D2R_MPQ_HAVE_MMAP)
            sched_yield();
#endif
        }
        return;
    }
    /* A caller may have observed ready=0 before another builder finished
     * and released the lock. Recheck under the lock before any writes. */
    if (!atomic_load_explicit(&g_tables_ready, memory_order_acquire)) {
        tables_build();
        atomic_store_explicit(&g_tables_ready, 1, memory_order_release);
    }
    atomic_flag_clear_explicit(&g_tables_lock, memory_order_release);
}

/* ------------------------------------------------------------------ *
 * 3. Hashing / word decryption
 * ------------------------------------------------------------------ */

/* HashString(name, type). ASCII case-insensitive; '/' and '\\' hash the
 * same (they are canonicalized to '\\'), matching Storm lookups. */
static uint32_t hash_string(const char *s, uint32_t type) {
    uint32_t seed1 = 0x7FED7FEDu, seed2 = 0xEEEEEEEEu;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        uint32_t ch = *p;
        if (ch == '/')
            ch = '\\';
        else if (ch >= 'a' && ch <= 'z')
            ch -= 0x20;
        seed1 = g_crypt_table[(type << 8) + ch] ^ (seed1 + seed2);
        seed2 = ch + seed1 + seed2 + (seed2 << 5) + 3;
    }
    return seed1;
}

uint32_t d2r_mpq_hash_string(const char *name, unsigned type) {
    if (!name || type > 3)
        return 0;
    tables_init();
    return hash_string(name, type);
}

/* Decrypt a little-endian uint32 stream in place (public MPQ crypt). */
static void decrypt_words(uint32_t *buf, size_t nwords, uint32_t seed) {
    uint32_t seed2 = 0xEEEEEEEEu;
    for (size_t i = 0; i < nwords; i++) {
        seed2 += g_crypt_table[0x400 + (seed & 0xFF)];
        uint32_t value = buf[i] ^ (seed + seed2);
        seed = (((~seed) << 21) + 0x11111111) | (seed >> 11);
        seed2 = value + seed2 + (seed2 << 5) + 3;
        buf[i] = value;
    }
}

/* ------------------------------------------------------------------ *
 * 4. PKWARE DCL explode (implode decompression)
 *
 * Stream: byte 0 = compression type (0 binary, 1 ASCII), byte 1 =
 * dictionary size bits (4/5/6 -> 0x400/0x800/0x1000), then an LSB-first
 * bit stream. Each symbol starts with a flag bit consumed in BOTH
 * branches: 0 = literal (8 bits raw, or an ASCII prefix code whose
 * bits are read LSB-first), 1 = match. A match selects the length via
 * an 8-bit PEEK into the length-code table (only LenBits[code] pattern
 * bits are consumed), 0-8 extra length bits, then the distance via an
 * 8-bit PEEK into the position table plus 2 low bits (length-2 matches)
 * or the full dictionary bits. distance = ((pos << low) | low_bits) + 1.
 * The end marker is length code 15 with 0xFF extra (symbol 0x305).
 * Matches reaching before the start of the stream decode as zeros (the
 * reference decoder works over a zeroed window; Blizzard streams
 * contain such matches). Exhausted input is a decompression error; the
 * caller also validates the produced size.
 * ------------------------------------------------------------------ */

typedef struct {
    const uint8_t *p, *end;
    uint32_t buf;
    int cnt;
} dcl_bits;

static void dcl_fill(dcl_bits *b, int n) {
    while (b->cnt < n && b->p < b->end) {
        b->buf |= (uint32_t)*b->p++ << b->cnt;
        b->cnt += 8;
    }
}

/* Peek n bits; past end of input the window reads as zeros. */
static uint32_t dcl_peek(dcl_bits *b, int n) {
    dcl_fill(b, n);
    return b->buf & ((1u << n) - 1);
}

/* Consume n bits; returns -1 when the input ran out. */
static int dcl_take(dcl_bits *b, int n) {
    dcl_fill(b, n);
    if (b->cnt < n)
        return -1;
    uint32_t v = b->buf & ((1u << n) - 1);
    b->buf >>= n;
    b->cnt -= n;
    return (int)v;
}

static const uint16_t dcl_len_base[16] = {0x0000,0x0001,0x0002,0x0003,0x0004,
                                          0x0005,0x0006,0x0007,0x0008,0x000A,
                                          0x000E,0x0016,0x0026,0x0046,0x0086,
                                          0x0106};
static const uint8_t dcl_len_extra[16] = {0,0,0,0,0,0,0,0,1,2,3,4,5,6,7,8};

/* Decode into out (capacity cap); success requires an end marker. */
static int mpq_explode(const uint8_t *in, size_t in_len, uint8_t *out,
                       size_t cap, size_t *prod) {
    *prod = 0;
    if (in_len < 4)
        return D2R_MPQ_ERR_DECOMPRESS;
    unsigned ctype = in[0], dbits = in[1];
    if (ctype > 1 || dbits < 4 || dbits > 6)
        return D2R_MPQ_ERR_DECOMPRESS;

    dcl_bits bs = { in + 2, in + in_len, 0, 0 };
    size_t n = 0;
    for (;;) {
        if (dcl_peek(&bs, 1)) {
            /* match */
            if (dcl_take(&bs, 1) < 0)
                return D2R_MPQ_ERR_DECOMPRESS;
            unsigned lcode = g_dcl_len_peek[dcl_peek(&bs, 8)];
            if (dcl_take(&bs, (int)len_bits[lcode]) < 0)
                return D2R_MPQ_ERR_DECOMPRESS;
            uint32_t len = dcl_len_base[lcode];
            int extra = dcl_len_extra[lcode];
            if (extra) {
                int e = dcl_take(&bs, extra);
                if (e < 0)
                    return D2R_MPQ_ERR_DECOMPRESS;
                len += (uint32_t)e;
            }
            if (len + 0x100 == 0x305)
                break; /* end-of-stream marker */
            size_t rep = (size_t)len + 2;
            unsigned dpos = g_dcl_dist_peek[dcl_peek(&bs, 8)];
            if (dcl_take(&bs, (int)dist_bits[dpos]) < 0)
                return D2R_MPQ_ERR_DECOMPRESS;
            int lowbits = (rep == 2) ? 2 : (int)dbits;
            int low = dcl_take(&bs, lowbits);
            if (low < 0)
                return D2R_MPQ_ERR_DECOMPRESS;
            size_t dist = (((size_t)dpos << lowbits) | (size_t)low) + 1;
            for (size_t i = 0; i < rep; i++) {
                if (n >= cap)
                    return D2R_MPQ_ERR_DECOMPRESS;
                uint8_t byte = (n >= dist) ? out[n - dist] : 0;
                out[n++] = byte;
            }
        } else {
            /* literal */
            if (dcl_take(&bs, 1) < 0)
                return D2R_MPQ_ERR_DECOMPRESS;
            if (ctype == 0) {
                int b = dcl_take(&bs, 8);
                if (b < 0)
                    return D2R_MPQ_ERR_DECOMPRESS;
                if (n >= cap)
                    return D2R_MPQ_ERR_DECOMPRESS;
                out[n++] = (uint8_t)b;
            } else {
                uint16_t e = g_dcl_lit_tab[dcl_peek(&bs, 13)];
                unsigned nbits = e >> 8;
                if (nbits == 0 || nbits > 13)
                    return D2R_MPQ_ERR_DECOMPRESS;
                if (dcl_take(&bs, (int)nbits) < 0)
                    return D2R_MPQ_ERR_DECOMPRESS;
                if (n >= cap)
                    return D2R_MPQ_ERR_DECOMPRESS;
                out[n++] = (uint8_t)(e & 0xFF);
            }
        }
    }
    *prod = n;
    return D2R_MPQ_OK;
}

/* ------------------------------------------------------------------ *
 * 5. Adaptive (FGK) huffman — MPQ flavor
 * ------------------------------------------------------------------ */

#define HUFF_ITEM_COUNT 0x800   /* >= 515 initial + 512 NYT additions     */
#define HUFF_ERR        0x1FFu

typedef struct {
    uint32_t value;   /* leaf: byte, 0x100 = end, 0x101 = NYT escape     */
    uint32_t weight;
    int32_t  parent;
    int32_t  child_lo;  /* lower-weight child, -1 on leaves             */
    int32_t  prev;      /* list: next item toward higher weight         */
    int32_t  next;      /* list: next item toward lower weight          */
} hnode;

typedef struct {
    hnode    it[HUFF_ITEM_COUNT];
    uint32_t used;
    int32_t  top, bot;  /* weight-sorted list ends (top = highest)      */
    uint32_t bybyte[0x102];
} huff;

static void huff_link_below(huff *h, int32_t below_of, int32_t item) {
    /* Insert `item` directly below `below_of` in the weight list;
     * below_of == -1 means "directly under the head" (new top). */
    int32_t lower = (below_of == -1) ? h->top : h->it[below_of].next;
    h->it[item].prev = below_of;
    h->it[item].next = lower;
    if (below_of == -1) h->top = item; else h->it[below_of].next = item;
    if (lower == -1)    h->bot = item; else h->it[lower].prev = item;
}

static void huff_unlink(huff *h, int32_t item) {
    int32_t up = h->it[item].prev, lo = h->it[item].next;
    if (up == -1) h->top = lo; else h->it[up].next = lo;
    if (lo == -1) h->bot = up; else h->it[lo].prev = up;
    h->it[item].prev = h->it[item].next = -1;
}

/* insert_after_head: 1 -> top of list, 0 -> bottom of list. */
static int32_t huff_new(huff *h, uint32_t value, uint32_t weight,
                        int insert_at_top) {
    if (h->used >= HUFF_ITEM_COUNT)
        return -1;
    int32_t idx = (int32_t)h->used++;
    hnode *n = &h->it[idx];
    n->value = value;
    n->weight = weight;
    n->parent = -1;
    n->child_lo = -1;
    n->prev = n->next = -1;
    huff_link_below(h, insert_at_top ? -1 : h->bot, idx);
    return idx;
}

/* First item at or above `start` with weight >= w; -1 (= head) if none. */
static int32_t huff_find_higher(huff *h, int32_t start, uint32_t w) {
    for (int32_t p = start; p != -1; p = h->it[p].prev)
        if (h->it[p].weight >= w)
            return p;
    return -1;
}

static void huff_fixup(huff *h, int32_t item, uint32_t *maxw) {
    if (h->it[item].weight < *maxw) {
        int32_t higher = huff_find_higher(h, h->bot, h->it[item].weight);
        huff_unlink(h, item);
        huff_link_below(h, higher, item);
    } else {
        *maxw = h->it[item].weight;
    }
}

static int huff_build(huff *h, unsigned type) {
    static const uint8_t d_sparse[258] = { [0] = 0x0A, [255] = 0x02 };
    static const uint8_t d_binary[258] = {
        0x54,0x16,0x16,0x0D,0x0C,0x08,0x06,0x05,0x06,0x05,0x06,0x03,0x04,0x04,0x03,0x05,
        0x0E,0x0B,0x14,0x13,0x13,0x09,0x0B,0x06,0x05,0x04,0x03,0x02,0x03,0x02,0x02,0x02,
        0x0D,0x07,0x09,0x06,0x06,0x04,0x03,0x02,0x04,0x03,0x03,0x03,0x03,0x03,0x02,0x02,
        0x09,0x06,0x04,0x04,0x04,0x04,0x03,0x02,0x03,0x02,0x02,0x02,0x02,0x03,0x02,0x04,
        0x08,0x03,0x04,0x07,0x09,0x05,0x03,0x03,0x03,0x03,0x02,0x02,0x02,0x03,0x02,0x02,
        0x03,0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x02,0x01,0x01,0x01,0x02,0x01,0x02,0x02,
        0x06,0x0A,0x08,0x08,0x06,0x07,0x04,0x03,0x04,0x04,0x02,0x02,0x04,0x02,0x03,0x03,
        0x04,0x03,0x07,0x07,0x09,0x06,0x04,0x03,0x03,0x02,0x01,0x02,0x02,0x02,0x02,0x02,
        0x0A,0x02,0x02,0x03,0x02,0x02,0x01,0x01,0x02,0x02,0x02,0x06,0x03,0x05,0x02,0x03,
        0x02,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x03,0x01,0x01,0x01,
        0x02,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x04,0x04,0x04,0x07,0x09,0x08,0x0C,0x02,
        0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x01,0x01,0x03,
        0x04,0x01,0x02,0x04,0x05,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x01,0x01,0x01,
        0x04,0x01,0x01,0x01,0x01,0x01,0x02,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
        0x02,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x03,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
        0x02,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x02,0x01,0x01,0x02,0x02,0x02,0x06,0x4B,
    };
    static const uint8_t d_text[258] = {
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x27,0x00,0x00,0x23,0x00,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
        0xFF,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x02,0x01,0x01,0x06,0x0E,0x10,0x04,
        0x06,0x08,0x05,0x04,0x04,0x03,0x03,0x02,0x02,0x03,0x03,0x01,0x01,0x02,0x01,0x01,
        0x01,0x04,0x02,0x04,0x02,0x02,0x02,0x01,0x01,0x04,0x01,0x01,0x02,0x03,0x03,0x02,
        0x03,0x01,0x03,0x06,0x04,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x01,0x02,0x01,0x01,
        0x01,0x29,0x07,0x16,0x12,0x40,0x0A,0x0A,0x11,0x25,0x01,0x03,0x17,0x10,0x26,0x2A,
        0x10,0x01,0x23,0x23,0x2F,0x10,0x06,0x07,0x02,0x09,0x01,0x01,0x01,0x01,0x01,0x00,
    };
    static const uint8_t d_general[258] = {
        0xFF,0x0B,0x07,0x05,0x0B,0x02,0x02,0x02,0x06,0x02,0x02,0x01,0x04,0x02,0x01,0x03,
        0x09,0x01,0x01,0x01,0x03,0x04,0x01,0x01,0x02,0x01,0x01,0x01,0x02,0x01,0x01,0x01,
        0x05,0x01,0x01,0x01,0x0D,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
        0x02,0x01,0x01,0x03,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x01,0x01,0x01,0x01,
        0x0A,0x04,0x02,0x01,0x06,0x03,0x02,0x01,0x01,0x01,0x01,0x01,0x03,0x01,0x01,0x01,
        0x05,0x02,0x03,0x04,0x03,0x03,0x03,0x02,0x01,0x01,0x01,0x02,0x01,0x02,0x03,0x03,
        0x01,0x03,0x01,0x01,0x02,0x05,0x01,0x01,0x04,0x03,0x05,0x01,0x03,0x01,0x03,0x03,
        0x02,0x01,0x04,0x03,0x0A,0x06,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
        0x02,0x02,0x01,0x0A,0x02,0x05,0x01,0x01,0x02,0x07,0x02,0x17,0x01,0x05,0x01,0x01,
        0x0E,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
        0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
        0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
        0x06,0x02,0x01,0x04,0x05,0x01,0x01,0x02,0x01,0x01,0x01,0x01,0x02,0x01,0x01,0x01,
        0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
        0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x07,0x01,0x01,0x02,0x01,0x01,0x01,0x01,
        0x02,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x02,0x01,0x01,0x01,0x01,0x01,0x01,0x11,
    };
    static const uint8_t d_adpcm4[258] = {
        0xFF,0xFB,0x98,0x9A,0x84,0x85,0x63,0x64,0x3E,0x3E,0x22,0x22,0x13,0x13,0x18,0x17,
    };
    static const uint8_t d_adpcm6[258] = {
        0xFF,0xF1,0x9D,0x9E,0x9A,0x9B,0x9A,0x97,0x93,0x93,0x8C,0x8E,0x86,0x88,0x80,0x82,
        0x7C,0x7C,0x72,0x73,0x69,0x6B,0x5F,0x60,0x55,0x56,0x4A,0x4B,0x40,0x41,0x37,0x37,
        0x2F,0x2F,0x27,0x27,0x21,0x21,0x1B,0x1C,0x17,0x17,0x13,0x13,0x10,0x10,0x0D,0x0D,
        0x0B,0x0B,0x09,0x09,0x08,0x08,0x07,0x07,0x06,0x05,0x05,0x04,0x04,0x04,0x19,0x18,
    };
    static const uint8_t d_stereo3[258] = {
        [0] = 0xC3, [1] = 0xCB, [2] = 0xF5, [3] = 0x41, [4] = 0xFF, [5] = 0x7B,
        [6] = 0xF7, [7] = 0x21,
        [64+0] = 0xBF, [64+1] = 0xCC, [64+2] = 0xF2, [64+3] = 0x40, [64+4] = 0xFD,
        [64+5] = 0x7C, [64+6] = 0xF7, [64+7] = 0x22,
        [128+0] = 0x7A, [128+1] = 0x46,
    };
    static const uint8_t d_stereo4[258] = {
        0xC3,0xD9,0xEF,0x3D,0xF9,0x7C,0xE9,0x1E,0xFD,0xAB,0xF1,0x2C,0xFC,0x5B,0xFE,0x17,
        [64+0] = 0xBD, [64+1] = 0xD9, [64+2] = 0xEC, [64+3] = 0x3D, [64+4] = 0xF5,
        [64+5] = 0x7D, [64+6] = 0xE8, [64+7] = 0x1D, [64+8] = 0xFB, [64+9] = 0xAE,
        [64+10] = 0xF0, [64+11] = 0x2C, [64+12] = 0xFB, [64+13] = 0x5C, [64+14] = 0xFF,
        [64+15] = 0x18,
        [128+0] = 0x70, [128+1] = 0x6C,
    };
    static const uint8_t d_stereo5[258] = {
        0xBA,0xC5,0xDA,0x33,0xE3,0x6D,0xD8,0x18,0xE5,0x94,0xDA,0x23,0xDF,0x4A,0xD1,0x10,
        0xEE,0xAF,0xE4,0x2C,0xEA,0x5A,0xDE,0x15,0xF4,0x87,0xE9,0x21,0xF6,0x43,0xFC,0x12,
        [64+0] = 0xB0, [64+1] = 0xC7, [64+2] = 0xD8, [64+3] = 0x33, [64+4] = 0xE3,
        [64+5] = 0x6B, [64+6] = 0xD6, [64+7] = 0x18, [64+8] = 0xE7, [64+9] = 0x95,
        [64+10] = 0xD8, [64+11] = 0x23, [64+12] = 0xDB, [64+13] = 0x49, [64+14] = 0xD0,
        [64+15] = 0x11,
        [64+16] = 0xE9, [64+17] = 0xB2, [64+18] = 0xE2, [64+19] = 0x2B, [64+20] = 0xE8,
        [64+21] = 0x5C, [64+22] = 0xDD, [64+23] = 0x15, [64+24] = 0xF1, [64+25] = 0x87,
        [64+26] = 0xE7, [64+27] = 0x20, [64+28] = 0xF7, [64+29] = 0x44, [64+30] = 0xFF,
        [64+31] = 0x13,
        [128+0] = 0x5F, [128+1] = 0x9E,
    };

    static const uint8_t *const dist_tbl[9] = {
        d_sparse, d_binary, d_text, d_general, d_adpcm4, d_adpcm6,
        d_stereo3, d_stereo4, d_stereo5
    };

    type &= 0x0F;
    if (type >= 9)
        return 0;

    memset(h, 0, sizeof *h);
    h->top = h->bot = -1;

    const uint8_t *dd = dist_tbl[type];
    uint32_t maxw = 0;
    for (unsigned i = 0; i < 0x100; i++) {
        if (dd[i] != 0) {
            int32_t it = huff_new(h, i, dd[i], 1);
            if (it < 0)
                return 0;
            h->bybyte[i] = (uint32_t)it + 1; /* +1 so 0 means "absent" */
            huff_fixup(h, it, &maxw);
        }
    }
    int32_t end_item = huff_new(h, 0x100, 1, 0);
    int32_t nyt_item = huff_new(h, 0x101, 1, 0);
    if (end_item < 0 || nyt_item < 0)
        return 0;
    h->bybyte[0x100] = (uint32_t)end_item + 1;
    h->bybyte[0x101] = (uint32_t)nyt_item + 1;

    /* Merge the two lowest-weight items repeatedly until one root is
     * left. The parent is inserted into the weight list like any item. */
    int32_t lo = h->bot;
    while (lo != -1) {
        int32_t hi = h->it[lo].prev;
        if (hi == -1)
            break;
        int32_t par = huff_new(h, 0, h->it[hi].weight + h->it[lo].weight, 1);
        if (par < 0)
            return 0;
        h->it[lo].parent = par;
        h->it[hi].parent = par;
        h->it[par].child_lo = lo;
        huff_fixup(h, par, &maxw);
        lo = h->it[hi].prev;
    }
    return 1;
}

static void huff_inc_weights(huff *h, int32_t item) {
    for (; item != -1; item = h->it[item].parent) {
        h->it[item].weight++;
        int32_t higher = huff_find_higher(h, h->it[item].prev,
                                          h->it[item].weight);
        int32_t chi = (higher == -1) ? h->top : h->it[higher].next;
        if (chi != item && chi != -1) {
            /* Swap item and chi in the list, then exchange their parents
             * so the tree keeps the FGK sibling property. */
            int32_t cl = (h->it[chi].parent == -1)
                             ? -1
                             : h->it[h->it[chi].parent].child_lo;
            huff_unlink(h, chi);
            huff_link_below(h, item, chi);
            huff_unlink(h, item);
            huff_link_below(h, higher, item);
            int32_t pp = h->it[item].parent;
            if (pp != -1 && h->it[pp].child_lo == item)
                h->it[pp].child_lo = chi;
            if (cl == chi && h->it[chi].parent != -1)
                h->it[h->it[chi].parent].child_lo = item;
            int32_t p1 = h->it[item].parent;
            h->it[item].parent = h->it[chi].parent;
            h->it[chi].parent = p1;
        }
    }
}

static int huff_insert_branch(huff *h, uint32_t v1, uint32_t v2) {
    int32_t last = h->bot;
    if (last == -1)
        return 0;
    /* The root gets two new children: v1 (inherits the root's weight —
     * by format convention this value is the root's payload, normally 0)
     * and v2, the newly seen byte. */
    int32_t chi = huff_new(h, v1, h->it[last].weight, 0);
    if (chi < 0)
        return 0;
    h->it[chi].parent = last;
    if (v1 < 0x102)
        h->bybyte[v1] = (uint32_t)chi + 1;
    int32_t clo = huff_new(h, v2, 0, 0);
    if (clo < 0)
        return 0;
    h->it[clo].parent = last;
    if (v2 < 0x102)
        h->bybyte[v2] = (uint32_t)clo + 1;
    h->it[last].child_lo = clo;
    huff_inc_weights(h, clo);
    return 1;
}

static uint32_t huff_decode_one(huff *h, dcl_bits *is) {
    if (h->top == -1)
        return HUFF_ERR;
    int32_t p = h->top;
    while (h->it[p].child_lo != -1) {
        if (is->cnt == 0) {
            dcl_fill(is, 1);
            if (is->cnt == 0)
                return HUFF_ERR;
        }
        uint32_t bit = is->buf & 1;
        is->buf >>= 1;
        is->cnt--;
        int32_t nx = bit ? h->it[h->it[p].child_lo].prev
                         : h->it[p].child_lo;
        if (nx == -1)
            return HUFF_ERR;
        p = nx;
    }
    return h->it[p].value;
}

/* Decompress a huffman stage into out (capacity cap). */
static int mpq_huffman_decompress(uint8_t *out, size_t cap, const uint8_t *in,
                                  size_t in_len, size_t *prod) {
    *prod = 0;
    if (cap == 0 || in_len == 0)
        return D2R_MPQ_ERR_DECOMPRESS;

    dcl_bits bs = { in, in + in_len, 0, 0 };
    uint32_t type;
    if (bs.cnt == 0) {
        dcl_fill(&bs, 8);
        if (bs.cnt < 8)
            return D2R_MPQ_ERR_DECOMPRESS;
    }
    type = bs.buf & 0xFF;
    bs.buf >>= 8;
    bs.cnt -= 8;

    huff *h = malloc(sizeof *h);
    if (!h)
        return D2R_MPQ_ERR_NOMEM;
    int rc = D2R_MPQ_ERR_DECOMPRESS;
    if (!huff_build(h, type))
        goto out;

    int sparse = ((type & 0x0F) == 0);
    size_t n = 0;
    for (;;) {
        uint32_t v = huff_decode_one(h, &bs);
        if (v == HUFF_ERR)
            goto out;
        if (v == 0x100)
            break;
        if (v == 0x101) {
            /* NYT escape: the next 8 bits are the literal byte. */
            if (bs.cnt < 8) {
                dcl_fill(&bs, 8);
                if (bs.cnt < 8)
                    goto out;
            }
            v = bs.buf & 0xFF;
            bs.buf >>= 8;
            bs.cnt -= 8;
            if (h->bybyte[v] != 0)
                goto out;
            if (!huff_insert_branch(h, h->it[h->bot].value, v))
                goto out;
            if (!sparse)
                huff_inc_weights(h, (int32_t)(h->bybyte[v] - 1));
        }
        if (n >= cap)
            goto out;
        out[n++] = (uint8_t)v;
        if (sparse)
            huff_inc_weights(h, (int32_t)(h->bybyte[v] - 1));
    }
    *prod = n;
    rc = (n > 0) ? D2R_MPQ_OK : D2R_MPQ_ERR_DECOMPRESS;
out:
    free(h);
    return rc;
}

/* ------------------------------------------------------------------ *
 * 6. MPQ IMA-ADPCM (mono: 1 channel, stereo: 2 channels)
 *
 * Stream: byte 0 = 0 (unused), byte 1 = bit shift (compression level-1),
 * then one 16-bit LE initial sample per channel, then a byte stream.
 * 0x80 lowers the step index and repeats the predicted sample; 0x81
 * raises it by 8 and keeps the current channel; anything else decodes
 * one sample. There is no terminator — the stream just ends.
 * ------------------------------------------------------------------ */

#define ADPCM_INIT_STEP 0x2C

static const int32_t adpcm_next_step[32] = {
    -1,0,-1,4,-1,2,-1,6,-1,1,-1,5,-1,3,-1,7,
    -1,1,-1,5,-1,3,-1,7,-1,2,-1,4,-1,6,-1,8,
};

static const int32_t adpcm_step_size[89] = {
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,
    50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,
    337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,
    1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,
    7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,
    24623,27086,29794,32767,
};

static int mpq_adpcm_decompress(uint8_t *out, size_t cap, const uint8_t *in,
                                size_t in_len, int channels, size_t *prod) {
    *prod = 0;
    if (in_len < 2 || (channels != 1 && channels != 2))
        return D2R_MPQ_ERR_DECOMPRESS;
    unsigned shift = in[1];
    if (shift > 15)
        return D2R_MPQ_ERR_DECOMPRESS;

    int32_t pred[2] = { 0, 0 };
    int32_t step[2] = { ADPCM_INIT_STEP, ADPCM_INIT_STEP };
    size_t ip = 2, n = 0;

    for (int c = 0; c < channels; c++) {
        if (ip + 2 > in_len || n + 2 > cap)
            return D2R_MPQ_ERR_DECOMPRESS;
        pred[c] = (int16_t)(in[ip] | (in[ip + 1] << 8));
        out[n++] = in[ip];
        out[n++] = in[ip + 1];
        ip += 2;
    }

    {
        int cur = channels - 1;
        while (ip < in_len) {
            unsigned enc = in[ip++];
            cur = (cur + 1) % channels;
            if (enc == 0x80) {
                if (step[cur] != 0)
                    step[cur]--;
                if (n + 2 > cap)
                    return D2R_MPQ_ERR_DECOMPRESS;
                out[n++] = (uint8_t)(pred[cur] & 0xFF);
                out[n++] = (uint8_t)((pred[cur] >> 8) & 0xFF);
            } else if (enc == 0x81) {
                step[cur] += 8;
                if (step[cur] > 0x58)
                    step[cur] = 0x58;
                cur = (cur + 1) % channels; /* keep this channel next */
            } else {
                int32_t ss = adpcm_step_size[step[cur]];
                int32_t diff = ss >> (int)shift;
                if (enc & 0x01) diff += ss >> 0;
                if (enc & 0x02) diff += ss >> 1;
                if (enc & 0x04) diff += ss >> 2;
                if (enc & 0x08) diff += ss >> 3;
                if (enc & 0x10) diff += ss >> 4;
                if (enc & 0x20) diff += ss >> 5;
                int32_t s = pred[cur];
                if (enc & 0x40) {
                    s -= diff;
                    if (s < -32768)
                        s = -32768;
                } else {
                    s += diff;
                    if (s > 32767)
                        s = 32767;
                }
                pred[cur] = s;
                if (n + 2 > cap)
                    return D2R_MPQ_ERR_DECOMPRESS;
                out[n++] = (uint8_t)(s & 0xFF);
                out[n++] = (uint8_t)((s >> 8) & 0xFF);
                int ns = step[cur] + adpcm_next_step[enc & 0x1F];
                step[cur] = (ns < 0) ? 0 : ((ns > 88) ? 88 : ns);
            }
        }
    }
    *prod = n;
    return (n > 0) ? D2R_MPQ_OK : D2R_MPQ_ERR_DECOMPRESS;
}

/* ------------------------------------------------------------------ *
 * 7. zlib / bzip2 stages + masked decompression chain
 * ------------------------------------------------------------------ */

static int zlib_stage(uint8_t *out, size_t cap, const uint8_t *in,
                      size_t in_len, size_t *prod) {
    *prod = 0;
    if (in_len < 1 || in_len > 0xFFFFFFFFu || cap > 0xFFFFFFFFu)
        return D2R_MPQ_ERR_DECOMPRESS;

    z_stream z;
    memset(&z, 0, sizeof z);
    /* Games store a standard zlib stream; fall back to raw deflate for
     * writers that stripped the wrapper. */
    int wb = -15;
    if (in_len >= 2 && (in[0] & 0x0F) == 8 &&
        ((((unsigned)in[0] << 8) | in[1]) % 31) == 0)
        wb = 15;
    if (inflateInit2(&z, wb) != Z_OK)
        return D2R_MPQ_ERR_DECOMPRESS;

    z.next_in = (Bytef *)(size_t)in; /* zlib never writes through next_in */
    z.avail_in = (uInt)in_len;
    z.next_out = out;
    z.avail_out = (uInt)cap;
    int ret;
    do {
        ret = inflate(&z, Z_FINISH);
    } while (ret == Z_OK && z.avail_in > 0 && z.avail_out > 0);
    *prod = z.total_out;
    inflateEnd(&z);

    if (ret != Z_STREAM_END)
        return D2R_MPQ_ERR_DECOMPRESS;
    if (*prod == 0)
        return D2R_MPQ_ERR_DECOMPRESS;
    return D2R_MPQ_OK;
}

static int bz2_stage(uint8_t *out, size_t cap, const uint8_t *in,
                     size_t in_len, size_t *prod) {
    *prod = 0;
    if (in_len < 1 || in_len > 0xFFFFFFFFu || cap > 0xFFFFFFFFu)
        return D2R_MPQ_ERR_DECOMPRESS;

    bz_stream z;
    memset(&z, 0, sizeof z);
    if (BZ2_bzDecompressInit(&z, 0, 0) != BZ_OK)
        return D2R_MPQ_ERR_DECOMPRESS;
    z.next_in = (char *)(size_t)in;
    z.avail_in = (unsigned)in_len;
    z.next_out = (char *)out;
    z.avail_out = (unsigned)cap;
    int ret;
    do {
        ret = BZ2_bzDecompress(&z);
    } while (ret == BZ_OK && z.avail_in > 0 && z.avail_out > 0);
    *prod = ((size_t)z.total_out_hi32 << 32) | z.total_out_lo32;
    BZ2_bzDecompressEnd(&z);

    if (ret != BZ_STREAM_END)
        return D2R_MPQ_ERR_DECOMPRESS;
    if (*prod == 0)
        return D2R_MPQ_ERR_DECOMPRESS;
    return D2R_MPQ_OK;
}

/* Apply a COMPRESS-mask payload (mask byte + body) to out. Supported
 * methods are applied in Storm's fixed order; anything else (sparse,
 * LZMA, unknown bits) is UNSUPPORTED. Every stage is capped at `want`
 * bytes, exactly like Storm's buffer-limited stages. */
static int chain_decompress(d2r_mpq_archive *a, uint8_t *out, size_t want,
                            const uint8_t *in, size_t in_len, size_t *prod);

/* ------------------------------------------------------------------ *
 * 8. Archive object
 * ------------------------------------------------------------------ */

struct d2r_mpq_archive {
    char *path;
    uint8_t *map;
    uint64_t map_len;
    int mmapped;

    uint64_t header_off;      /* absolute file offset of the MPQ header  */
    uint32_t format_version;  /* raw header field: 0 = v1, 1 = v2        */
    uint64_t sector_size;

    uint64_t hash_count, block_count;
    uint32_t *hash;           /* hash_count * 4 decrypted words          */
    uint64_t *blk_off;        /* block offset, relative to header        */
    uint32_t *blk_csize, *blk_fsize, *blk_flags;

    _Atomic uint64_t st_files, st_bytes, st_stored, st_zlib, st_bzip2,
        st_pkware, st_huff, st_adpcm_mono, st_adpcm_stereo;
};

static int header_plausible(const uint8_t *d, uint64_t len, uint64_t off) {
    if (off > len || len - off < 0x20)
        return 0;
    if (memcmp(d + off, "MPQ\x1a", 4) != 0)
        return 0;
    uint32_t hsize = rd32(d + off + 0x04);
    uint32_t ver = rd16(d + off + 0x0C);
    uint32_t hcnt = rd32(d + off + 0x18);
    uint32_t bcnt = rd32(d + off + 0x1C);
    if ((ver == 0 && hsize != 0x20) || (ver == 1 && hsize != 0x2C) ||
        hsize > len - off)
        return 0;
    if (ver > 1)
        return 0;
    if (hcnt == 0 || hcnt > D2R_MPQ_MAX_TABLE_ENTRIES)
        return 0;
    if (bcnt > D2R_MPQ_MAX_TABLE_ENTRIES)
        return 0;
    return 1;
}

static int find_header(const uint8_t *d, uint64_t len, uint64_t *out_off) {
    /* v3+ user-data header ("MPQ\x1b") points at the real header. */
    int saw_later_version = 0;
    if (len >= 0x10 && memcmp(d, "MPQ\x1b", 4) == 0) {
        uint64_t off = rd32(d + 0x08);
        if (header_plausible(d, len, off)) {
            *out_off = off;
            return D2R_MPQ_OK;
        }
    }
    /* Offset 0, then every 0x200 multiple (archives embedded in PE
     * files, installer tomes, ...). */
    for (uint64_t off = 0; off <= len && len - off >= 0x20; off += 0x200) {
        if (header_plausible(d, len, off)) {
            *out_off = off;
            return D2R_MPQ_OK;
        }
        if (off + 4 <= len && memcmp(d + off, "MPQ\x1a", 4) == 0 &&
            rd16(d + off + 0x0C) >= 2)
            saw_later_version = 1;
    }
    return saw_later_version ? D2R_MPQ_ERR_UNSUPPORTED : D2R_MPQ_ERR_NO_HEADER;
}

static int map_file(const char *path, uint8_t **out, uint64_t *len,
                    int *mmapped) {
    *out = NULL;
    *len = 0;
    *mmapped = 0;
#if defined(D2R_MPQ_HAVE_MMAP)
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return D2R_MPQ_ERR_IO;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0 ||
        (uint64_t)st.st_size > SIZE_MAX) {
        close(fd);
        return D2R_MPQ_ERR_IO;
    }
    size_t sz = (size_t)st.st_size;
    void *m = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (m != MAP_FAILED) {
        *out = (uint8_t *)m;
        *len = (uint64_t)sz;
        *mmapped = 1;
        return D2R_MPQ_OK;
    }
    /* mmap failed (unusual fs?) — fall through to a plain read. */
#endif
    FILE *f = fopen(path, "rb");
    if (!f)
        return D2R_MPQ_ERR_IO;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return D2R_MPQ_ERR_IO;
    }
    long fsz = ftell(f);
    if (fsz <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return D2R_MPQ_ERR_IO;
    }
    uint8_t *buf = malloc((size_t)fsz);
    if (!buf) {
        fclose(f);
        return D2R_MPQ_ERR_NOMEM;
    }
    if (fread(buf, 1, (size_t)fsz, f) != (size_t)fsz) {
        free(buf);
        fclose(f);
        return D2R_MPQ_ERR_IO;
    }
    fclose(f);
    *out = buf;
    *len = (uint64_t)fsz;
    return D2R_MPQ_OK;
}

static int load_tables(d2r_mpq_archive *a) {
    const uint8_t *d = a->map + a->header_off;

    uint32_t hsize = rd32(d + 0x04);
    a->format_version = rd16(d + 0x0C);
    uint32_t shift = rd16(d + 0x0E);
    if (shift > D2R_MPQ_MAX_BLOCK_SHIFT)
        return D2R_MPQ_ERR_BAD_HEADER;
    a->sector_size = 512uLL << shift;

    uint64_t hash_pos = rd32(d + 0x10);
    uint64_t block_pos = rd32(d + 0x14);
    a->hash_count = rd32(d + 0x18);
    a->block_count = rd32(d + 0x1C);

    uint64_t hi_block_pos = 0;
    if (a->format_version >= 1 && hsize >= 0x2C) {
        hi_block_pos = rd64(d + 0x20);
        hash_pos |= (uint64_t)rd16(d + 0x28) << 32;
        block_pos |= (uint64_t)rd16(d + 0x2A) << 32;
    }

    if (a->hash_count == 0 || a->hash_count > D2R_MPQ_MAX_TABLE_ENTRIES ||
        (a->hash_count & (a->hash_count - 1)) != 0)
        return D2R_MPQ_ERR_BAD_HEADER;
    if (a->block_count > D2R_MPQ_MAX_TABLE_ENTRIES)
        return D2R_MPQ_ERR_BAD_HEADER;

    /* Range-check both tables against the mapped file BEFORE any
     * allocation (all arithmetic in 64-bit, overflow-free). */
    uint64_t hash_bytes = a->hash_count * 16;
    uint64_t block_bytes = a->block_count * 16;
    if (hash_pos > a->map_len || hash_bytes > a->map_len - hash_pos)
        return D2R_MPQ_ERR_TRUNCATED;
    if (block_pos > a->map_len || block_bytes > a->map_len - block_pos)
        return D2R_MPQ_ERR_TRUNCATED;
    if (a->header_off > a->map_len - hash_pos - hash_bytes)
        return D2R_MPQ_ERR_TRUNCATED;
    if (a->header_off > a->map_len - block_pos - block_bytes)
        return D2R_MPQ_ERR_TRUNCATED;

    /* Hash table: 4 words per entry, encrypted with "(hash table)". */
    a->hash = malloc((size_t)hash_bytes);
    uint64_t nwords = a->block_count * 4;
    uint32_t *block_words = malloc((size_t)(nwords ? nwords * 4 : 1));
    if (!a->hash || !block_words) {
        free(block_words);
        return D2R_MPQ_ERR_NOMEM;
    }
    memcpy(a->hash, a->map + a->header_off + hash_pos, (size_t)hash_bytes);
    decrypt_words(a->hash, (size_t)(a->hash_count * 4),
                  hash_string("(hash table)", 3));

    memcpy(block_words, a->map + a->header_off + block_pos,
           (size_t)block_bytes);
    decrypt_words(block_words, (size_t)nwords,
                  hash_string("(block table)", 3));

    /* Sanity: after decryption, entries must be empty/deleted/valid.
     * A wrong key produces garbage that fails this overwhelmingly. */
    uint64_t sane = 0;
    for (uint64_t i = 0; i < a->hash_count; i++) {
        uint32_t bidx = a->hash[i * 4 + 3];
        if (bidx == 0xFFFFFFFFu || bidx == 0xFFFFFFFEu ||
            bidx < a->block_count)
            sane++;
    }
    int rc = D2R_MPQ_OK;
    if (sane * 10 < a->hash_count * 9) {
        rc = D2R_MPQ_ERR_BAD_TABLE;
        goto out;
    }

    a->blk_off = malloc((size_t)(a->block_count ? a->block_count : 1) *
                        sizeof(uint64_t));
    a->blk_csize = malloc((size_t)(a->block_count ? a->block_count : 1) *
                          sizeof(uint32_t));
    a->blk_fsize = malloc((size_t)(a->block_count ? a->block_count : 1) *
                          sizeof(uint32_t));
    a->blk_flags = malloc((size_t)(a->block_count ? a->block_count : 1) *
                          sizeof(uint32_t));
    if (!a->blk_off || !a->blk_csize || !a->blk_fsize || !a->blk_flags) {
        rc = D2R_MPQ_ERR_NOMEM;
        goto out;
    }

    for (uint64_t i = 0; i < a->block_count; i++) {
        a->blk_off[i] = block_words[i * 4 + 0];
        a->blk_csize[i] = block_words[i * 4 + 1];
        a->blk_fsize[i] = block_words[i * 4 + 2];
        a->blk_flags[i] = block_words[i * 4 + 3];
    }

    /* v2+ hi block table: one plain u16 per block, extends offsets. */
    if (a->format_version >= 1 && hi_block_pos != 0 && a->block_count) {
        uint64_t hi_bytes = a->block_count * 2;
        if (hi_block_pos > a->map_len ||
            hi_bytes > a->map_len - hi_block_pos ||
            a->header_off > a->map_len - hi_block_pos - hi_bytes) {
            rc = D2R_MPQ_ERR_TRUNCATED;
            goto out;
        }
        const uint8_t *hi = a->map + a->header_off + hi_block_pos;
        for (uint64_t i = 0; i < a->block_count; i++)
            a->blk_off[i] |= (uint64_t)rd16(hi + i * 2) << 32;
    }

out:
    free(block_words);
    return rc;
}

int d2r_mpq_open(d2r_mpq_archive **out, const char *path) {
    if (!out || !path)
        return D2R_MPQ_ERR_ARG;
    *out = NULL;
    tables_init();

    d2r_mpq_archive *a = calloc(1, sizeof *a);
    if (!a)
        return D2R_MPQ_ERR_NOMEM;
    a->path = strdup(path);
    if (!a->path) {
        free(a);
        return D2R_MPQ_ERR_NOMEM;
    }

    int rc = map_file(path, &a->map, &a->map_len, &a->mmapped);
    if (rc != D2R_MPQ_OK)
        goto fail;

    rc = find_header(a->map, a->map_len, &a->header_off);
    if (rc != D2R_MPQ_OK)
        goto fail;

    rc = load_tables(a);
    if (rc != D2R_MPQ_OK)
        goto fail;

    *out = a;
    return D2R_MPQ_OK;

fail:
    d2r_mpq_close(a);
    return rc;
}

void d2r_mpq_close(d2r_mpq_archive *a) {
    if (!a)
        return;
#if defined(D2R_MPQ_HAVE_MMAP)
    if (a->mmapped && a->map)
        munmap(a->map, (size_t)a->map_len);
#endif
    if (a->map && !a->mmapped)
        free(a->map);
    free(a->hash);
    free(a->blk_off);
    free(a->blk_csize);
    free(a->blk_fsize);
    free(a->blk_flags);
    free(a->path);
    free(a);
}

int d2r_mpq_get_info(const d2r_mpq_archive *a, d2r_mpq_info *out) {
    if (!a || !out)
        return D2R_MPQ_ERR_ARG;
    out->format_version = a->format_version;
    out->header_offset = a->header_off;
    out->sector_size = a->sector_size;
    out->hash_entries = a->hash_count;
    out->block_entries = a->block_count;
    uint64_t files = 0;
    for (uint64_t i = 0; i < a->block_count; i++)
        if ((a->blk_flags[i] & D2R_MPQ_FLAG_EXISTS) &&
            !(a->blk_flags[i] & D2R_MPQ_FLAG_DELETE))
            files++;
    out->file_count = files;
    return D2R_MPQ_OK;
}

/* ------------------------------------------------------------------ *
 * 9. Lookup, keys, sector decoding
 * ------------------------------------------------------------------ */

static int find_block(const d2r_mpq_archive *a, const char *name,
                      uint32_t *idx_out) {
    if (a->hash_count == 0)
        return D2R_MPQ_ERR_NOT_FOUND;
    uint32_t h0 = hash_string(name, 0);
    uint32_t h1 = hash_string(name, 1);
    uint32_t h2 = hash_string(name, 2);
    uint64_t mask = a->hash_count - 1;
    uint64_t i = h0 & mask;
    for (uint64_t probes = 0; probes < a->hash_count; probes++) {
        const uint32_t *e = &a->hash[i * 4];
        uint32_t bidx = e[3];
        if (bidx == 0xFFFFFFFFu)
            return D2R_MPQ_ERR_NOT_FOUND; /* empty slot ends the probe */
        if (bidx != 0xFFFFFFFEu && e[0] == h1 && e[1] == h2) {
            if (bidx >= a->block_count)
                return D2R_MPQ_ERR_NOT_FOUND;
            *idx_out = bidx;
            return D2R_MPQ_OK;
        }
        i = (i + 1) & mask; /* deleted slots fall through */
    }
    return D2R_MPQ_ERR_NOT_FOUND;
}

/* HashString(basename, 3); KEY_ADJUSTED: (key + block_offset) ^ fsize. */
static uint32_t file_key(const d2r_mpq_archive *a, uint32_t idx,
                         const char *name) {
    const char *base = name;
    for (const char *p = name; *p; p++)
        if (*p == '/' || *p == '\\')
            base = p + 1;
    uint32_t key = hash_string(base, 3);
    if (a->blk_flags[idx] & D2R_MPQ_FLAG_KEY_ADJUSTED)
        key = (key + (uint32_t)a->blk_off[idx]) ^ a->blk_fsize[idx];
    return key;
}

/* Copy into scratch and decrypt complete words. Partial final words stay
 * plain; the returned buffer is owned by the caller. */
static uint8_t *decrypt_copy(const uint8_t *data, size_t len, uint32_t key) {
    size_t words = len / 4;
    uint8_t *buf = malloc(len ? len : 1);
    if (!buf)
        return NULL;
    memcpy(buf, data, len);
    decrypt_words((uint32_t *)buf, words, key);
    return buf;
}

/* Decode one whole unit (single-unit file or fallback sector): stored,
 * IMPLODE (whole-file DCL) or COMPRESS mask. Oversized input means
 * stored data with crypt padding — truncate, exactly like Storm. */
static int decode_unit(d2r_mpq_archive *a, const uint8_t *in, size_t in_len,
                       uint8_t *out, size_t want, uint32_t flags) {
    size_t prod = 0;
    int rc;
    if (in_len >= want) {
        memcpy(out, in, want);
        atomic_fetch_add_explicit(&a->st_stored, 1, memory_order_relaxed);
        return D2R_MPQ_OK;
    }
    if (flags & D2R_MPQ_FLAG_IMPLODE) {
        rc = mpq_explode(in, in_len, out, want, &prod);
        atomic_fetch_add_explicit(&a->st_pkware, 1, memory_order_relaxed);
    } else if (flags & D2R_MPQ_FLAG_COMPRESS)
        rc = chain_decompress(a, out, want, in, in_len, &prod);
    else
        return D2R_MPQ_ERR_DECOMPRESS; /* shorter than fsize, no codec */
    if (rc != D2R_MPQ_OK)
        return rc;
    if (prod != want)
        return D2R_MPQ_ERR_DECOMPRESS;
    return D2R_MPQ_OK;
}

static int read_single_unit(d2r_mpq_archive *a, uint32_t idx,
                            const char *name, uint8_t *out) {
    uint32_t flags = a->blk_flags[idx];
    uint32_t fsize = a->blk_fsize[idx], csize = a->blk_csize[idx];
    const uint8_t *data = a->map + a->header_off + a->blk_off[idx];
    const uint8_t *raw = data;
    uint8_t *scratch = NULL;
    if ((flags & D2R_MPQ_FLAG_ENCRYPTED) && fsize > 3) {
        scratch = decrypt_copy(data, csize, file_key(a, idx, name));
        if (!scratch)
            return D2R_MPQ_ERR_NOMEM;
        raw = scratch;
    }
    int rc = decode_unit(a, raw, csize, out, fsize, flags);
    free(scratch);
    return rc;
}

/* Read a sectored file. Plain stored files (no COMPRESS / IMPLODE /
 * SECTOR_CRC flag) have no sector offset table: the sectors sit back to
 * back. Otherwise the file starts with (nsect+1) uint32 offsets (plus a
 * CRC table when flagged), encrypted with key-1 when the file is
 * encrypted; sector i's payload is encrypted with key+i. Special tiny
 * files ("(signature)", "(attributes)") may store the table in the
 * clear, and a single-sector oddball falls back to single-unit
 * decoding. */
static int read_sectored(d2r_mpq_archive *a, uint32_t idx, const char *name,
                         uint8_t *out) {
    uint32_t flags = a->blk_flags[idx];
    uint32_t fsize = a->blk_fsize[idx], csize = a->blk_csize[idx];
    const uint8_t *data = a->map + a->header_off + a->blk_off[idx];
    uint32_t key = file_key(a, idx, name);
    uint64_t sect = a->sector_size;
    uint64_t nsect = ((uint64_t)fsize + sect - 1) / sect;
    int encrypted = (flags & D2R_MPQ_FLAG_ENCRYPTED) && fsize > 3;
    int data_encrypted = encrypted;
    int has_table = (flags & (D2R_MPQ_FLAG_COMPRESS | D2R_MPQ_FLAG_IMPLODE |
                              D2R_MPQ_FLAG_SECTOR_CRC)) != 0;
    int rc = D2R_MPQ_OK;
    uint32_t *offs = NULL;
    uint8_t *scratch = NULL;

    if (!has_table) {
        if (csize < fsize)
            return D2R_MPQ_ERR_TRUNCATED;
    } else {
        uint64_t table_entries = nsect + 1 +
            ((flags & D2R_MPQ_FLAG_SECTOR_CRC) != 0);
        uint64_t table_bytes = table_entries * 4;
        /* offs[0] doubles as the table-size marker and sector 0's start.
         * Three layouts are documented/seen in the wild: the CRC-free
         * marker == (nsect+1)*4 (tools/mpq.py), a CRC-inclusive marker
         * == +nsect*4 with the (unverified) CRC table between the
         * offsets and sector 0 (StormLib docs), and writers that add one
         * more entry delimiting the trailing CRC payload. Accept all;
         * sector k always spans offs[k]..offs[k+1]. */
        uint64_t base = (nsect + 1) * 4;
        if (table_bytes > csize)
            return D2R_MPQ_ERR_TRUNCATED;
        offs = malloc((size_t)table_bytes);
        if (!offs)
            return D2R_MPQ_ERR_NOMEM;
        memcpy(offs, data, (size_t)table_bytes);
        if (encrypted)
            decrypt_words(offs, (size_t)table_entries, key - 1);
        int marker_ok = offs[0] == base || offs[0] == base + nsect * 4 ||
                        offs[0] == table_bytes;
        if (!marker_ok) {
            memcpy(offs, data, (size_t)table_bytes); /* stored in the clear */
            data_encrypted = 0;
            marker_ok = offs[0] == base || offs[0] == base + nsect * 4 ||
                        offs[0] == table_bytes;
            if (!marker_ok) {
                free(offs);
                /* CRC-flagged files never take the single-unit fallback:
                 * a bad marker there means real corruption, and returning
                 * the raw table+CRC bytes as file data would be worse. */
                if (nsect == 1 && !(flags & D2R_MPQ_FLAG_SECTOR_CRC))
                    return read_single_unit(a, idx, name, out);
                return D2R_MPQ_ERR_DECOMPRESS; /* wrong key / corrupt */
            }
        }
        for (uint64_t i = 0; i < table_entries; i++)
            if (offs[i] > csize ||
                (i + 1 < table_entries && offs[i + 1] < offs[i])) {
                free(offs);
                return D2R_MPQ_ERR_DECOMPRESS;
            }
    }

    for (uint64_t i = 0; i < nsect; i++) {
        uint64_t want = sect;
        if (want > fsize - i * sect)
            want = fsize - i * sect;
        const uint8_t *chunk;
        size_t clen;
        if (has_table) {
            chunk = data + offs[i];
            clen = (size_t)(offs[i + 1] - offs[i]);
        } else {
            chunk = data + i * sect; /* stored: contiguous sectors */
            clen = (size_t)want;
        }
        if (data_encrypted) {
            free(scratch);
            scratch = decrypt_copy(chunk, clen, key + (uint32_t)i);
            if (!scratch) {
                rc = D2R_MPQ_ERR_NOMEM;
                goto out;
            }
            chunk = scratch;
        }
        if ((size_t)want <= clen) {
            memcpy(out + (size_t)(i * sect), chunk, (size_t)want);
            atomic_fetch_add_explicit(&a->st_stored, 1,
                                      memory_order_relaxed);
        } else {
            rc = decode_unit(a, chunk, clen, out + (size_t)(i * sect),
                             (size_t)want, flags);
            if (rc != D2R_MPQ_OK)
                goto out;
        }
    }
out:
    free(scratch);
    free(offs);
    return rc;
}

static int read_block(d2r_mpq_archive *a, uint32_t idx, const char *name,
                      uint8_t **data_out, uint64_t *size_out) {
    uint32_t flags = a->blk_flags[idx];
    if (flags & D2R_MPQ_FLAG_PATCH)
        return D2R_MPQ_ERR_UNSUPPORTED;
    if (!(flags & D2R_MPQ_FLAG_EXISTS) || (flags & D2R_MPQ_FLAG_DELETE))
        return D2R_MPQ_ERR_NOT_FOUND;

    uint32_t fsize = a->blk_fsize[idx], csize = a->blk_csize[idx];
    if ((uint64_t)fsize + 1 > SIZE_MAX)
        return D2R_MPQ_ERR_NOMEM;
    uint64_t abs = a->header_off + a->blk_off[idx];
    if (fsize && (csize == 0 || abs > a->map_len ||
                  csize > a->map_len - abs))
        return D2R_MPQ_ERR_TRUNCATED;
    uint8_t *buf = malloc((size_t)fsize + 1);
    if (!buf)
        return D2R_MPQ_ERR_NOMEM;
    buf[fsize] = 0;

    if (fsize == 0) {
        *data_out = buf;
        *size_out = fsize;
        return D2R_MPQ_OK;
    }

    int rc = (flags & D2R_MPQ_FLAG_SINGLE_UNIT)
                 ? read_single_unit(a, idx, name, buf)
                 : read_sectored(a, idx, name, buf);
    if (rc != D2R_MPQ_OK) {
        free(buf);
        return rc;
    }
    *data_out = buf;
    *size_out = fsize;
    return D2R_MPQ_OK;
}

/* ------------------------------------------------------------------ *
 * 7b. Masked decompression chain (needs the archive for stats)
 * ------------------------------------------------------------------ */

static int chain_decompress(d2r_mpq_archive *a, uint8_t *out, size_t want,
                            const uint8_t *in, size_t in_len, size_t *prod) {
    *prod = 0;
    if (in_len == 0)
        return D2R_MPQ_ERR_DECOMPRESS;

    uint32_t mask = in[0];
    in++;
    in_len--;

    if (mask == 0) { /* stored */
        if (in_len < want)
            return D2R_MPQ_ERR_DECOMPRESS;
        memcpy(out, in, want);
        *prod = want;
        atomic_fetch_add_explicit(&a->st_stored, 1, memory_order_relaxed);
        return D2R_MPQ_OK;
    }
    if (mask == D2R_MPQ_MASK_LZMA || (mask & D2R_MPQ_MASK_SPARSE) ||
        (mask & ~(D2R_MPQ_MASK_HUFFMAN | D2R_MPQ_MASK_ZLIB |
                  D2R_MPQ_MASK_PKWARE | D2R_MPQ_MASK_BZIP2 |
                  D2R_MPQ_MASK_ADPCM_MONO | D2R_MPQ_MASK_ADPCM_STEREO)))
        return D2R_MPQ_ERR_UNSUPPORTED;

    /* Storm's fixed stage order = reverse of the compression order. */
    static const uint32_t order[] = {
        D2R_MPQ_MASK_BZIP2,        D2R_MPQ_MASK_PKWARE,
        D2R_MPQ_MASK_ZLIB,         D2R_MPQ_MASK_HUFFMAN,
        D2R_MPQ_MASK_ADPCM_STEREO, D2R_MPQ_MASK_ADPCM_MONO,
    };
    int stages = 0;
    for (int i = 0; i < 6; i++)
        if (mask & order[i])
            stages++;

    uint8_t *tmp = NULL;
    if (stages > 1) {
        tmp = malloc(want ? want : 1);
        if (!tmp)
            return D2R_MPQ_ERR_NOMEM;
    }

    const uint8_t *cur = in;
    size_t cur_len = in_len;
    int rc = D2R_MPQ_OK;
    int stage = 0;
    size_t p = 0;
    for (int i = 0; i < 6 && rc == D2R_MPQ_OK; i++) {
        if (!(mask & order[i]))
            continue;
        stage++;
        uint8_t *dst = (stages > 1 && (stage & 1)) ? tmp : out;
        switch (order[i]) {
        case D2R_MPQ_MASK_BZIP2:
            rc = bz2_stage(dst, want, cur, cur_len, &p);
            atomic_fetch_add_explicit(&a->st_bzip2, 1,
                                      memory_order_relaxed);
            break;
        case D2R_MPQ_MASK_PKWARE:
            rc = mpq_explode(cur, cur_len, dst, want, &p);
            atomic_fetch_add_explicit(&a->st_pkware, 1,
                                      memory_order_relaxed);
            break;
        case D2R_MPQ_MASK_ZLIB:
            rc = zlib_stage(dst, want, cur, cur_len, &p);
            atomic_fetch_add_explicit(&a->st_zlib, 1,
                                      memory_order_relaxed);
            break;
        case D2R_MPQ_MASK_HUFFMAN:
            rc = mpq_huffman_decompress(dst, want, cur, cur_len, &p);
            atomic_fetch_add_explicit(&a->st_huff, 1,
                                      memory_order_relaxed);
            break;
        case D2R_MPQ_MASK_ADPCM_STEREO:
            rc = mpq_adpcm_decompress(dst, want, cur, cur_len, 2, &p);
            atomic_fetch_add_explicit(&a->st_adpcm_stereo, 1,
                                      memory_order_relaxed);
            break;
        default: /* D2R_MPQ_MASK_ADPCM_MONO */
            rc = mpq_adpcm_decompress(dst, want, cur, cur_len, 1, &p);
            atomic_fetch_add_explicit(&a->st_adpcm_mono, 1,
                                      memory_order_relaxed);
            break;
        }
        if (rc == D2R_MPQ_OK && p == 0)
            rc = D2R_MPQ_ERR_DECOMPRESS;
        cur = dst;
        cur_len = p;
    }

    if (rc == D2R_MPQ_OK) {
        if (cur != out)
            memcpy(out, cur, cur_len);
        *prod = cur_len;
    }
    free(tmp);
    return rc;
}

/* ------------------------------------------------------------------ *
 * 10. Public API
 * ------------------------------------------------------------------ */

int d2r_mpq_has_file(const d2r_mpq_archive *a, const char *name) {
    uint32_t idx;
    if (!a || !name)
        return 0;
    if (find_block(a, name, &idx) != D2R_MPQ_OK)
        return 0;
    uint32_t flags = a->blk_flags[idx];
    return (flags & D2R_MPQ_FLAG_EXISTS) &&
           !(flags & D2R_MPQ_FLAG_DELETE);
}

int d2r_mpq_file_size(const d2r_mpq_archive *a, const char *name,
                      uint64_t *size_out) {
    if (!a || !name || !size_out)
        return D2R_MPQ_ERR_ARG;
    uint32_t idx;
    int rc = find_block(a, name, &idx);
    if (rc != D2R_MPQ_OK)
        return rc;
    uint32_t flags = a->blk_flags[idx];
    if (!(flags & D2R_MPQ_FLAG_EXISTS) || (flags & D2R_MPQ_FLAG_DELETE))
        return D2R_MPQ_ERR_NOT_FOUND;
    *size_out = a->blk_fsize[idx];
    return D2R_MPQ_OK;
}

int d2r_mpq_read_file(const d2r_mpq_archive *a, const char *name,
                      uint8_t **data_out, uint64_t *size_out) {
    if (!a || !name || !data_out || !size_out)
        return D2R_MPQ_ERR_ARG;
    *data_out = NULL;
    *size_out = 0;
    uint32_t idx;
    int rc = find_block(a, name, &idx);
    if (rc != D2R_MPQ_OK)
        return rc;
    rc = read_block((d2r_mpq_archive *)a, idx, name, data_out, size_out);
    if (rc == D2R_MPQ_OK) {
        d2r_mpq_archive *ma = (d2r_mpq_archive *)a;
        atomic_fetch_add_explicit(&ma->st_files, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&ma->st_bytes, *size_out,
                                  memory_order_relaxed);
    }
    return rc;
}

void d2r_mpq_get_stats(const d2r_mpq_archive *a, d2r_mpq_stats *out) {
    if (!a || !out)
        return;
    out->files_read = atomic_load(&a->st_files);
    out->bytes_out = atomic_load(&a->st_bytes);
    out->stored = atomic_load(&a->st_stored);
    out->zlib = atomic_load(&a->st_zlib);
    out->bzip2 = atomic_load(&a->st_bzip2);
    out->pkware = atomic_load(&a->st_pkware);
    out->huffman = atomic_load(&a->st_huff);
    out->adpcm_mono = atomic_load(&a->st_adpcm_mono);
    out->adpcm_stereo = atomic_load(&a->st_adpcm_stereo);
}

/* ------------------------- enumeration --------------------------- */

struct d2r_mpq_enum {
    const d2r_mpq_archive *a;
    uint8_t *buf;
    size_t len;
    size_t pos;
};

int d2r_mpq_enum_open(d2r_mpq_enum **out, const d2r_mpq_archive *a) {
    if (!out || !a)
        return D2R_MPQ_ERR_ARG;
    *out = NULL;
    d2r_mpq_enum *e = calloc(1, sizeof *e);
    if (!e)
        return D2R_MPQ_ERR_NOMEM;
    e->a = a;
    uint64_t size = 0;
    int rc = d2r_mpq_read_file(a, "(listfile)", &e->buf, &size);
    if (rc != D2R_MPQ_OK) {
        free(e);
        return rc;
    }
    e->len = (size_t)size;
    *out = e;
    return D2R_MPQ_OK;
}

const char *d2r_mpq_enum_next(d2r_mpq_enum *e) {
    if (!e || !e->buf)
        return NULL;
    while (e->pos < e->len) {
        uint8_t *start = e->buf + e->pos;
        uint8_t *nl = memchr(start, '\n', e->len - e->pos);
        size_t end = nl ? (size_t)(nl - start) : (e->len - e->pos);
        e->pos += end + (nl ? 1 : 0);
        while (end > 0 && (start[end - 1] == '\r' || start[end - 1] == 0))
            end--;
        start[end] = 0;
        if (end == 0)
            continue;
        if (d2r_mpq_has_file(e->a, (const char *)start))
            return (const char *)start;
        /* stale listfile entry — skip */
    }
    return NULL;
}

void d2r_mpq_enum_close(d2r_mpq_enum *e) {
    if (!e)
        return;
    free(e->buf);
    free(e);
}

/* ------------------------- priority stack ------------------------ */

struct d2r_mpq_stack {
    d2r_mpq_archive **archives;
    int count, cap;
};

int d2r_mpq_stack_create(d2r_mpq_stack **out) {
    if (!out)
        return D2R_MPQ_ERR_ARG;
    *out = NULL;
    d2r_mpq_stack *s = calloc(1, sizeof *s);
    if (!s)
        return D2R_MPQ_ERR_NOMEM;
    *out = s;
    return D2R_MPQ_OK;
}

int d2r_mpq_stack_push(d2r_mpq_stack *s, const char *path) {
    if (!s || !path)
        return D2R_MPQ_ERR_ARG;
    if (s->count == s->cap) {
        int cap = s->cap ? s->cap * 2 : 4;
        d2r_mpq_archive **na =
            realloc(s->archives, (size_t)cap * sizeof(*na));
        if (!na)
            return D2R_MPQ_ERR_NOMEM;
        s->archives = na;
        s->cap = cap;
    }
    d2r_mpq_archive *a = NULL;
    int rc = d2r_mpq_open(&a, path);
    if (rc != D2R_MPQ_OK)
        return rc;
    s->archives[s->count++] = a;
    return D2R_MPQ_OK;
}

int d2r_mpq_stack_count(const d2r_mpq_stack *s) {
    return s ? s->count : 0;
}

int d2r_mpq_stack_read(const d2r_mpq_stack *s, const char *name,
                       uint8_t **data_out, uint64_t *size_out) {
    if (!s || !name || !data_out || !size_out)
        return D2R_MPQ_ERR_ARG;
    *data_out = NULL;
    *size_out = 0;
    int rc = D2R_MPQ_ERR_NOT_FOUND;
    for (int i = s->count - 1; i >= 0; i--) {
        rc = d2r_mpq_read_file(s->archives[i], name, data_out, size_out);
        if (rc != D2R_MPQ_ERR_NOT_FOUND)
            return rc;
    }
    return rc;
}

int d2r_mpq_stack_size(const d2r_mpq_stack *s, const char *name,
                       uint64_t *size_out) {
    if (!s || !name || !size_out)
        return D2R_MPQ_ERR_ARG;
    int rc = D2R_MPQ_ERR_NOT_FOUND;
    for (int i = s->count - 1; i >= 0; i--) {
        rc = d2r_mpq_file_size(s->archives[i], name, size_out);
        if (rc != D2R_MPQ_ERR_NOT_FOUND)
            return rc;
    }
    return rc;
}

int d2r_mpq_stack_has(const d2r_mpq_stack *s, const char *name) {
    if (!s || !name)
        return 0;
    for (int i = s->count - 1; i >= 0; i--)
        if (d2r_mpq_has_file(s->archives[i], name))
            return 1;
    return 0;
}

void d2r_mpq_stack_destroy(d2r_mpq_stack *s) {
    if (!s)
        return;
    for (int i = 0; i < s->count; i++)
        d2r_mpq_close(s->archives[i]);
    free(s->archives);
    free(s);
}
