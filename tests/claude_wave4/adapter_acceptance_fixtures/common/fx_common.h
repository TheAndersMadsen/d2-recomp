/* fx_common.h — helpers for the synthetic adapter fixtures. Independently
 * authored test code; implements nothing of the original game. */
#ifndef FX_COMMON_H
#define FX_COMMON_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"

static inline d2r_memory *fx_mem(void) { return d2r_dispatch_memory(); }
static inline void fx_put8(uint32_t a, uint8_t v) { d2r_store8(fx_mem(), a, v, 0); }
static inline void fx_put16(uint32_t a, uint16_t v) { d2r_store16(fx_mem(), a, v, 0); }
static inline void fx_put32(uint32_t a, uint32_t v) { d2r_store32(fx_mem(), a, v, 0); }
static inline uint8_t fx_get8(uint32_t a) { return d2r_load8(fx_mem(), a, 0); }
static inline uint32_t fx_get32(uint32_t a) { return d2r_load32(fx_mem(), a, 0); }
static inline void fx_zero(uint32_t a, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) fx_put8(a + i, 0);
}

typedef uint32_t (*fx_argfn)(void *ctx, uint32_t i);

/* wsprintf subset: %d %i %u %x %X %c %s with `-`/`0` flags and a width. */
static inline uint32_t fx_format(uint32_t out, uint32_t fmt, fx_argfn arg, void *ctx) {
    uint32_t o = 0, ai = 0;
    for (uint32_t f = fmt; fx_get8(f); f++) {
        uint8_t ch = fx_get8(f);
        if (ch != '%') { fx_put8(out + o++, ch); continue; }
        int left = 0, zero = 0;
        uint32_t width = 0;
        for (;; f++) {
            ch = fx_get8(f + 1);
            if (ch == '-') left = 1;
            else if (ch == '0') zero = 1;
            else break;
        }
        for (; (ch = fx_get8(f + 1)) >= '0' && ch <= '9'; f++) width = width * 10 + (uint32_t)(ch - '0');
        f++;
        ch = fx_get8(f);
        char tmp[16];
        uint32_t n = 0;
        if (ch == 'd' || ch == 'i' || ch == 'u' || ch == 'x' || ch == 'X') {
            uint32_t v = arg(ctx, ai++);
            int neg = (ch == 'd' || ch == 'i') && (int32_t)v < 0;
            uint32_t u = neg ? 0u - v : v, base = (ch == 'x' || ch == 'X') ? 16u : 10u;
            char rev[16];
            uint32_t r = 0;
            do {
                uint32_t dgt = u % base;
                rev[r++] = (char)(dgt < 10 ? '0' + dgt : (ch == 'X' ? 'A' : 'a') + dgt - 10);
                u /= base;
            } while (u);
            if (neg) tmp[n++] = '-';
            while (r) tmp[n++] = rev[--r];
        } else if (ch == 'c') {
            tmp[n++] = (char)arg(ctx, ai++);
        } else if (ch == 's') {
            uint32_t p = arg(ctx, ai++), len = 0;
            while (fx_get8(p + len)) len++;
            for (uint32_t pad = len < width && !left ? width - len : 0; pad; pad--) fx_put8(out + o++, ' ');
            for (uint32_t i = 0; i < len; i++) fx_put8(out + o++, fx_get8(p + i));
            for (uint32_t pad = len < width && left ? width - len : 0; pad; pad--) fx_put8(out + o++, ' ');
            continue;
        } else { fx_put8(out + o++, ch); continue; }
        uint32_t pad = n < width ? width - n : 0;
        if (!left) for (uint32_t i = 0; i < pad; i++) fx_put8(out + o++, zero ? '0' : ' ');
        for (uint32_t i = 0; i < n; i++) fx_put8(out + o++, (uint8_t)tmp[i]);
        if (left) for (uint32_t i = 0; i < pad; i++) fx_put8(out + o++, ' ');
    }
    fx_put8(out + o, 0);
    return o;
}

#endif
