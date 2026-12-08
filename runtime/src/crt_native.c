/* Independently implemented C semantics over the guest address space.
 * Addresses and compatibility constraints: docs/reversing/CRT.md. */
#include "d2r/crt_native.h"
#include <limits.h>
#include <stddef.h>
#include <string.h>

#define CRT_LOCALE_CHANGED 0x00966024u
#define CRT_CTYPE_POINTER  0x00746230u
#define FORMAT_LIMIT 4096u

static uint32_t reg32(const d2r_cpu *c, uint32_t r) {
    return (uint32_t)d2r_le_get(c->reg + r, 4);
}
static uint32_t arg(d2r_cpu *c, uint32_t n) {
    return d2r_load32(c->mem, reg32(c, D2R_REG_ESP) + 4u + n * 4u,
                      reg32(c, D2R_REG_EIP));
}
static uint32_t unit(d2r_cpu *c, uint32_t p, uint32_t width) {
    return width == 1 ? d2r_load8(c->mem, p, reg32(c, D2R_REG_EIP)) :
                       d2r_load16(c->mem, p, reg32(c, D2R_REG_EIP));
}
static void put(d2r_cpu *c, uint32_t p, uint32_t v, uint32_t width) {
    if (width == 1) d2r_store8(c->mem, p, (uint8_t)v, reg32(c, D2R_REG_EIP));
    else d2r_store16(c->mem, p, (uint16_t)v, reg32(c, D2R_REG_EIP));
}
static uint32_t length(d2r_cpu *c, uint32_t p, uint32_t n, uint32_t width) {
    uint32_t i = 0;
    while (i < n) {
        if (width == 1) {
            uint32_t at = p + i, chunk = 4096u - (at & 4095u);
            if (chunk > n - i) chunk = n - i;
            const uint8_t *host = d2r_mem_host_ptr(c->mem, at, chunk);
            if (host) {
                const uint8_t *end = memchr(host, 0, chunk);
                if (end) return i + (uint32_t)(end - host);
                i += chunk; continue;
            }
        }
        if (!unit(c, p + i * width, width)) break;
        ++i;
    }
    return i;
}
static uint32_t fold(uint32_t x) {
    return x >= 'A' && x <= 'Z' ? x + ('a' - 'A') : x;
}
static int c_locale(d2r_cpu *c) {
    const void *p = d2r_mem_host_ptr(c->mem, CRT_LOCALE_CHANGED, 4);
    return p && d2r_le_get(p, 4) == 0;
}
static uint32_t compare(d2r_cpu *c, uint32_t a, uint32_t b, uint32_t n,
                         uint32_t width, int sign_only, int insensitive) {
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t x = unit(c, a + i * width, width);
        uint32_t y = unit(c, b + i * width, width);
        if (insensitive) { x = fold(x); y = fold(y); }
        if (x != y) return sign_only ? (x < y ? UINT32_MAX : 1) : x - y;
        if (!x) break;
    }
    return 0;
}
static uint32_t copy_string(d2r_cpu *c, uint32_t dst, uint32_t src,
                            uint32_t n, uint32_t width, int pad) {
    uint32_t i = 0, ch = 1;
    while (i < n) {
        if (ch) ch = unit(c, src + i * width, width);
        put(c, dst + i * width, ch, width);
        ++i;
        if (!ch && !pad) break;
    }
    return dst;
}
static uint32_t find_char(d2r_cpu *c, uint32_t p, uint32_t ch,
                           uint32_t width, int last) {
    uint32_t found = 0;
    ch &= width == 1 ? 255u : 65535u;
    for (;;) {
        uint32_t x = unit(c, p, width);
        if (x == ch) { found = p; if (!last) return p; }
        if (!x) return found;
        p += width;
    }
}
static uint32_t span(d2r_cpu *c, uint32_t s, uint32_t set, int reject) {
    uint8_t members[256] = {0};
    uint32_t ch, i = 0;
    while ((ch = unit(c, set++, 1)) != 0) members[ch] = 1;
    while ((ch = unit(c, s + i, 1)) != 0 && members[ch] != reject) ++i;
    return i;
}
static int parse_integer(d2r_cpu *c, uint32_t s, uint32_t end,
                         uint32_t base, int unsig, uint32_t *result) {
    if (!s || (base != 0 && (base < 2 || base > 36)) || !c_locale(c)) return 0;
    uint32_t p = s, ch, neg = 0, value = 0, digits = 0;
    while ((ch = unit(c, p, 1)) == ' ' || (ch >= 9 && ch <= 13)) ++p;
    if (ch == '-' || ch == '+') { neg = ch == '-'; ch = unit(c, ++p, 1); }
    if ((base == 0 || base == 16) && ch == '0' &&
        (unit(c, p + 1, 1) == 'x' || unit(c, p + 1, 1) == 'X')) {
        base = 16; p += 2;
    } else if (!base) base = ch == '0' ? 8 : 10;
    uint32_t limit = unsig ? UINT32_MAX : (neg ? 0x80000000u : 0x7fffffffu);
    for (;;) {
        ch = fold(unit(c, p, 1));
        uint32_t d = ch >= '0' && ch <= '9' ? ch - '0' :
                     ch >= 'a' && ch <= 'z' ? ch - 'a' + 10 : UINT32_MAX;
        if (d >= base) break;
        if (value > (limit - d) / base) return 0; /* lifted sets guest errno */
        value = value * base + d;
        ++p; ++digits;
    }
    *result = neg ? 0u - value : value;
    if (end) d2r_store32(c->mem, end, digits ? p : s, reg32(c, D2R_REG_EIP));
    return 1;
}

typedef struct output { uint8_t bytes[FORMAT_LIMIT]; uint32_t used; } output;
static int emit(output *o, uint32_t ch, uint32_t n) {
    if (n > FORMAT_LIMIT - o->used) return 0;
    memset(o->bytes + o->used, (int)ch, n); o->used += n;
    return 1;
}
static uint32_t va32(d2r_cpu *c, uint32_t *va) {
    uint32_t v = d2r_load32(c->mem, *va, reg32(c, D2R_REG_EIP)); *va += 4;
    return v;
}
/* Build output privately before touching guest memory. Unsupported fields
 * anywhere in the format therefore leave the entire guest call untouched. */
static int format_integer(d2r_cpu *c, uint32_t fmt, uint32_t va, output *out) {
    uint32_t scanned = 0;
    while (scanned++ < FORMAT_LIMIT) {
        uint32_t ch = unit(c, fmt++, 1);
        if (!ch) return 1;
        if (ch != '%') { if (!emit(out, ch, 1)) return 0; continue; }
        int left = 0, plus = 0, blank = 0, alternate = 0, zero = 0;
        uint32_t width = 0, precision = 0;
        int has_precision = 0, bits = 32, modifier = 0;
        for (;;) {
            ch = unit(c, fmt, 1);
            if (ch == '-') left = 1;
            else if (ch == '+') plus = 1;
            else if (ch == ' ') blank = 1;
            else if (ch == '#') alternate = 1;
            else if (ch == '0') zero = 1;
            else break;
            ++fmt;
            if (++scanned > FORMAT_LIMIT) return 0;
        }
        if (ch == '*') {
            width = va32(c, &va); ++fmt;
            if (width & 0x80000000u) { left = 1; width = 0u - width; }
        } else {
            while ((ch = unit(c, fmt, 1)) >= '0' && ch <= '9') {
                if (width > FORMAT_LIMIT / 10) return 0;
                width = width * 10 + ch - '0'; ++fmt;
            }
        }
        if (width > FORMAT_LIMIT) return 0;
        if (unit(c, fmt, 1) == '.') {
            ++fmt; has_precision = 1;
            if (unit(c, fmt, 1) == '*') {
                precision = va32(c, &va); ++fmt;
                if (precision & 0x80000000u) { precision = 0; has_precision = 0; }
            } else {
                while ((ch = unit(c, fmt, 1)) >= '0' && ch <= '9') {
                    if (precision > FORMAT_LIMIT / 10) return 0;
                    precision = precision * 10 + ch - '0'; ++fmt;
                }
            }
            if (precision > FORMAT_LIMIT) return 0;
        }
        ch = unit(c, fmt, 1);
        if (ch == 'h') { modifier = 1; bits = 16; ++fmt; }
        else if (ch == 'l') { modifier = 1; ++fmt; if (unit(c, fmt, 1) == 'l') { bits = 64; ++fmt; } }
        else if (ch == 'I') {
            modifier = 1; ++fmt;
            if (unit(c, fmt, 1) == '6' && unit(c, fmt + 1, 1) == '4') bits = 64;
            else if (unit(c, fmt, 1) != '3' || unit(c, fmt + 1, 1) != '2') return 0;
            fmt += 2;
        }
        ch = unit(c, fmt++, 1);
        if (ch == '%') {
            if (left || plus || blank || alternate || zero || width || has_precision || modifier) return 0;
            if (!emit(out, '%', 1)) return 0;
        } else if (ch == 's' || ch == 'c') {
            /* Wide and length-modified character conversions stay lifted. */
            if (modifier || plus || blank || alternate || zero) return 0;
            uint32_t v = va32(c, &va), len = 1;
            static const char null_string[] = "(null)";
            if (ch == 's') {
                uint32_t max = has_precision ? precision : FORMAT_LIMIT + 1;
                len = v ? length(c, v, max, 1) : (max < 6 ? max : 6);
            }
            uint32_t pad = width > len ? width - len : 0;
            if (!left && !emit(out, ' ', pad)) return 0;
            if (len > FORMAT_LIMIT - out->used) return 0;
            for (uint32_t i = 0; i < len; ++i)
                out->bytes[out->used++] = (uint8_t)(ch == 'c' ? v :
                    v ? unit(c, v + i, 1) : (uint32_t)(uint8_t)null_string[i]);
            if (left && !emit(out, ' ', pad)) return 0;
        } else if (ch == 'd' || ch == 'i' || ch == 'u' || ch == 'x' ||
                   ch == 'X' || ch == 'o' || ch == 'p') {
            uint64_t v = va32(c, &va);
            if (bits == 64) v |= (uint64_t)va32(c, &va) << 32;
            if (bits == 16) v &= 65535u;
            int signed_decimal = ch == 'd' || ch == 'i';
            uint32_t sign = 0, radix = ch == 'o' ? 8 :
                           (ch == 'x' || ch == 'X' || ch == 'p') ? 16 : 10;
            if (signed_decimal && ((v >> (bits - 1)) & 1)) {
                sign = '-'; v = 0u - v;
                if (bits < 64) v &= (UINT64_C(1) << bits) - 1;
            } else if (signed_decimal && (plus || blank)) sign = plus ? '+' : ' ';
            if (ch == 'p') {
                if (bits != 32 || alternate || has_precision) return 0;
                has_precision = 1; precision = 8;
            }
            uint8_t digits[64]; uint32_t n = 0;
            const char *alphabet = ch == 'X' || ch == 'p' ? "0123456789ABCDEF" : "0123456789abcdef";
            uint64_t original = v;
            if (v || !has_precision || precision) {
                do { digits[n++] = (uint8_t)alphabet[v % radix]; v /= radix; } while (v);
            }
            uint32_t zeros = has_precision && precision > n ? precision - n : 0;
            uint32_t prefix = alternate && radix == 16 && original ? 2 : 0;
            if (alternate && radix == 8 && !zeros && (!n || digits[n - 1] != '0')) zeros = 1;
            uint32_t len = n + zeros + prefix + (sign != 0);
            uint32_t pad = width > len ? width - len : 0;
            if (zero && !left && !has_precision) { zeros += pad; pad = 0; }
            if (!left && !emit(out, ' ', pad)) return 0;
            if (sign && !emit(out, sign, 1)) return 0;
            if (prefix && (!emit(out, '0', 1) || !emit(out, ch, 1))) return 0;
            if (!emit(out, '0', zeros)) return 0;
            while (n) if (!emit(out, digits[--n], 1)) return 0;
            if (left && !emit(out, ' ', pad)) return 0;
        } else return 0;
    }
    return 0;
}

static const d2r_crt_override overrides[] = {
    {0x00684e97, "atol", D2R_CRT_ATOL, 1},
    {0x00684ebd, "atol_alias", D2R_CRT_ATOL, 1},
    {0x00684ef0, "memset", D2R_CRT_MEMSET, 3},
    {0x00684f6a, "sprintf", D2R_CRT_SPRINTF, 2},
    {0x006850fe, "strncmp", D2R_CRT_STRNCMP, 3},
    {0x00685500, "strrchr", D2R_CRT_STRRCHR, 2},
    {0x00685530, "memcpy", D2R_CRT_MEMCPY, 3},
    {0x00685911, "vsprintf", D2R_CRT_VSPRINTF, 3},
    {0x00685a92, "_vsnprintf", D2R_CRT_VSNPRINTF, 4},
    {0x00685d50, "strncpy", D2R_CRT_STRNCPY, 3},
    {0x00685e74, "_snprintf", D2R_CRT_SNPRINTF, 3},
    {0x00686080, "memmove", D2R_CRT_MEMMOVE, 3},
    {0x00686a29, "_stricmp", D2R_CRT_STRICMP, 2},
    {0x006880ee, "tolower", D2R_CRT_TOLOWER, 1},
    {0x00688235, "toupper", D2R_CRT_TOUPPER, 1},
    {0x0068842f, "_strnicmp", D2R_CRT_STRNICMP, 3},
    {0x00688b5d, "strtol", D2R_CRT_STRTOL, 3},
    {0x00688ba1, "strtoul", D2R_CRT_STRTOUL, 3},
    {0x00688d80, "strpbrk", D2R_CRT_STRPBRK, 2},
    {0x00689195, "isalpha", D2R_CRT_ISALPHA, 1},
    {0x006892ff, "isdigit", D2R_CRT_ISDIGIT, 1},
    {0x006893f6, "isspace", D2R_CRT_ISSPACE, 1},
    {0x006894eb, "isalnum", D2R_CRT_ISALNUM, 1},
    {0x00689ac0, "strncat", D2R_CRT_STRNCAT, 3},
    {0x00689e90, "_strrev", D2R_CRT_STRREV, 1},
    {0x0068a788, "bsearch", D2R_CRT_BSEARCH, 5},
    {0x0068af70, "strcspn", D2R_CRT_STRCSPN, 2},
    {0x00694a61, "memcpy_s", D2R_CRT_MEMCPY_S, 4},
    {0x00694c30, "strlen", D2R_CRT_STRLEN, 1},
    {0x00697fc0, "strcmp", D2R_CRT_STRCMP, 2},
    {0x00698801, "strcpy_s", D2R_CRT_STRCPY_S, 3},
    {0x00698866, "strnlen", D2R_CRT_STRNLEN, 2},
    {0x0069b202, "strcat_s", D2R_CRT_STRCAT_S, 3},
    {0x0069b273, "strncpy_s", D2R_CRT_STRNCPY_S, 4}
};
const d2r_crt_override *d2r_crt_native_overrides(uint32_t *n) {
    if (n) *n = (uint32_t)(sizeof overrides / sizeof *overrides);
    return overrides;
}
int d2r_crt_native_try(d2r_cpu *c, uint32_t address, const d2r_crt_services *svc) {
    /* A stopped call is handled, never a request to run lifted fallback. */
    if (d2r_guest_stopped(c)) return 1;
    uint32_t lo = 0, hi = (uint32_t)(sizeof overrides / sizeof *overrides);
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (overrides[mid].address < address) lo = mid + 1;
        else hi = mid;
    }
    if (lo == sizeof overrides / sizeof *overrides || overrides[lo].address != address) return 0;
    return d2r_crt_native_call(c, overrides[lo].operation, svc);
}

int d2r_crt_native_call(d2r_cpu *c, d2r_crt_op op, const d2r_crt_services *svc) {
    if (d2r_guest_stopped(c)) return 1;
    if (!c || !c->mem || op < D2R_CRT_MEMCPY || op > D2R_CRT_STRNCPY_S) return 0;
    uint32_t a = arg(c, 0), b = 0, n = 0, result = 0, w = 1;
    uint32_t esp = reg32(c, D2R_REG_ESP), pc = reg32(c, D2R_REG_EIP);
    switch (op) {
    case D2R_CRT_MEMCPY: case D2R_CRT_MEMMOVE:
        b = arg(c, 1); n = arg(c, 2);
        d2r_copy(c->mem, a, b, n, pc); result = a; break;
    case D2R_CRT_MEMSET:
        b = arg(c, 1) & 255; n = arg(c, 2);
        for (uint32_t i = 0; i < n;) {
            if (n - i >= 4) { d2r_store32(c->mem, a + i, b * 0x01010101u, pc); i += 4; }
            else { put(c, a + i, b, 1); ++i; }
        }
        result = a; break;
    case D2R_CRT_MEMCMP:
        b = arg(c, 1); n = arg(c, 2);
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t x = unit(c, a + i, 1), y = unit(c, b + i, 1);
            if (x != y) { result = x < y ? UINT32_MAX : 1; break; }
        } break;
    case D2R_CRT_MEMCHR:
        b = arg(c, 1) & 255; n = arg(c, 2);
        for (uint32_t i = 0; i < n; ++i)
            if (unit(c, a + i, 1) == b) { result = a + i; break; }
        break;
    case D2R_CRT_WCSLEN: w = 2; /* fall through */
    case D2R_CRT_STRLEN: result = length(c, a, UINT32_MAX, w); break;
    case D2R_CRT_STRNLEN: result = length(c, a, arg(c, 1), 1); break;
    case D2R_CRT_WCSCMP: case D2R_CRT_WCSNCMP: w = 2; /* fall through */
    case D2R_CRT_STRCMP: case D2R_CRT_STRNCMP:
        n = op == D2R_CRT_STRNCMP || op == D2R_CRT_WCSNCMP ? arg(c, 2) : UINT32_MAX;
        result = compare(c, a, arg(c, 1), n, w, op != D2R_CRT_STRNCMP, 0); break;
    case D2R_CRT_WCSCPY: case D2R_CRT_WCSNCPY: w = 2; /* fall through */
    case D2R_CRT_STRCPY: case D2R_CRT_STRNCPY:
        n = op == D2R_CRT_STRNCPY || op == D2R_CRT_WCSNCPY ? arg(c, 2) : UINT32_MAX;
        result = copy_string(c, a, arg(c, 1), n, w,
                            op == D2R_CRT_STRNCPY || op == D2R_CRT_WCSNCPY); break;
    case D2R_CRT_STRCAT: case D2R_CRT_STRNCAT: {
        b = a + length(c, a, UINT32_MAX, 1);
        n = op == D2R_CRT_STRNCAT ? arg(c, 2) : UINT32_MAX;
        uint32_t src = arg(c, 1), i = 0, ch;
        while (i < n && (ch = unit(c, src + i, 1)) != 0) { put(c, b + i, ch, 1); ++i; }
        put(c, b + i, 0, 1); result = a; break;
    }
    case D2R_CRT_WCSCHR: case D2R_CRT_WCSRCHR: w = 2; /* fall through */
    case D2R_CRT_STRCHR: case D2R_CRT_STRRCHR:
        result = find_char(c, a, arg(c, 1), w, op == D2R_CRT_STRRCHR || op == D2R_CRT_WCSRCHR); break;
    case D2R_CRT_STRSPN: case D2R_CRT_STRCSPN: case D2R_CRT_STRPBRK:
        n = span(c, a, arg(c, 1), op != D2R_CRT_STRSPN);
        result = op == D2R_CRT_STRPBRK ? (unit(c, a + n, 1) ? a + n : 0) : n; break;
    case D2R_CRT_STRSTR:
        b = arg(c, 1); n = length(c, b, UINT32_MAX, 1);
        if (!n) result = a;
        else for (; unit(c, a, 1); ++a)
            if (!compare(c, a, b, n, 1, 0, 0)) { result = a; break; }
        break;
    case D2R_CRT_STRREV:
        n = length(c, a, UINT32_MAX, 1);
        for (uint32_t i = 0; i < n / 2; ++i) {
            b = unit(c, a + i, 1); put(c, a + i, unit(c, a + n - i - 1, 1), 1);
            put(c, a + n - i - 1, b, 1);
        } result = a; break;
    case D2R_CRT_TOLOWER: case D2R_CRT_TOUPPER:
        if (!c_locale(c)) return 0;
        result = op == D2R_CRT_TOLOWER ? fold(a) : (a >= 'a' && a <= 'z' ? a - 32 : a); break;
    case D2R_CRT_ISALPHA: case D2R_CRT_ISDIGIT: case D2R_CRT_ISSPACE: case D2R_CRT_ISALNUM: {
        if (!c_locale(c) || (a > 255 && a != UINT32_MAX)) return 0;
        const void *p = d2r_mem_host_ptr(c->mem, CRT_CTYPE_POINTER, 4);
        if (!p) return 0;
        b = (uint32_t)d2r_le_get(p, 4);
        n = op == D2R_CRT_ISALPHA ? 0x103 : op == D2R_CRT_ISDIGIT ? 4 : op == D2R_CRT_ISSPACE ? 8 : 0x107;
        result = d2r_load16(c->mem, b + a * 2, pc) & n; break;
    }
    case D2R_CRT_STRICMP: case D2R_CRT_STRNICMP:
        b = arg(c, 1); n = op == D2R_CRT_STRNICMP ? arg(c, 2) : UINT32_MAX;
        if (!c_locale(c) || !a || !b || (op == D2R_CRT_STRNICMP && n > INT32_MAX)) return 0;
        result = compare(c, a, b, n, 1, 0, 1); break;
    case D2R_CRT_ATOL: case D2R_CRT_STRTOL: case D2R_CRT_STRTOUL:
        b = op == D2R_CRT_ATOL ? 0 : arg(c, 1);
        n = op == D2R_CRT_ATOL ? 10 : arg(c, 2);
        if (!parse_integer(c, a, b, n, op == D2R_CRT_STRTOUL, &result)) return 0;
        break;
    case D2R_CRT_SPRINTF: case D2R_CRT_VSPRINTF: case D2R_CRT_SNPRINTF: case D2R_CRT_VSNPRINTF: {
        int bounded = op == D2R_CRT_SNPRINTF || op == D2R_CRT_VSNPRINTF;
        n = bounded ? arg(c, 1) : UINT32_MAX;
        b = arg(c, bounded ? 2 : 1);
        uint32_t va = op == D2R_CRT_VSPRINTF ? arg(c, 2) :
                      op == D2R_CRT_VSNPRINTF ? arg(c, 3) : esp + (bounded ? 16 : 12);
        if (!b || (!a && (!bounded || n)) || !c_locale(c)) return 0;
        output out = {{0}, 0};
        if (!format_integer(c, b, va, &out)) return 0;
        if (bounded && a && out.used >= n) return 0; /* guest ERANGE via _flsbuf */
        uint32_t count = out.used < n ? out.used : n;
        for (uint32_t i = 0; i < count; ++i) put(c, a + i, out.bytes[i], 1);
        if (a && out.used < n) put(c, a + out.used, 0, 1);
        result = bounded && a && out.used > n ? UINT32_MAX : out.used;
        break;
    }
    case D2R_CRT_MEMCPY_S:
        b = arg(c, 2); n = arg(c, 3);
        if (n && (!a || !b || n > arg(c, 1))) return 0;
        d2r_copy(c->mem, a, b, n, pc); break;
    case D2R_CRT_STRCPY_S: case D2R_CRT_STRCAT_S: case D2R_CRT_STRNCPY_S: {
        uint32_t capacity = arg(c, 1), src = arg(c, 2), offset = 0;
        n = op == D2R_CRT_STRNCPY_S ? arg(c, 3) : UINT32_MAX;
        if (op == D2R_CRT_STRNCPY_S && !n && !a && !capacity) break;
        if (!a || !capacity || (!src && n)) return 0;
        if (op == D2R_CRT_STRCAT_S) {
            offset = length(c, a, capacity, 1);
            if (offset == capacity) return 0;
        }
        uint32_t room = capacity - offset, bound = n < room ? n : room;
        uint32_t len = length(c, src, bound, 1);
        if (len == room) {
            if (op != D2R_CRT_STRNCPY_S || n != UINT32_MAX) return 0;
            len = room - 1; result = 80; /* MSVC STRUNCATE, no errno update */
        }
        for (uint32_t i = 0; i < len; ++i) put(c, a + offset + i, unit(c, src + i, 1), 1);
        put(c, a + offset + len, 0, 1); break;
    }
    case D2R_CRT_BSEARCH: {
        b = arg(c, 1); n = arg(c, 2);
        uint32_t size = arg(c, 3), cmp = arg(c, 4);
        if (!svc || !svc->call_guest || (!b && n) || !size || !cmp ||
            (uint64_t)b + (uint64_t)n * size > UINT64_C(0x100000000)) return 0;
        while (n) {
            if (d2r_guest_stopped(c)) return 1;
            uint32_t mid = (n - 1) / 2, at = b + mid * size, av[2] = {a, at};
            uint32_t v = svc->call_guest(c, cmp, av, 2);
            /* Cooperative services consume d2r_call_guest_ex's outcome and
             * retain the sticky session stop. The legacy EAX return has no
             * meaning on STOPPED: do not compare it, retry, or emulate RET. */
            if (d2r_guest_stopped(c)) return 1;
            if (!v) { result = at; break; }
            if (v & 0x80000000u) n = mid;
            else { b = at + size; n -= mid + 1; }
        } break;
    }
    }
    if (d2r_guest_stopped(c)) return 1;
    uint32_t ret = d2r_load32(c->mem, esp, pc);
    d2r_le_put(c->reg + D2R_REG_EAX, 4, result);
    d2r_le_put(c->reg + D2R_REG_EIP, 4, ret);
    d2r_le_put(c->reg + D2R_REG_ESP, 4, esp + 4);
    return 1;
}

/* Predicate wrappers for generated direct calls; preserve lifted fallback. */
int d2r_crtn_atol(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_ATOL, NULL); }
int d2r_crtn_atol_alias(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_ATOL, NULL); }
int d2r_crtn_memset(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_MEMSET, NULL); }
int d2r_crtn_sprintf(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_SPRINTF, NULL); }
int d2r_crtn_strncmp(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRNCMP, NULL); }
int d2r_crtn_strrchr(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRRCHR, NULL); }
int d2r_crtn_memcpy(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_MEMCPY, NULL); }
int d2r_crtn_vsprintf(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_VSPRINTF, NULL); }
int d2r_crtn_vsnprintf(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_VSNPRINTF, NULL); }
int d2r_crtn_strncpy(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRNCPY, NULL); }
int d2r_crtn_snprintf(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_SNPRINTF, NULL); }
int d2r_crtn_memmove(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_MEMMOVE, NULL); }
int d2r_crtn_stricmp(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRICMP, NULL); }
int d2r_crtn_tolower(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_TOLOWER, NULL); }
int d2r_crtn_toupper(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_TOUPPER, NULL); }
int d2r_crtn_strnicmp(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRNICMP, NULL); }
int d2r_crtn_strtol(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRTOL, NULL); }
int d2r_crtn_strtoul(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRTOUL, NULL); }
int d2r_crtn_strpbrk(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRPBRK, NULL); }
int d2r_crtn_isalpha(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_ISALPHA, NULL); }
int d2r_crtn_isdigit(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_ISDIGIT, NULL); }
int d2r_crtn_isspace(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_ISSPACE, NULL); }
int d2r_crtn_isalnum(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_ISALNUM, NULL); }
int d2r_crtn_strncat(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRNCAT, NULL); }
int d2r_crtn_strrev(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRREV, NULL); }
int d2r_crtn_strcspn(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRCSPN, NULL); }
int d2r_crtn_memcpy_s(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_MEMCPY_S, NULL); }
int d2r_crtn_strlen(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRLEN, NULL); }
int d2r_crtn_strcmp(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRCMP, NULL); }
int d2r_crtn_strcpy_s(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRCPY_S, NULL); }
int d2r_crtn_strnlen(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRNLEN, NULL); }
int d2r_crtn_strcat_s(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRCAT_S, NULL); }
int d2r_crtn_strncpy_s(d2r_cpu *c) { return d2r_crt_native_call(c, D2R_CRT_STRNCPY_S, NULL); }
