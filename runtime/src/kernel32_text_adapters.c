/* d2r/kernel32_text_adapters.c — KERNEL32 text/NLS/environment import
 * adapters. See include/d2r/kernel32_text_adapters.h for the contract and
 * docs/reversing/adapters/KERNEL32_TEXT.md for the supported behavior.
 *
 * Design: every adapter reads its guest32 inputs into a host copy through a
 * range-validated path (d2r_mem_host_ptr), converts on the host, and writes
 * results back through the guarded store API. Conversion code never sees a
 * guest address. Process-wide state (environment blocks handed out as
 * UTF-16) is guarded by one private mutex; LastError lives in the TEB. */
#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "d2r/kernel32_text_adapters.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/winshim.h"

#define PC_MARK 0xFFFFFFFCu
/* Largest string/buffer (in units) these adapters process; real D2 text is
 * orders of magnitude smaller. Beyond this: ERROR_INVALID_PARAMETER. */
#define UNITS_MAX (1u << 26)

static void set_err(uint32_t e) { d2r_SetLastError(e); }

/* ------------------------------------------------------------------------- */
/* Guest access                                                              */
/* ------------------------------------------------------------------------- */

/* Fire the arena trap for the first unreadable page of [addr, addr+n). */
static void probe_unreadable(d2r_memory *mem, uint32_t addr, uint32_t n) {
    uint64_t end = (uint64_t)addr + n;
    uint64_t a = addr;
    while (a < end) {
        if (a >= 0x100000000ull || !d2r_mem_host_ptr(mem, (uint32_t)a, 1)) {
            (void)d2r_load8(mem, (uint32_t)a, PC_MARK);
            return;
        }
        a = (a | 0xFFFu) + 1u;
    }
}

/* Copy [addr, addr+n) to a fresh host buffer, or NULL (+LastError). */
static uint8_t *read_guest(d2r_memory *mem, uint32_t addr, uint32_t n) {
    const uint8_t *p = NULL;
    if (n) {
        p = ((uint64_t)addr + n <= 0x100000000ull)
                ? d2r_mem_host_ptr(mem, addr, n) : NULL;
        if (!p) {
            probe_unreadable(mem, addr, n);
            set_err(D2R_K32T_ERROR_NOACCESS);
            return NULL;
        }
    }
    uint8_t *buf = malloc(n ? n : 1u);
    if (!buf) {
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    if (n) memcpy(buf, p, n);
    return buf;
}

static void write_guest(d2r_memory *mem, uint32_t addr, const void *data,
                        uint32_t n) {
    if (n) d2r_mem_write_proto_seed(mem, addr, data, n, PC_MARK);
}

/* Length in units of the NUL-terminated string at addr, excluding the NUL.
 * Returns 0 and sets LastError on failure; *len is valid only on success. */
static int scan_nul(d2r_memory *mem, uint32_t addr, uint32_t unit,
                    uint32_t *len) {
    uint32_t n = 0;
    for (;;) {
        uint64_t a = (uint64_t)addr + (uint64_t)n * unit;
        const uint8_t *p = (a + unit <= 0x100000000ull)
                               ? d2r_mem_host_ptr(mem, (uint32_t)a, unit)
                               : NULL;
        if (!p) {
            probe_unreadable(mem, (uint32_t)a, unit);
            set_err(D2R_K32T_ERROR_NOACCESS);
            return 0;
        }
        if (unit == 1 ? p[0] == 0 : (p[0] == 0 && p[1] == 0)) break;
        if (++n >= UNITS_MAX) {
            set_err(D2R_ERROR_INVALID_PARAMETER);
            return 0;
        }
    }
    *len = n;
    return 1;
}

/* Source string: explicit count, or -1 = NUL-terminated (terminator
 * included in the count, like the Win32 NLS functions). */
static uint8_t *read_counted(d2r_memory *mem, uint32_t addr, int32_t cnt,
                             uint32_t unit, uint32_t *units) {
    uint32_t n;
    if (cnt == -1) {
        if (!scan_nul(mem, addr, unit, &n)) return NULL;
        n++;
    } else {
        if (cnt < 0 || (uint32_t)cnt > UNITS_MAX) {
            set_err(D2R_ERROR_INVALID_PARAMETER);
            return NULL;
        }
        n = (uint32_t)cnt;
    }
    uint8_t *raw = read_guest(mem, addr, n * unit);
    if (raw) *units = n;
    return raw;
}

static uint16_t *to_units16(const uint8_t *raw, uint32_t n) {
    uint16_t *w = malloc(n ? n * sizeof *w : sizeof *w);
    if (!w) {
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    for (uint32_t i = 0; i < n; i++)
        w[i] = (uint16_t)(raw[2u * i] | (raw[2u * i + 1u] << 8));
    return w;
}

static void put_units16(uint8_t *raw, const uint16_t *w, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        raw[2u * i] = (uint8_t)w[i];
        raw[2u * i + 1u] = (uint8_t)(w[i] >> 8);
    }
}

/* ------------------------------------------------------------------------- */
/* Code pages                                                                */
/* ------------------------------------------------------------------------- */

/* High halves (bytes 0x80..0xFF) of the supported single-byte pages. */
static const uint16_t cp1252_hi[128] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7,
    0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7,
    0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7,
    0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x00D0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7,
    0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7,
    0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7,
    0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF,
};

static const uint16_t cp437_hi[128] = {
    0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7,
    0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
    0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9,
    0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
    0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA,
    0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556,
    0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F,
    0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
    0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B,
    0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4,
    0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
    0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248,
    0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0,
};

typedef struct cpdef {
    uint32_t        id;
    int             utf8;
    const uint16_t *hi; /* NULL on a single-byte page = Latin-1 identity */
    uint32_t        max_char_size;
} cpdef;

static const cpdef cp_437   = {437, 0, cp437_hi, 1};
static const cpdef cp_1252  = {1252, 0, cp1252_hi, 1};
static const cpdef cp_28591 = {28591, 0, NULL, 1};
static const cpdef cp_utf8  = {65001, 1, NULL, 4};

/* CP_ACP 0 / CP_OEMCP 1 / CP_THREAD_ACP 3 resolve to the process pages;
 * CP_MACCP 2 and every uninstalled page are rejected by the callers. */
static const cpdef *cp_resolve(uint32_t id) {
    switch (id) {
    case 0: case 3: case 1252: return &cp_1252;
    case 1: case 437:          return &cp_437;
    case 28591:                return &cp_28591;
    case 65001:                return &cp_utf8;
    default:                   return NULL;
    }
}

static uint16_t sb_decode(const cpdef *cp, uint8_t b) {
    if (b < 0x80u) return b;
    return cp->hi ? cp->hi[b - 0x80u] : b;
}

static int sb_encode(const cpdef *cp, uint16_t wc, uint8_t *out) {
    if (wc < 0x80u) {
        *out = (uint8_t)wc;
        return 1;
    }
    if (!cp->hi) {
        if (wc > 0xFFu) return 0;
        *out = (uint8_t)wc;
        return 1;
    }
    for (uint32_t i = 0; i < 128; i++) {
        if (cp->hi[i] == wc) {
            *out = (uint8_t)(0x80u + i);
            return 1;
        }
    }
    return 0;
}

/* One scalar from a UTF-8 byte string (Unicode Table 3-7 well-formedness).
 * Returns the bytes consumed; *cp = scalar, or -1 for an ill-formed
 * sequence (consumed = its maximal well-formed prefix, at least 1). */
static uint32_t utf8_next(const uint8_t *s, uint32_t n, uint32_t i,
                          int32_t *cp) {
    uint8_t b = s[i];
    uint32_t need;
    int32_t v;
    uint8_t lo = 0x80, hi = 0xBF;
    if (b < 0x80u) {
        *cp = b;
        return 1;
    } else if (b >= 0xC2u && b <= 0xDFu) {
        need = 1; v = b & 0x1F;
    } else if (b >= 0xE0u && b <= 0xEFu) {
        need = 2; v = b & 0x0F;
        if (b == 0xE0u) lo = 0xA0;
        if (b == 0xEDu) hi = 0x9F;
    } else if (b >= 0xF0u && b <= 0xF4u) {
        need = 3; v = b & 0x07;
        if (b == 0xF0u) lo = 0x90;
        if (b == 0xF4u) hi = 0x8F;
    } else {
        *cp = -1;
        return 1;
    }
    uint32_t used = 1;
    for (uint32_t k = 0; k < need; k++) {
        if (i + used >= n) { *cp = -1; return used; }
        uint8_t c = s[i + used];
        if (c < lo || c > hi) { *cp = -1; return used; }
        lo = 0x80; hi = 0xBF;
        v = (v << 6) | (c & 0x3F);
        used++;
    }
    *cp = v;
    return used;
}

#define MB_PRECOMPOSED       0x01u
#define MB_COMPOSITE         0x02u
#define MB_USEGLYPHCHARS     0x04u
#define MB_ERR_INVALID_CHARS 0x08u

#define WC_DISCARDNS         0x0010u
#define WC_SEPCHARS          0x0020u
#define WC_DEFAULTCHAR       0x0040u
#define WC_ERR_INVALID_CHARS 0x0080u
#define WC_COMPOSITECHECK    0x0200u
#define WC_NO_BEST_FIT_CHARS 0x0400u

/* Convert; out == NULL counts only. Returns units, or -1 with *err set. */
static int32_t mb_to_wide(const cpdef *cp, uint32_t flags, const uint8_t *s,
                          uint32_t n, uint16_t *out, uint32_t *err) {
    uint32_t o = 0;
    if (!cp->utf8) {
        if (out)
            for (uint32_t i = 0; i < n; i++) out[i] = sb_decode(cp, s[i]);
        return (int32_t)n;
    }
    for (uint32_t i = 0; i < n;) {
        int32_t sc;
        i += utf8_next(s, n, i, &sc);
        if (sc < 0) {
            if (flags & MB_ERR_INVALID_CHARS) {
                *err = D2R_K32T_ERROR_NO_UNICODE_TRANSLATION;
                return -1;
            }
            sc = 0xFFFD;
        }
        if (sc >= 0x10000) {
            if (out) {
                out[o] = (uint16_t)(0xD800u + ((sc - 0x10000) >> 10));
                out[o + 1] = (uint16_t)(0xDC00u + ((sc - 0x10000) & 0x3FF));
            }
            o += 2;
        } else {
            if (out) out[o] = (uint16_t)sc;
            o++;
        }
    }
    return (int32_t)o;
}

static int is_hi_sur(uint16_t c) { return c >= 0xD800u && c <= 0xDBFFu; }
static int is_lo_sur(uint16_t c) { return c >= 0xDC00u && c <= 0xDFFFu; }

static int is_combining_mark(uint16_t c) {
    return (c >= 0x0300u && c <= 0x036Fu) ||
           (c >= 0x1AB0u && c <= 0x1AFFu) ||
           (c >= 0x1DC0u && c <= 0x1DFFu) ||
           (c >= 0x20D0u && c <= 0x20FFu) ||
           (c >= 0xFE20u && c <= 0xFE2Fu);
}

static uint16_t compose_latin_pair(uint16_t base, uint16_t mark) {
    static const struct {
        uint16_t base;
        uint16_t mark;
        uint16_t comp;
    } tbl[] = {
        {'A', 0x0300u, 0x00C0u}, {'A', 0x0301u, 0x00C1u}, {'A', 0x0302u, 0x00C2u},
        {'A', 0x0303u, 0x00C3u}, {'A', 0x0308u, 0x00C4u}, {'A', 0x030Au, 0x00C5u},
        {'C', 0x0327u, 0x00C7u}, {'E', 0x0300u, 0x00C8u}, {'E', 0x0301u, 0x00C9u},
        {'E', 0x0302u, 0x00CAu}, {'E', 0x0308u, 0x00CBu}, {'I', 0x0300u, 0x00CCu},
        {'I', 0x0301u, 0x00CDu}, {'I', 0x0302u, 0x00CEu}, {'I', 0x0308u, 0x00CFu},
        {'N', 0x0303u, 0x00D1u}, {'O', 0x0300u, 0x00D2u}, {'O', 0x0301u, 0x00D3u},
        {'O', 0x0302u, 0x00D4u}, {'O', 0x0303u, 0x00D5u}, {'O', 0x0308u, 0x00D6u},
        {'S', 0x030Cu, 0x0160u}, {'U', 0x0300u, 0x00D9u}, {'U', 0x0301u, 0x00DAu},
        {'U', 0x0302u, 0x00DBu}, {'U', 0x0308u, 0x00DCu}, {'Y', 0x0301u, 0x00DDu},
        {'Y', 0x0308u, 0x0178u}, {'Z', 0x030Cu, 0x017Du},
        {'a', 0x0300u, 0x00E0u}, {'a', 0x0301u, 0x00E1u}, {'a', 0x0302u, 0x00E2u},
        {'a', 0x0303u, 0x00E3u}, {'a', 0x0308u, 0x00E4u}, {'a', 0x030Au, 0x00E5u},
        {'c', 0x0327u, 0x00E7u}, {'e', 0x0300u, 0x00E8u}, {'e', 0x0301u, 0x00E9u},
        {'e', 0x0302u, 0x00EAu}, {'e', 0x0308u, 0x00EBu}, {'i', 0x0300u, 0x00ECu},
        {'i', 0x0301u, 0x00EDu}, {'i', 0x0302u, 0x00EEu}, {'i', 0x0308u, 0x00EFu},
        {'n', 0x0303u, 0x00F1u}, {'o', 0x0300u, 0x00F2u}, {'o', 0x0301u, 0x00F3u},
        {'o', 0x0302u, 0x00F4u}, {'o', 0x0303u, 0x00F5u}, {'o', 0x0308u, 0x00F6u},
        {'s', 0x030Cu, 0x0161u}, {'u', 0x0300u, 0x00F9u}, {'u', 0x0301u, 0x00FAu},
        {'u', 0x0302u, 0x00FBu}, {'u', 0x0308u, 0x00FCu}, {'y', 0x0301u, 0x00FDu},
        {'y', 0x0308u, 0x00FFu}, {'z', 0x030Cu, 0x017Eu},
    };
    for (uint32_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
        if (tbl[i].base == base && tbl[i].mark == mark)
            return tbl[i].comp;
    return 0;
}

static int32_t wide_to_mb(const cpdef *cp, uint32_t flags, const uint16_t *s,
                          uint32_t n, uint8_t *out, uint8_t defch, int *used,
                          uint32_t *err) {
    uint32_t o = 0;
    *used = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint16_t c = s[i];
        int pair = is_hi_sur(c) && i + 1 < n && is_lo_sur(s[i + 1]);
        if (cp->utf8) {
            uint32_t sc = c;
            if (pair) {
                sc = 0x10000u + (((uint32_t)c - 0xD800u) << 10) +
                     ((uint32_t)s[i + 1] - 0xDC00u);
                i++;
            } else if (is_hi_sur(c) || is_lo_sur(c)) {
                if (flags & WC_ERR_INVALID_CHARS) {
                    *err = D2R_K32T_ERROR_NO_UNICODE_TRANSLATION;
                    return -1;
                }
                sc = 0xFFFD;
            }
            uint8_t tmp[4];
            uint32_t k;
            if (sc < 0x80u) { tmp[0] = (uint8_t)sc; k = 1; }
            else if (sc < 0x800u) {
                tmp[0] = (uint8_t)(0xC0u | (sc >> 6));
                tmp[1] = (uint8_t)(0x80u | (sc & 0x3Fu));
                k = 2;
            } else if (sc < 0x10000u) {
                tmp[0] = (uint8_t)(0xE0u | (sc >> 12));
                tmp[1] = (uint8_t)(0x80u | ((sc >> 6) & 0x3Fu));
                tmp[2] = (uint8_t)(0x80u | (sc & 0x3Fu));
                k = 3;
            } else {
                tmp[0] = (uint8_t)(0xF0u | (sc >> 18));
                tmp[1] = (uint8_t)(0x80u | ((sc >> 12) & 0x3Fu));
                tmp[2] = (uint8_t)(0x80u | ((sc >> 6) & 0x3Fu));
                tmp[3] = (uint8_t)(0x80u | (sc & 0x3Fu));
                k = 4;
            }
            if (out) memcpy(out + o, tmp, k);
            o += k;
            continue;
        }
        uint8_t b;
        if (pair) {
            i++; /* one default character for a whole surrogate pair */
            b = defch;
            *used = 1;
        } else {
            int forced_default = 0;
            if (flags & WC_COMPOSITECHECK) {
                while (i + 1 < n && is_combining_mark(s[i + 1])) {
                    uint8_t tmp;
                    uint16_t comp = compose_latin_pair(c, s[i + 1]);
                    if (!comp || !sb_encode(cp, comp, &tmp)) break;
                    c = comp;
                    i++;
                }
                if (i + 1 < n && is_combining_mark(s[i + 1])) {
                    if (flags & WC_DISCARDNS) {
                        while (i + 1 < n && is_combining_mark(s[i + 1])) i++;
                    } else if (flags & WC_DEFAULTCHAR) {
                        while (i + 1 < n && is_combining_mark(s[i + 1])) i++;
                        forced_default = 1;
                    }
                    /* WC_SEPCHARS (or no subflag): emit base now; next
                     * iterations handle each uncombined mark separately. */
                }
            }
            if (forced_default || is_hi_sur(c) || is_lo_sur(c) ||
                !sb_encode(cp, c, &b)) {
                b = defch;
                *used = 1;
            }
        }
        if (out) out[o] = b;
        o++;
    }
    return (int32_t)o;
}

uint32_t d2r_k32t_GetACP(void) { return 1252; }
uint32_t d2r_k32t_GetOEMCP(void) { return 437; }

int d2r_k32t_IsValidCodePage(uint32_t code_page) {
    return code_page == 437 || code_page == 1252 || code_page == 28591 ||
           code_page == 65001;
}

int d2r_k32t_GetCPInfo(d2r_memory *mem, uint32_t code_page, uint32_t cpinfo) {
    const cpdef *cp = cp_resolve(code_page);
    if (!cp || !cpinfo) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    /* x86 CPINFO: UINT MaxCharSize; BYTE DefaultChar[2]; BYTE LeadByte[12] */
    uint8_t buf[20] = {0};
    buf[0] = (uint8_t)cp->max_char_size;
    buf[4] = 0x3F; /* '?' */
    write_guest(mem, cpinfo, buf, sizeof buf);
    return 1;
}

int32_t d2r_k32t_MultiByteToWideChar(d2r_memory *mem, uint32_t code_page,
                                     uint32_t flags, uint32_t src,
                                     int32_t cb_src, uint32_t dst,
                                     int32_t cch_dst) {
    const cpdef *cp = cp_resolve(code_page);
    if (!cp) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t allowed = cp->utf8 ? MB_ERR_INVALID_CHARS
                                : (MB_PRECOMPOSED | MB_COMPOSITE |
                                   MB_USEGLYPHCHARS | MB_ERR_INVALID_CHARS);
    if (flags & ~allowed || (flags & MB_PRECOMPOSED && flags & MB_COMPOSITE)) {
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    if (flags & MB_COMPOSITE) { /* needs decomposition tables */
        set_err(D2R_K32T_ERROR_CALL_NOT_IMPLEMENTED);
        return 0;
    }
    if (!src || src == dst || cb_src == 0 || cb_src < -1 || cch_dst < 0 ||
        (cch_dst > 0 && !dst)) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t n = 0, err = 0;
    uint8_t *in = read_counted(mem, src, cb_src, 1, &n);
    if (!in) return 0;
    int32_t need = mb_to_wide(cp, flags, in, n, NULL, &err);
    int32_t rc = 0;
    if (need < 0) {
        set_err(err);
    } else if (cch_dst == 0) {
        rc = need;
    } else if (cch_dst < need) {
        set_err(D2R_ERROR_INSUFFICIENT_BUFFER);
    } else {
        uint16_t *w = malloc((uint32_t)need * sizeof *w + 1u);
        uint8_t *raw = malloc((uint32_t)need * 2u + 1u);
        if (!w || !raw) {
            set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        } else {
            (void)mb_to_wide(cp, flags, in, n, w, &err);
            put_units16(raw, w, (uint32_t)need);
            write_guest(mem, dst, raw, (uint32_t)need * 2u);
            rc = need;
        }
        free(w);
        free(raw);
    }
    free(in);
    return rc;
}

int32_t d2r_k32t_WideCharToMultiByte(d2r_memory *mem, uint32_t code_page,
                                     uint32_t flags, uint32_t src,
                                     int32_t cch_src, uint32_t dst,
                                     int32_t cb_dst, uint32_t default_char,
                                     uint32_t used_default_char) {
    const cpdef *cp = cp_resolve(code_page);
    if (!cp) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t allowed = cp->utf8
        ? WC_ERR_INVALID_CHARS
        : (WC_DISCARDNS | WC_SEPCHARS | WC_DEFAULTCHAR | WC_COMPOSITECHECK |
           WC_NO_BEST_FIT_CHARS);
    if (flags & ~allowed) {
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    if (!src || src == dst || cch_src == 0 || cch_src < -1 || cb_dst < 0 ||
        (cb_dst > 0 && !dst) ||
        (cp->utf8 && (default_char || used_default_char))) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint8_t defch = 0x3F;
    if (default_char) defch = d2r_load8(mem, default_char, PC_MARK);
    uint32_t n = 0, err = 0;
    uint8_t *raw = read_counted(mem, src, cch_src, 2, &n);
    if (!raw) return 0;
    uint16_t *w = to_units16(raw, n);
    free(raw);
    if (!w) return 0;
    int used = 0;
    int32_t need = wide_to_mb(cp, flags, w, n, NULL, defch, &used, &err);
    int32_t rc = 0;
    if (need < 0) {
        set_err(err);
    } else if (cb_dst != 0 && cb_dst < need) {
        set_err(D2R_ERROR_INSUFFICIENT_BUFFER);
    } else {
        if (cb_dst != 0) {
            uint8_t *out = malloc((uint32_t)need + 1u);
            if (!out) {
                set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
                free(w);
                return 0;
            }
            (void)wide_to_mb(cp, flags, w, n, out, defch, &used, &err);
            write_guest(mem, dst, out, (uint32_t)need);
            free(out);
        }
        if (used_default_char)
            d2r_store32(mem, used_default_char, used ? 1u : 0u, PC_MARK);
        rc = need;
    }
    free(w);
    return rc;
}

/* ------------------------------------------------------------------------- */
/* Case mapping and classification (UTF-16 code units, BMP)                  */
/* ------------------------------------------------------------------------- */

static uint16_t wc_lower(uint16_t c) {
    if (c < 0x80u) return (c >= 'A' && c <= 'Z') ? (uint16_t)(c + 0x20u) : c;
    if (c >= 0xC0u && c <= 0xDEu && c != 0xD7u) return (uint16_t)(c + 0x20u);
    if (c == 0x178u) return 0xFFu;
    if (c >= 0x100u && c <= 0x137u && c != 0x130u && c != 0x131u)
        return (c & 1u) ? c : (uint16_t)(c + 1u);
    if (c >= 0x139u && c <= 0x148u) return (c & 1u) ? (uint16_t)(c + 1u) : c;
    if (c >= 0x14Au && c <= 0x177u) return (c & 1u) ? c : (uint16_t)(c + 1u);
    if (c >= 0x179u && c <= 0x17Eu) return (c & 1u) ? (uint16_t)(c + 1u) : c;
    if (c == 0x386u) return 0x3ACu;
    if (c >= 0x388u && c <= 0x38Au) return (uint16_t)(c + 37u);
    if (c == 0x38Cu) return 0x3CCu;
    if (c == 0x38Eu || c == 0x38Fu) return (uint16_t)(c + 63u);
    if ((c >= 0x391u && c <= 0x3A1u) || (c >= 0x3A3u && c <= 0x3ABu))
        return (uint16_t)(c + 0x20u);
    if (c >= 0x410u && c <= 0x42Fu) return (uint16_t)(c + 0x20u);
    if (c >= 0x400u && c <= 0x40Fu) return (uint16_t)(c + 0x50u);
    if (c >= 0x460u && c <= 0x481u) return (c & 1u) ? c : (uint16_t)(c + 1u);
    return c;
}

static uint16_t wc_upper(uint16_t c) {
    if (c < 0x80u) return (c >= 'a' && c <= 'z') ? (uint16_t)(c - 0x20u) : c;
    if (c == 0xB5u) return 0x39Cu;
    if (c >= 0xE0u && c <= 0xFEu && c != 0xF7u) return (uint16_t)(c - 0x20u);
    if (c == 0xFFu) return 0x178u;
    if (c >= 0x100u && c <= 0x137u && c != 0x130u && c != 0x131u)
        return (c & 1u) ? (uint16_t)(c - 1u) : c;
    if (c >= 0x139u && c <= 0x148u) return (c & 1u) ? c : (uint16_t)(c - 1u);
    if (c >= 0x14Au && c <= 0x177u) return (c & 1u) ? (uint16_t)(c - 1u) : c;
    if (c >= 0x179u && c <= 0x17Eu) return (c & 1u) ? c : (uint16_t)(c - 1u);
    if (c == 0x17Fu) return 'S';
    if (c == 0x3ACu) return 0x386u;
    if (c >= 0x3ADu && c <= 0x3AFu) return (uint16_t)(c - 37u);
    if (c == 0x3CCu) return 0x38Cu;
    if (c == 0x3CDu || c == 0x3CEu) return (uint16_t)(c - 63u);
    if (c == 0x3C2u) return 0x3A3u;
    if ((c >= 0x3B1u && c <= 0x3C1u) || (c >= 0x3C3u && c <= 0x3CBu))
        return (uint16_t)(c - 0x20u);
    if (c >= 0x430u && c <= 0x44Fu) return (uint16_t)(c - 0x20u);
    if (c >= 0x450u && c <= 0x45Fu) return (uint16_t)(c - 0x50u);
    if (c >= 0x460u && c <= 0x481u) return (c & 1u) ? (uint16_t)(c - 1u) : c;
    return c;
}

#define C1_UPPER  0x0001u
#define C1_LOWER  0x0002u
#define C1_DIGIT  0x0004u
#define C1_SPACE  0x0008u
#define C1_PUNCT  0x0010u
#define C1_CNTRL  0x0020u
#define C1_BLANK  0x0040u
#define C1_XDIGIT 0x0080u
#define C1_ALPHA  0x0100u

/* CT_CTYPE1 for one UTF-16 unit. ASCII and Latin-1 are fully classified;
 * Latin Extended-A, Greek and Cyrillic classify as letters through the case
 * tables above; everything else is 0 (documented gap). */
static uint16_t ctype1(uint16_t c) {
    if (c < 0x20u || c == 0x7Fu) {
        uint16_t t = C1_CNTRL;
        if (c == 0x09u) t |= C1_SPACE | C1_BLANK;
        if (c >= 0x0Au && c <= 0x0Du) t |= C1_SPACE;
        return t;
    }
    if (c == 0x20u) return C1_SPACE | C1_BLANK;
    if (c >= '0' && c <= '9') return C1_DIGIT | C1_XDIGIT;
    if (c >= 'A' && c <= 'Z')
        return (uint16_t)(C1_UPPER | C1_ALPHA | (c <= 'F' ? C1_XDIGIT : 0u));
    if (c >= 'a' && c <= 'z')
        return (uint16_t)(C1_LOWER | C1_ALPHA | (c <= 'f' ? C1_XDIGIT : 0u));
    if (c < 0x80u) return C1_PUNCT;
    if (c < 0xA0u) return C1_CNTRL;
    if (c == 0xA0u) return C1_SPACE | C1_BLANK;
    if (c < 0xC0u) {
        if (c == 0xAAu || c == 0xB5u || c == 0xBAu) return C1_LOWER | C1_ALPHA;
        return C1_PUNCT;
    }
    if (c == 0xD7u || c == 0xF7u) return C1_PUNCT;
    if (c < 0x100u) return (c < 0xDFu) ? (C1_UPPER | C1_ALPHA)
                                       : (C1_LOWER | C1_ALPHA);
    if (c >= 0x2000u && c <= 0x200Au) return C1_SPACE | C1_BLANK;
    if (c == 0x3000u) return C1_SPACE | C1_BLANK;
    if ((c >= 0x100u && c <= 0x17Fu) || (c >= 0x386u && c <= 0x3CEu) ||
        (c >= 0x400u && c <= 0x481u)) {
        if (wc_lower(c) != c) return C1_UPPER | C1_ALPHA;
        if (wc_upper(c) != c) return C1_LOWER | C1_ALPHA;
        return C1_ALPHA;
    }
    return 0;
}

/* LCID validation: neutral/default selectors and en-US. */
static int locale_ok(uint32_t l) {
    return l == 0x0000u || l == 0x0009u || l == 0x007Fu || l == 0x0400u ||
           l == 0x0800u || l == D2R_K32T_LCID_EN_US;
}

#define LCMAP_LOWERCASE 0x00000100u
#define LCMAP_UPPERCASE 0x00000200u
#define LCMAP_LINGUISTIC_CASING 0x01000000u /* same result for en-US */
/* SORTKEY, BYTEREV, hiragana/katakana/half/full width, simplified/
 * traditional Chinese */
#define LCMAP_UNSUPPORTED (0x00000400u | 0x00000800u | 0x00F00000u | \
                           0x06000000u)
#define NORM_MASK       0x00031037u /* IGNORECASE|NONSPACE|SYMBOLS|LINGUISTIC*
                                       |STRINGSORT|KANATYPE|WIDTH */

int32_t d2r_k32t_LCMapString(d2r_memory *mem, uint32_t locale,
                             uint32_t flags, uint32_t src, int32_t cch_src,
                             uint32_t dst, int32_t cch_dst, int wide) {
    if (!locale_ok(locale)) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (flags & ~(LCMAP_LOWERCASE | LCMAP_UPPERCASE | NORM_MASK |
                  LCMAP_LINGUISTIC_CASING | LCMAP_UNSUPPORTED)) {
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    if ((flags & LCMAP_LOWERCASE) && (flags & LCMAP_UPPERCASE)) {
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    if (flags & LCMAP_UNSUPPORTED) {
        set_err(D2R_K32T_ERROR_CALL_NOT_IMPLEMENTED);
        return 0;
    }
    if (!src || cch_src == 0 || cch_src < -1 || cch_dst < 0 ||
        (cch_dst > 0 && !dst)) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t unit = wide ? 2u : 1u, n = 0;
    uint8_t *raw = read_counted(mem, src, cch_src, unit, &n);
    if (!raw) return 0;
    int32_t rc = 0;
    if (cch_dst == 0) {
        rc = (int32_t)n;
    } else if ((uint32_t)cch_dst < n) {
        set_err(D2R_ERROR_INSUFFICIENT_BUFFER);
    } else {
        uint8_t *out = malloc(n * unit + 1u);
        if (!out) {
            set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        } else {
            for (uint32_t i = 0; i < n; i++) {
                uint16_t c = wide ? (uint16_t)(raw[2u * i] | (raw[2u * i + 1u] << 8))
                                  : sb_decode(&cp_1252, raw[i]);
                uint16_t m = c;
                if (flags & LCMAP_LOWERCASE) m = wc_lower(c);
                else if (flags & LCMAP_UPPERCASE) m = wc_upper(c);
                if (wide) {
                    out[2u * i] = (uint8_t)m;
                    out[2u * i + 1u] = (uint8_t)(m >> 8);
                } else {
                    uint8_t b;
                    out[i] = sb_encode(&cp_1252, m, &b) ? b : raw[i];
                }
            }
            write_guest(mem, dst, out, n * unit);
            free(out);
            rc = (int32_t)n;
        }
    }
    free(raw);
    return rc;
}

#define CT_CTYPE1 1u
#define CT_CTYPE2 2u
#define CT_CTYPE3 4u

int d2r_k32t_GetStringType(d2r_memory *mem, uint32_t locale,
                           uint32_t info_type, uint32_t src, int32_t cch_src,
                           uint32_t char_type, int wide) {
    if (wide ? 0 : !locale_ok(locale)) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (info_type != CT_CTYPE1 && info_type != CT_CTYPE2 &&
        info_type != CT_CTYPE3) {
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    if (info_type != CT_CTYPE1) { /* bidi / C3 classes are not modeled */
        set_err(D2R_K32T_ERROR_CALL_NOT_IMPLEMENTED);
        return 0;
    }
    if (!src || cch_src == 0 || cch_src < -1 || !char_type) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t unit = wide ? 2u : 1u, n = 0;
    uint8_t *raw = read_counted(mem, src, cch_src, unit, &n);
    if (!raw) return 0;
    uint8_t *out = malloc(n * 2u + 1u);
    if (!out) {
        free(raw);
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    for (uint32_t i = 0; i < n; i++) {
        uint16_t c = wide ? (uint16_t)(raw[2u * i] | (raw[2u * i + 1u] << 8))
                          : sb_decode(&cp_1252, raw[i]);
        uint16_t t = ctype1(c);
        out[2u * i] = (uint8_t)t;
        out[2u * i + 1u] = (uint8_t)(t >> 8);
    }
    write_guest(mem, char_type, out, n * 2u);
    free(out);
    free(raw);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* CompareString: simplified three-level collation (see the doc)             */
/* ------------------------------------------------------------------------- */

#define NORM_IGNORECASE     0x00000001u
#define NORM_IGNORENONSPACE 0x00000002u
#define LINGUISTIC_IGNOREDIACRITIC 0x00000020u
#define NORM_IGNORESYMBOLS  0x00000004u

/* Latin-1 letters 0xC0..0xFF -> base letter ('?' = not a letter). */
static const char latin1_base[64] = {
    'a','a','a','a','a','a','a','c','e','e','e','e','i','i','i','i',
    'd','n','o','o','o','o','o','?','o','u','u','u','u','y','t','s',
    'a','a','a','a','a','a','a','c','e','e','e','e','i','i','i','i',
    'd','n','o','o','o','o','o','?','o','u','u','u','u','y','t','y',
};

/* 0 = symbol/space/control, 1 = digit, 2 = letter */
static uint32_t coll_class(uint16_t c) {
    uint16_t t = ctype1(c);
    if (t & C1_ALPHA) return 2;
    if (c >= '0' && c <= '9') return 1;
    return 0;
}

static uint16_t coll_base(uint16_t c) {
    uint16_t l = wc_lower(c);
    if (l >= 0xC0u && l <= 0xFFu && latin1_base[l - 0xC0u] != '?')
        return (uint16_t)latin1_base[l - 0xC0u];
    return l;
}

typedef struct cstr { const uint16_t *p; uint32_t n; } cstr;

/* Next unit index at/after i that participates (skips symbols when asked). */
static uint32_t coll_skip(const cstr *s, uint32_t i, int skip_sym) {
    while (skip_sym && i < s->n && coll_class(s->p[i]) == 0) i++;
    return i;
}

static int cmp_u32(uint32_t a, uint32_t b) { return a < b ? -1 : a > b; }

/* level 0 primary (class, base), 1 diacritic (folded), 2 case (lower<upper) */
static int coll_level(const cstr *a, const cstr *b, int level, int skip_sym) {
    uint32_t i = 0, j = 0;
    for (;;) {
        i = coll_skip(a, i, skip_sym);
        j = coll_skip(b, j, skip_sym);
        if (i >= a->n || j >= b->n) break;
        uint16_t x = a->p[i], y = b->p[j];
        int r;
        if (level == 0) {
            r = cmp_u32(coll_class(x), coll_class(y));
            if (!r) r = cmp_u32(coll_base(x), coll_base(y));
        } else if (level == 1) {
            r = cmp_u32(wc_lower(x), wc_lower(y));
        } else {
            r = cmp_u32(wc_lower(x) != x, wc_lower(y) != y); /* upper last */
        }
        if (r) return r;
        i++; j++;
    }
    if (i >= a->n && j >= b->n) return 0;
    return i >= a->n ? -1 : 1;
}

int32_t d2r_k32t_CompareString(d2r_memory *mem, uint32_t locale,
                               uint32_t flags, uint32_t s1, int32_t cch1,
                               uint32_t s2, int32_t cch2, int wide) {
    if (!locale_ok(locale)) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (flags & ~(NORM_MASK | 0x30u)) {
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    if (!s1 || !s2) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t unit = wide ? 2u : 1u, n1 = 0, n2 = 0;
    uint8_t *r1 = NULL, *r2 = NULL;
    uint16_t *w1 = NULL, *w2 = NULL;
    int32_t rc = 0;
    /* Any negative count scans to NUL, excluding it from the comparison. */
    if (cch1 < 0) {
        if (!scan_nul(mem, s1, unit, &n1)) return 0;
    } else {
        n1 = (uint32_t)cch1;
    }
    if (cch2 < 0) {
        if (!scan_nul(mem, s2, unit, &n2)) return 0;
    } else {
        n2 = (uint32_t)cch2;
    }
    if (n1 > UNITS_MAX || n2 > UNITS_MAX) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    r1 = read_guest(mem, s1, n1 * unit);
    if (!r1) return 0;
    r2 = read_guest(mem, s2, n2 * unit);
    if (!r2) goto done;
    if (wide) {
        w1 = to_units16(r1, n1);
        w2 = to_units16(r2, n2);
    } else {
        w1 = malloc(n1 * sizeof *w1 + 1u);
        w2 = malloc(n2 * sizeof *w2 + 1u);
        if (w1) for (uint32_t i = 0; i < n1; i++) w1[i] = sb_decode(&cp_1252, r1[i]);
        if (w2) for (uint32_t i = 0; i < n2; i++) w2[i] = sb_decode(&cp_1252, r2[i]);
    }
    if (!w1 || !w2) {
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        goto done;
    }
    {
        cstr a = {w1, n1}, b = {w2, n2};
        int skip = (flags & NORM_IGNORESYMBOLS) != 0;
        int r = coll_level(&a, &b, 0, skip);
        if (!r && !(flags & (NORM_IGNORENONSPACE | LINGUISTIC_IGNOREDIACRITIC)))
            r = coll_level(&a, &b, 1, skip);
        if (!r && !(flags & (NORM_IGNORECASE | 0x10u)))
            r = coll_level(&a, &b, 2, skip);
        rc = r < 0 ? 1 : r > 0 ? 3 : 2;
    }
done:
    free(r1);
    free(r2);
    free(w1);
    free(w2);
    return rc;
}

int32_t d2r_k32t_lstrlenA(d2r_memory *mem, uint32_t str) {
    /* Win32 lstrlenA swallows access violations and returns 0. */
    if (!str) return 0;
    uint32_t n = 0;
    for (;;) {
        uint64_t a = (uint64_t)str + n;
        const uint8_t *p =
            a < 0x100000000ull ? d2r_mem_host_ptr(mem, (uint32_t)a, 1) : NULL;
        if (!p) return 0;
        if (!*p) return (int32_t)n;
        if (++n >= UNITS_MAX) return 0;
    }
}

/* ------------------------------------------------------------------------- */
/* Locale                                                                    */
/* ------------------------------------------------------------------------- */

typedef struct lcentry { uint16_t type; const char *val; } lcentry;

static const char *const day_name[7] = {"Monday", "Tuesday", "Wednesday",
    "Thursday", "Friday", "Saturday", "Sunday"};
static const char *const day_abbr[7] = {"Mon", "Tue", "Wed", "Thu", "Fri",
    "Sat", "Sun"};
static const char *const mon_name[12] = {"January", "February", "March",
    "April", "May", "June", "July", "August", "September", "October",
    "November", "December"};
static const char *const mon_abbr[12] = {"Jan", "Feb", "Mar", "Apr", "May",
    "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

/* en-US NLS values, keyed by the winnls.h LOCALE_* numbers. */
static const lcentry lc_table[] = {
    {0x0001, "0409"},  {0x0002, "English (United States)"},
    {0x1001, "English"}, {0x0003, "ENU"}, {0x0004, "English"},
    {0x0005, "1"},     {0x0006, "United States"},
    {0x1002, "United States"}, {0x0007, "USA"},
    {0x0008, "United States"}, {0x0009, "0409"}, {0x000A, "1"},
    {0x000B, "437"},   {0x1004, "1252"}, {0x1011, "10000"},
    {0x000C, ","},     {0x000D, "1"},    {0x000E, "."},  {0x000F, ","},
    {0x0010, "3;0"},   {0x0011, "2"},    {0x0012, "1"},  {0x1010, "1"},
    {0x0013, "0123456789"}, {0x0014, "$"}, {0x0015, "USD"},
    {0x0016, "."},     {0x0017, ","},    {0x0018, "3;0"}, {0x0019, "2"},
    {0x001A, "2"},     {0x001B, "0"},    {0x001C, "0"},
    {0x001D, "/"},     {0x001E, ":"},    {0x001F, "M/d/yyyy"},
    {0x0020, "dddd, MMMM dd, yyyy"}, {0x1003, "h:mm:ss tt"},
    {0x0021, "0"},     {0x0022, "0"},    {0x0023, "0"},  {0x1005, "0"},
    {0x0024, "1"},     {0x0025, "0"},    {0x0026, "1"},  {0x0027, "1"},
    {0x0028, "AM"},    {0x0029, "PM"},
    {0x1009, "1"},     {0x100B, "1"},    {0x100C, "6"},  {0x100D, "0"},
    {0x100E, ""},      {0x100F, ""},
    {0x0050, ""},      {0x0051, "-"},    {0x0052, "3"},  {0x0053, "0"},
    {0x0054, "1"},     {0x0055, "0"},    {0x0056, "1"},  {0x0057, "0"},
    {0x0059, "en"},    {0x005A, "US"},
};

static const char *lc_lookup(uint32_t t) {
    for (size_t i = 0; i < sizeof lc_table / sizeof lc_table[0]; i++)
        if (lc_table[i].type == t) return lc_table[i].val;
    if (t >= 0x2A && t <= 0x30) return day_name[t - 0x2A];
    if (t >= 0x31 && t <= 0x37) return day_abbr[t - 0x31];
    if (t >= 0x38 && t <= 0x43) return mon_name[t - 0x38];
    if (t >= 0x44 && t <= 0x4F) return mon_abbr[t - 0x44];
    return NULL;
}

#define LOCALE_NOUSEROVERRIDE 0x80000000u
#define LOCALE_USE_CP_ACP     0x40000000u
#define LOCALE_RETURN_NUMBER  0x20000000u

int32_t d2r_k32t_GetLocaleInfo(d2r_memory *mem, uint32_t locale,
                               uint32_t lctype, uint32_t dst, int32_t cch,
                               int wide) {
    if (!locale_ok(locale)) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    uint32_t mods = lctype & 0xFFFF0000u;
    uint32_t type = lctype & 0xFFFFu;
    const char *v;
    if ((mods & ~(LOCALE_NOUSEROVERRIDE | LOCALE_USE_CP_ACP |
                  LOCALE_RETURN_NUMBER)) ||
        !(v = lc_lookup(type))) {
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    if (cch < 0 || (cch > 0 && !dst)) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (mods & LOCALE_RETURN_NUMBER) {
        /* Only supported LOCALE_I* fields are numeric. Digit-only contents
         * do not make LOCALE_SNATIVEDIGITS (or any other S-type) numeric. */
        switch (type) {
        case 0x0001: case 0x0005: case 0x0009: case 0x000A: case 0x000B:
        case 0x000D: case 0x0011: case 0x0012: case 0x0019: case 0x001A:
        case 0x001B: case 0x001C: case 0x0021: case 0x0022: case 0x0023:
        case 0x0024: case 0x0025: case 0x0026: case 0x0027:
        case 0x0052: case 0x0053: case 0x0054: case 0x0055: case 0x0056:
        case 0x0057: case 0x1004: case 0x1005: case 0x1009: case 0x100B:
        case 0x100C: case 0x100D: case 0x1010: case 0x1011:
            break;
        default: goto not_numeric;
        }
        /* ILANGUAGE/IDEFAULTLANGUAGE are hex; other I-types are decimal. */
        int hex = type == 0x0001 || type == 0x0009;
        uint32_t num = 0;
        if (!*v) goto not_numeric;
        for (const char *p = v; *p; p++) {
            if (*p < '0' || *p > '9') goto not_numeric;
            num = num * (hex ? 16u : 10u) + (uint32_t)(*p - '0');
        }
        int32_t units = wide ? 2 : 4;
        if (cch == 0) return units;
        if (cch < units) {
            set_err(D2R_ERROR_INSUFFICIENT_BUFFER);
            return 0;
        }
        d2r_store32(mem, dst, num, PC_MARK);
        return units;
    not_numeric:
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    uint32_t len = (uint32_t)strlen(v) + 1u;
    if (cch == 0) return (int32_t)len;
    if ((uint32_t)cch < len) {
        set_err(D2R_ERROR_INSUFFICIENT_BUFFER);
        return 0;
    }
    if (wide) {
        uint8_t raw[160];
        for (uint32_t i = 0; i < len; i++) {
            raw[2u * i] = (uint8_t)v[i];
            raw[2u * i + 1u] = 0;
        }
        write_guest(mem, dst, raw, len * 2u);
    } else {
        write_guest(mem, dst, v, len);
    }
    return (int32_t)len;
}

int d2r_k32t_IsValidLocale(uint32_t locale, uint32_t flags) {
    if (flags != 1u && flags != 2u) { /* LCID_INSTALLED / LCID_SUPPORTED */
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    return locale == D2R_K32T_LCID_EN_US;
}

int d2r_k32t_EnumSystemLocalesA(d2r_cpu *c, uint32_t callback,
                                uint32_t flags) {
    if (!callback) {
        set_err(D2R_ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (!flags || (flags & ~7u)) {
        set_err(D2R_K32T_ERROR_INVALID_FLAGS);
        return 0;
    }
    if (!(flags & 3u)) return 1; /* alternate sorts only: none installed */
    d2r_memory *mem = c->mem;
    uint32_t heap = d2r_GetProcessHeap(mem);
    uint32_t buf = heap ? d2r_HeapAlloc(mem, heap, D2R_HEAP_ZERO_MEMORY, 16u)
                        : 0;
    if (!buf) {
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        return 0;
    }
    write_guest(mem, buf, "00000409", 9);
    (void)d2r_call_guest(c, callback, &buf, 1); /* result: continue/stop */
    d2r_HeapFree(mem, heap, 0, buf);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Environment blocks                                                        */
/* ------------------------------------------------------------------------- */

#define W_BLOCKS_MAX 16u
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static struct { d2r_memory *mem; uint32_t addr; } g_wblocks[W_BLOCKS_MAX];
static int g_a_outstanding; /* guest holds the A block via our shim */

void d2r_kernel32_text_reset(void) {
    pthread_mutex_lock(&g_mu);
    memset(g_wblocks, 0, sizeof g_wblocks);
    g_a_outstanding = 0;
    pthread_mutex_unlock(&g_mu);
}

uint32_t d2r_k32t_GetEnvironmentStringsA(d2r_memory *mem) {
    pthread_mutex_lock(&g_mu);
    uint32_t b = d2r_GetEnvironmentStringsA(mem);
    if (b) g_a_outstanding = 1;
    else set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
    pthread_mutex_unlock(&g_mu);
    return b;
}

int d2r_k32t_FreeEnvironmentStringsA(d2r_memory *mem, uint32_t block) {
    pthread_mutex_lock(&g_mu);
    int rc = block ? d2r_FreeEnvironmentStringsA(mem, block) : 0;
    if (rc) g_a_outstanding = 0;
    else set_err(D2R_ERROR_INVALID_PARAMETER);
    pthread_mutex_unlock(&g_mu);
    return rc ? 1 : 0;
}

uint32_t d2r_k32t_GetEnvironmentStringsW(d2r_memory *mem) {
    pthread_mutex_lock(&g_mu);
    uint32_t result = 0;
    int was_out = g_a_outstanding;
    uint32_t ab = d2r_GetEnvironmentStringsA(mem);
    uint16_t *w = NULL;
    if (!ab) {
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        goto out;
    }
    /* the block ends at the first empty entry (double NUL) */
    uint32_t total = 0, entry = 0;
    for (;;) {
        const uint8_t *p = d2r_mem_host_ptr(mem, ab + total, 1);
        if (!p || total >= UNITS_MAX) { set_err(D2R_K32T_ERROR_NOACCESS); goto out; }
        total++;
        if (*p) { entry++; continue; }
        if (!entry) break;
        entry = 0;
    }
    uint8_t *raw = read_guest(mem, ab, total);
    if (!raw) goto out;
    w = malloc(total * sizeof *w);
    if (!w) {
        free(raw);
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        goto out;
    }
    for (uint32_t i = 0; i < total; i++) w[i] = sb_decode(&cp_1252, raw[i]);
    free(raw);
    uint32_t slot = W_BLOCKS_MAX;
    for (uint32_t i = 0; i < W_BLOCKS_MAX; i++)
        if (!g_wblocks[i].addr) { slot = i; break; }
    uint32_t heap = d2r_GetProcessHeap(mem);
    uint32_t blk = (slot < W_BLOCKS_MAX && heap)
        ? d2r_HeapAlloc(mem, heap, D2R_HEAP_ZERO_MEMORY, total * 2u) : 0;
    if (!blk) {
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        goto out;
    }
    uint8_t *bytes = malloc(total * 2u);
    if (!bytes) {
        d2r_HeapFree(mem, heap, 0, blk);
        set_err(D2R_ERROR_NOT_ENOUGH_MEMORY);
        goto out;
    }
    put_units16(bytes, w, total);
    write_guest(mem, blk, bytes, total * 2u);
    free(bytes);
    g_wblocks[slot].mem = mem;
    g_wblocks[slot].addr = blk;
    result = blk;
out:
    free(w);
    if (ab && !was_out) (void)d2r_FreeEnvironmentStringsA(mem, ab);
    pthread_mutex_unlock(&g_mu);
    return result;
}

int d2r_k32t_FreeEnvironmentStringsW(d2r_memory *mem, uint32_t block) {
    int rc = 0;
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; block && i < W_BLOCKS_MAX; i++) {
        if (g_wblocks[i].addr == block && g_wblocks[i].mem == mem) {
            uint32_t heap = d2r_GetProcessHeap(mem);
            rc = heap ? d2r_HeapFree(mem, heap, 0, block) : 0;
            g_wblocks[i].addr = 0;
            g_wblocks[i].mem = NULL;
            break;
        }
    }
    if (!rc) set_err(D2R_ERROR_INVALID_PARAMETER);
    pthread_mutex_unlock(&g_mu);
    return rc ? 1 : 0;
}

/* ------------------------------------------------------------------------- */
/* Registered shims (guest stack dwords -> d2r_k32t_*)                        */
/* ------------------------------------------------------------------------- */

#define SHIM(name) static uint32_t sh_##name(d2r_cpu *c, const uint32_t *a)
#define UNUSED_ARGS (void)a
#define UNUSED_CPU (void)c

SHIM(GetCommandLineA) {
    UNUSED_ARGS;
    return d2r_GetCommandLineA(c->mem);
}
SHIM(GetEnvironmentStringsA) { UNUSED_ARGS; return d2r_k32t_GetEnvironmentStringsA(c->mem); }
SHIM(GetEnvironmentStringsW) { UNUSED_ARGS; return d2r_k32t_GetEnvironmentStringsW(c->mem); }
SHIM(FreeEnvironmentStringsA) { return (uint32_t)d2r_k32t_FreeEnvironmentStringsA(c->mem, a[0]); }
SHIM(FreeEnvironmentStringsW) { return (uint32_t)d2r_k32t_FreeEnvironmentStringsW(c->mem, a[0]); }
SHIM(GetACP) { UNUSED_CPU; UNUSED_ARGS; return d2r_k32t_GetACP(); }
SHIM(GetOEMCP) { UNUSED_CPU; UNUSED_ARGS; return d2r_k32t_GetOEMCP(); }
SHIM(IsValidCodePage) { UNUSED_CPU; return (uint32_t)d2r_k32t_IsValidCodePage(a[0]); }
SHIM(GetCPInfo) { return (uint32_t)d2r_k32t_GetCPInfo(c->mem, a[0], a[1]); }
SHIM(MultiByteToWideChar) {
    return (uint32_t)d2r_k32t_MultiByteToWideChar(c->mem, a[0], a[1], a[2],
                                                  (int32_t)a[3], a[4],
                                                  (int32_t)a[5]);
}
SHIM(WideCharToMultiByte) {
    return (uint32_t)d2r_k32t_WideCharToMultiByte(c->mem, a[0], a[1], a[2],
                                                  (int32_t)a[3], a[4],
                                                  (int32_t)a[5], a[6], a[7]);
}
SHIM(GetLangID) { UNUSED_CPU; UNUSED_ARGS; return D2R_K32T_LCID_EN_US; }
SHIM(GetLocaleInfoA) {
    return (uint32_t)d2r_k32t_GetLocaleInfo(c->mem, a[0], a[1], a[2],
                                            (int32_t)a[3], 0);
}
SHIM(GetLocaleInfoW) {
    return (uint32_t)d2r_k32t_GetLocaleInfo(c->mem, a[0], a[1], a[2],
                                            (int32_t)a[3], 1);
}
SHIM(IsValidLocale) { UNUSED_CPU; return (uint32_t)d2r_k32t_IsValidLocale(a[0], a[1]); }
SHIM(EnumSystemLocalesA) { return (uint32_t)d2r_k32t_EnumSystemLocalesA(c, a[0], a[1]); }
SHIM(LCMapStringA) {
    return (uint32_t)d2r_k32t_LCMapString(c->mem, a[0], a[1], a[2],
                                          (int32_t)a[3], a[4], (int32_t)a[5], 0);
}
SHIM(LCMapStringW) {
    return (uint32_t)d2r_k32t_LCMapString(c->mem, a[0], a[1], a[2],
                                          (int32_t)a[3], a[4], (int32_t)a[5], 1);
}
SHIM(GetStringTypeA) {
    return (uint32_t)d2r_k32t_GetStringType(c->mem, a[0], a[1], a[2],
                                            (int32_t)a[3], a[4], 0);
}
SHIM(GetStringTypeW) {
    return (uint32_t)d2r_k32t_GetStringType(c->mem, 0, a[0], a[1],
                                            (int32_t)a[2], a[3], 1);
}
SHIM(CompareStringA) {
    return (uint32_t)d2r_k32t_CompareString(c->mem, a[0], a[1], a[2],
                                            (int32_t)a[3], a[4],
                                            (int32_t)a[5], 0);
}
SHIM(CompareStringW) {
    return (uint32_t)d2r_k32t_CompareString(c->mem, a[0], a[1], a[2],
                                            (int32_t)a[3], a[4],
                                            (int32_t)a[5], 1);
}
SHIM(lstrlenA) { return (uint32_t)d2r_k32t_lstrlenA(c->mem, a[0]); }
SHIM(GetLastError) { UNUSED_CPU; UNUSED_ARGS; return d2r_GetLastError(); }
SHIM(SetLastError) { UNUSED_CPU; d2r_SetLastError(a[0]); return 0; }

/* nargs = stack dwords = metadata/win32-import-contracts.json stack_bytes/4 */
static const struct {
    const char *name;
    d2r_shim_fn fn;
    uint32_t    nargs;
} g_entries[] = {
    {"GetCommandLineA", sh_GetCommandLineA, 0},
    {"GetEnvironmentStrings", sh_GetEnvironmentStringsA, 0},
    {"GetEnvironmentStringsW", sh_GetEnvironmentStringsW, 0},
    {"FreeEnvironmentStringsA", sh_FreeEnvironmentStringsA, 1},
    {"FreeEnvironmentStringsW", sh_FreeEnvironmentStringsW, 1},
    {"GetACP", sh_GetACP, 0},
    {"GetOEMCP", sh_GetOEMCP, 0},
    {"IsValidCodePage", sh_IsValidCodePage, 1},
    {"GetCPInfo", sh_GetCPInfo, 2},
    {"MultiByteToWideChar", sh_MultiByteToWideChar, 6},
    {"WideCharToMultiByte", sh_WideCharToMultiByte, 8},
    {"GetUserDefaultLangID", sh_GetLangID, 0},
    {"GetSystemDefaultLangID", sh_GetLangID, 0},
    {"GetUserDefaultLCID", sh_GetLangID, 0},
    {"GetSystemDefaultLCID", sh_GetLangID, 0},
    {"GetLocaleInfoA", sh_GetLocaleInfoA, 4},
    {"GetLocaleInfoW", sh_GetLocaleInfoW, 4},
    {"IsValidLocale", sh_IsValidLocale, 2},
    {"EnumSystemLocalesA", sh_EnumSystemLocalesA, 2},
    {"LCMapStringA", sh_LCMapStringA, 6},
    {"LCMapStringW", sh_LCMapStringW, 6},
    {"GetStringTypeA", sh_GetStringTypeA, 5},
    {"GetStringTypeW", sh_GetStringTypeW, 4},
    {"CompareStringA", sh_CompareStringA, 6},
    {"CompareStringW", sh_CompareStringW, 6},
    {"lstrlenA", sh_lstrlenA, 1},
    {"GetLastError", sh_GetLastError, 0},
    {"SetLastError", sh_SetLastError, 1},
};
#define N_ENTRIES (sizeof g_entries / sizeof g_entries[0])

uint32_t d2r_kernel32_text_count(void) { return (uint32_t)N_ENTRIES; }

int d2r_kernel32_text_describe(uint32_t i, const char **name,
                               uint32_t *nargs, d2r_conv *conv) {
    if (i >= N_ENTRIES) return -1;
    if (name) *name = g_entries[i].name;
    if (nargs) *nargs = g_entries[i].nargs;
    if (conv) *conv = D2R_CONV_STDCALL;
    return 0;
}

int d2r_register_kernel32_text(void) {
    for (size_t i = 0; i < N_ENTRIES; i++)
        if (d2r_register_shim_ex("KERNEL32.dll", g_entries[i].name,
                                 g_entries[i].fn, g_entries[i].nargs,
                                 D2R_CONV_STDCALL, "kernel32_text",
                                 "command-line/environment/code-page/locale "
                                 "boot text served from the fixed proto "
                                 "state (BOOT.md bring-up contract)",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    return 0;
}
