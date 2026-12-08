/* fp80.c — exact x87 80-bit extended arithmetic in integer software.
 *
 * Independently written for d2-recomp (see docs/reversing/FP80.md). All
 * values are computed with uint64_t / unsigned __int128 only; the host FPU,
 * host fenv and host long double are never consulted.
 *
 * Internal finite form: (sign, e, m) with value = m * 2^(e - 127), where m
 * is a 128-bit unsigned significand. When m is normalized (bit 127 set) the
 * value lies in [2^e, 2^(e+1)), i.e. e is the unbiased exponent. Every
 * rounding — extended with any PC, binary64, binary32 — goes through one
 * routine, d2r_fp80_round_core(), parameterized by precision and exponent
 * range, so there is exactly one rounding step per operation.
 */
#include "d2r/fp80.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

typedef unsigned __int128 u128;

#define SIG_J     0x8000000000000000ull
#define SIG_QUIET 0x4000000000000000ull
#define EXT_EMIN  (-16382)
#define EXT_EMAX  16383

typedef struct {
    int prec;          /* significand bits kept       */
    int32_t emin, emax; /* unbiased normal exponent range */
} fmt;

typedef struct {
    int inf;   /* overflowed to infinity                         */
    int32_t e; /* exponent (meaningful when m != 0)              */
    u128 m;    /* rounded; only the top prec bits can be nonzero */
} rounded;

static void set_flags(uint32_t *flags, uint32_t f) {
    if (flags) *flags |= f;
}

static int clz128(u128 m) {
    uint64_t hi = (uint64_t)(m >> 64), lo = (uint64_t)m;
    if (hi) return __builtin_clzll(hi);
    return 64 + __builtin_clzll(lo); /* caller guarantees m != 0 */
}

/* Shift right by n >= 0, ORing every discarded bit into bit 0. */
static u128 shr_sticky(u128 m, int32_t n) {
    if (n <= 0) return m;
    if (n >= 128) return m != 0;
    u128 lost = m & (((u128)1 << n) - 1);
    return (m >> n) | (lost != 0);
}

/* Would rounding m (bit 127 set or not) at prec bits increment it? */
static int round_increments(u128 m, int prec, int rc, int sign) {
    int drop = 128 - prec;
    u128 mask = ((u128)1 << drop) - 1;
    u128 lower = m & mask, half = (u128)1 << (drop - 1);
    if (!lower) return 0;
    switch (rc) {
    case D2R_FP80_RC_NEAREST:
        return lower > half || (lower == half && ((m >> drop) & 1));
    case D2R_FP80_RC_DOWN: return sign;
    case D2R_FP80_RC_UP:   return !sign;
    default:               return 0;
    }
}

/* The single rounding step. m may be unnormalized; sticky information must
 * already be ORed into bits below the rounding point (bit 0 always is,
 * because prec <= 64). Raises PE/UE/OE/C1 per the masked x87 response.
 * Tininess follows Intel SDM rev093 Vol.1 4.9.1.5 and 8.5.5: round at
 * destination precision with unbounded exponent before testing tininess. */
static rounded round_core(int sign, int32_t e, u128 m, fmt f, int rc,
                          uint32_t *flags) {
    rounded r = {0, 0, 0};
    if (m == 0) return r;
    int n = clz128(m);
    m <<= n;
    e -= n;

    int tiny = e < f.emin - 1 ||
               (e == f.emin - 1 &&
                !(round_increments(m, f.prec, rc, sign) &&
                  (m >> (128 - f.prec)) ==
                      (((u128)1 << f.prec) - 1)));
    if (e < f.emin) {
        m = shr_sticky(m, f.emin - e);
        e = f.emin;
    }

    int drop = 128 - f.prec;
    u128 mask = ((u128)1 << drop) - 1;
    int inexact = (m & mask) != 0;
    int inc = round_increments(m, f.prec, rc, sign);
    m &= ~mask;
    if (inc) {
        m += mask + 1;
        if (m == 0) { /* carried out of bit 127 */
            m = (u128)1 << 127;
            e += 1;
        }
    }
    if ((m >> 127) && e > f.emax) {
        int to_inf = rc == D2R_FP80_RC_NEAREST ||
                     (rc == D2R_FP80_RC_UP && !sign) ||
                     (rc == D2R_FP80_RC_DOWN && sign);
        set_flags(flags, D2R_FP80_OE | D2R_FP80_PE |
                             (to_inf ? D2R_FP80_C1 : 0));
        r.inf = to_inf;
        r.e = f.emax;
        r.m = to_inf ? 0 : ~mask; /* largest finite: prec ones at emax */
        return r;
    }
    set_flags(flags, (inexact ? D2R_FP80_PE : 0) | (inc ? D2R_FP80_C1 : 0) |
                         (tiny && inexact ? D2R_FP80_UE : 0));
    r.e = e;
    r.m = m;
    return r;
}

/* ---- bits / construction ------------------------------------------------ */

d2r_fp80 d2r_fp80_make(int sign, uint16_t biased_exp, uint64_t sig) {
    d2r_fp80 x;
    x.sig = sig;
    x.se = (uint16_t)(((sign & 1) << 15) | (biased_exp & 0x7FFFu));
    return x;
}

d2r_fp80 d2r_fp80_from_bits(unsigned __int128 bits) {
    return d2r_fp80_make((int)((bits >> 79) & 1),
                         (uint16_t)((bits >> 64) & 0x7FFF), (uint64_t)bits);
}

unsigned __int128 d2r_fp80_to_bits(d2r_fp80 x) {
    return ((u128)x.se << 64) | x.sig;
}

d2r_fp80 d2r_fp80_load(const uint8_t bytes[10]) {
    d2r_fp80 x;
    x.sig = 0;
    for (int i = 7; i >= 0; --i) x.sig = (x.sig << 8) | bytes[i];
    x.se = (uint16_t)(bytes[8] | (bytes[9] << 8));
    return x;
}

void d2r_fp80_store(d2r_fp80 x, uint8_t bytes[10]) {
    for (int i = 0; i < 8; ++i) bytes[i] = (uint8_t)(x.sig >> (8 * i));
    bytes[8] = (uint8_t)x.se;
    bytes[9] = (uint8_t)(x.se >> 8);
}

d2r_fp80_ctl d2r_fp80_ctl_make(int prec, int rc) {
    d2r_fp80_ctl c;
    c.prec = (uint8_t)(prec == 24 || prec == 53 ? prec : 64);
    c.rc = (uint8_t)(rc & 3);
    return c;
}

d2r_fp80_ctl d2r_fp80_ctl_from_cw(uint16_t cw) {
    static const int pc[4] = {24, 64, 53, 64}; /* 01 is reserved */
    return d2r_fp80_ctl_make(pc[(cw >> 8) & 3], (cw >> 10) & 3);
}

d2r_fp80_class d2r_fp80_classify(d2r_fp80 x) {
    uint16_t e = d2r_fp80_exp80(x);
    int j = (x.sig & SIG_J) != 0;
    if (e == 0) return x.sig == 0 ? D2R_FP80_ZERO : D2R_FP80_SUBNORMAL;
    if (!j) return D2R_FP80_UNSUPPORTED; /* unnormal / pseudo-NaN / -inf */
    if (e == D2R_FP80_EXP_MAX) {
        uint64_t frac = x.sig & ~SIG_J;
        if (frac == 0) return D2R_FP80_INF;
        return (x.sig & SIG_QUIET) ? D2R_FP80_QNAN : D2R_FP80_SNAN;
    }
    return D2R_FP80_NORMAL;
}

int d2r_fp80_is_nan(d2r_fp80 x) {
    d2r_fp80_class k = d2r_fp80_classify(x);
    return k == D2R_FP80_QNAN || k == D2R_FP80_SNAN;
}

d2r_fp80 d2r_fp80_indefinite(void) {
    return d2r_fp80_make(1, D2R_FP80_EXP_MAX, SIG_J | SIG_QUIET);
}

static d2r_fp80 zero(int sign) { return d2r_fp80_make(sign, 0, 0); }
static d2r_fp80 inf(int sign) { return d2r_fp80_make(sign, 0x7FFF, SIG_J); }
static d2r_fp80 quiet(d2r_fp80 x) { x.sig |= SIG_QUIET; return x; }

static d2r_fp80 pack_ext(int sign, rounded r) {
    if (r.inf) return inf(sign);
    if (r.m == 0) return zero(sign);
    uint64_t sig = (uint64_t)(r.m >> 64);
    uint16_t be = (sig & SIG_J) ? (uint16_t)(r.e + D2R_FP80_BIAS) : 0;
    return d2r_fp80_make(sign, be, sig);
}

/* Finite (zero/subnormal/normal/pseudo-denormal) -> (e, m) with
 * value = m * 2^(e - 127), m = sig << shift, e adjusted by the shift. */
static void unpack(d2r_fp80 x, int shift, int32_t *e, u128 *m) {
    int32_t be = d2r_fp80_exp80(x);
    if (be == 0) be = 1; /* subnormals and pseudo-denormals */
    *e = be - D2R_FP80_BIAS + (64 - shift);
    *m = (u128)x.sig << shift;
}

static int is_denormal(d2r_fp80 x) {
    return d2r_fp80_exp80(x) == 0 && x.sig != 0;
}

static d2r_fp80 from_u64(int sign, uint64_t v) {
    if (v == 0) return zero(sign);
    int n = __builtin_clzll(v);
    return d2r_fp80_make(sign, (uint16_t)(D2R_FP80_BIAS + 63 - n), v << n);
}

d2r_fp80 d2r_fp80_from_i64(int64_t v) {
    uint64_t mag = v < 0 ? 0 - (uint64_t)v : (uint64_t)v;
    return from_u64(v < 0, mag);
}
d2r_fp80 d2r_fp80_from_i32(int32_t v) { return d2r_fp80_from_i64(v); }
d2r_fp80 d2r_fp80_from_i16(int16_t v) { return d2r_fp80_from_i64(v); }

d2r_fp80 d2r_fp80_neg(d2r_fp80 x) { x.se ^= 0x8000u; return x; }
d2r_fp80 d2r_fp80_abs(d2r_fp80 x) { x.se &= 0x7FFFu; return x; }

/* ---- binary formats ----------------------------------------------------- */

static d2r_fp80 from_ieee(int sign, uint32_t bexp, uint64_t frac, int fbits,
                          uint32_t emaxfield, int bias, uint32_t *flags) {
    if (bexp == emaxfield) {
        if (frac == 0) return inf(sign);
        uint64_t sig = SIG_J | (frac << (63 - fbits));
        if (!(sig & SIG_QUIET)) set_flags(flags, D2R_FP80_IE);
        return d2r_fp80_make(sign, 0x7FFF, sig | SIG_QUIET);
    }
    if (bexp == 0) {
        if (frac == 0) return zero(sign);
        set_flags(flags, D2R_FP80_DE);
        /* value = frac * 2^(1 - bias - fbits) */
        int n = __builtin_clzll(frac);
        int32_t be = D2R_FP80_BIAS + (63 - n) + 1 - bias - fbits;
        return d2r_fp80_make(sign, (uint16_t)be, frac << n);
    }
    return d2r_fp80_make(sign, (uint16_t)((int32_t)bexp - bias + D2R_FP80_BIAS),
                         SIG_J | (frac << (63 - fbits)));
}

d2r_fp80 d2r_fp80_from_f64_bits(uint64_t b, uint32_t *flags) {
    return from_ieee((int)(b >> 63), (uint32_t)(b >> 52) & 0x7FF,
                     b & 0xFFFFFFFFFFFFFull, 52, 0x7FF, 1023, flags);
}

d2r_fp80 d2r_fp80_from_f32_bits(uint32_t b, uint32_t *flags) {
    return from_ieee((int)(b >> 31), (b >> 23) & 0xFF, b & 0x7FFFFFu, 23,
                     0xFF, 127, flags);
}

/* Shared narrowing store. fbits: stored fraction bits; returns the bit
 * pattern without the sign (sign added by the caller).
 * Intel SDM rev093 Vol.2A FST/FSTP excludes #D. This instruction-specific
 * contract takes precedence over Vol.1 Table 8-9's arithmetic grouping.
 * Denormal and pseudo-denormal sources therefore do not add DE. */
static uint64_t to_ieee(d2r_fp80 x, int rc, uint32_t *flags, int fbits,
                        int bias, uint64_t *sign_out) {
    int sign = d2r_fp80_sign(x);
    uint64_t expall = (uint64_t)(2 * bias + 1); /* all-ones exp field */
    uint64_t fmask = (1ull << fbits) - 1;
    *sign_out = (uint64_t)sign;
    switch (d2r_fp80_classify(x)) {
    case D2R_FP80_UNSUPPORTED:
        set_flags(flags, D2R_FP80_IE);
        *sign_out = 1;
        return (expall << fbits) | (1ull << (fbits - 1));
    case D2R_FP80_SNAN:
        set_flags(flags, D2R_FP80_IE);
        /* fallthrough */
    case D2R_FP80_QNAN:
        return (expall << fbits) | (1ull << (fbits - 1)) |
               (((x.sig & ~SIG_J) >> (63 - fbits)) & fmask);
    case D2R_FP80_INF:
        return expall << fbits;
    case D2R_FP80_ZERO:
        return 0;
    default:
        break;
    }
    int32_t e;
    u128 m;
    unpack(x, 64, &e, &m);
    fmt f = {fbits + 1, 1 - bias, bias};
    rounded r = round_core(sign, e, m, f, rc, flags);
    if (r.inf) return expall << fbits;
    if (r.m == 0) return 0;
    uint64_t top = (uint64_t)(r.m >> (127 - fbits)); /* includes J */
    if (!(r.m >> 127)) return top;                   /* subnormal */
    return ((uint64_t)(r.e + bias) << fbits) | (top & fmask);
}

uint64_t d2r_fp80_to_f64_bits(d2r_fp80 x, int rc, uint32_t *flags) {
    uint64_t s;
    uint64_t v = to_ieee(x, rc & 3, flags, 52, 1023, &s);
    return (s << 63) | v;
}

uint32_t d2r_fp80_to_f32_bits(d2r_fp80 x, int rc, uint32_t *flags) {
    uint64_t s;
    uint64_t v = to_ieee(x, rc & 3, flags, 23, 127, &s);
    return (uint32_t)((s << 31) | v);
}

/* ---- NaN / special helpers --------------------------------------------- */

/* x87 propagation (Intel SDM Vol. 1 Table 4-8, x87 column): an SNaN with a
 * QNaN yields the QNaN; two NaNs of the same kind yield the one with the
 * larger significand. Positive-sign ties are emulator-corroborated policy,
 * not specified by that table; see glm/FP80_VALIDATION.md. */
static d2r_fp80 propagate(d2r_fp80 a, d2r_fp80 b, uint32_t *flags) {
    d2r_fp80_class ka = d2r_fp80_classify(a), kb = d2r_fp80_classify(b);
    int an = ka == D2R_FP80_QNAN || ka == D2R_FP80_SNAN;
    int bn = kb == D2R_FP80_QNAN || kb == D2R_FP80_SNAN;
    if (ka == D2R_FP80_SNAN || kb == D2R_FP80_SNAN) set_flags(flags, D2R_FP80_IE);
    if (an && !bn) return quiet(a);
    if (bn && !an) return quiet(b);
    if (ka != kb) return ka == D2R_FP80_QNAN ? a : b;
    if (a.sig != b.sig) return quiet(a.sig > b.sig ? a : b);
    return quiet(d2r_fp80_sign(a) <= d2r_fp80_sign(b) ? a : b);
}

static d2r_fp80 invalid(uint32_t *flags) {
    set_flags(flags, D2R_FP80_IE);
    return d2r_fp80_indefinite();
}

/* Common front end for two-operand ops. Returns 1 and sets *out when a
 * NaN/unsupported operand decides the result. Raises DE for denormals. */
static int nan_front(d2r_fp80 a, d2r_fp80 b, d2r_fp80 *out, uint32_t *flags) {
    if (d2r_fp80_classify(a) == D2R_FP80_UNSUPPORTED ||
        d2r_fp80_classify(b) == D2R_FP80_UNSUPPORTED) {
        *out = invalid(flags);
        return 1;
    }
    if (d2r_fp80_is_nan(a) || d2r_fp80_is_nan(b)) {
        *out = propagate(a, b, flags);
        return 1;
    }
    if (is_denormal(a) || is_denormal(b)) set_flags(flags, D2R_FP80_DE);
    return 0;
}

static fmt ext_fmt(int prec) {
    fmt f = {prec, EXT_EMIN, EXT_EMAX};
    return f;
}

/* ---- arithmetic --------------------------------------------------------- */

static d2r_fp80 addsub(d2r_fp80 a, d2r_fp80 b, int negate_b, d2r_fp80_ctl c,
                       uint32_t *flags) {
    d2r_fp80 out;
    if (nan_front(a, b, &out, flags)) return out;
    int sa = d2r_fp80_sign(a), sb = d2r_fp80_sign(b) ^ negate_b;
    d2r_fp80_class ka = d2r_fp80_classify(a), kb = d2r_fp80_classify(b);
    if (ka == D2R_FP80_INF) {
        if (kb == D2R_FP80_INF && sa != sb) return invalid(flags);
        return inf(sa);
    }
    if (kb == D2R_FP80_INF) return inf(sb);
    if (ka == D2R_FP80_ZERO && kb == D2R_FP80_ZERO)
        return zero(sa == sb ? sa : c.rc == D2R_FP80_RC_DOWN);

    int32_t ea, eb;
    u128 ma, mb;
    unpack(a, 62, &ea, &ma); /* two bits of carry headroom */
    unpack(b, 62, &eb, &mb);
    int sign;
    int32_t e;
    u128 m;
    if (ma == 0) {
        sign = sb; e = eb; m = mb;
    } else if (mb == 0) {
        sign = sa; e = ea; m = ma;
    } else {
        if (ea < eb) {
            int32_t te = ea; ea = eb; eb = te;
            u128 tm = ma; ma = mb; mb = tm;
            int ts = sa; sa = sb; sb = ts;
        }
        mb = shr_sticky(mb, ea - eb);
        e = ea;
        if (sa == sb) {
            m = ma + mb;
            sign = sa;
        } else if (ma >= mb) {
            m = ma - mb;
            sign = sa;
        } else {
            m = mb - ma;
            sign = sb;
        }
        if (m == 0) return zero(c.rc == D2R_FP80_RC_DOWN);
    }
    return pack_ext(sign, round_core(sign, e, m, ext_fmt(c.prec), c.rc, flags));
}

d2r_fp80 d2r_fp80_add(d2r_fp80 a, d2r_fp80 b, d2r_fp80_ctl c, uint32_t *flags) {
    return addsub(a, b, 0, c, flags);
}

d2r_fp80 d2r_fp80_sub(d2r_fp80 a, d2r_fp80 b, d2r_fp80_ctl c, uint32_t *flags) {
    return addsub(a, b, 1, c, flags);
}

d2r_fp80 d2r_fp80_mul(d2r_fp80 a, d2r_fp80 b, d2r_fp80_ctl c, uint32_t *flags) {
    d2r_fp80 out;
    if (nan_front(a, b, &out, flags)) return out;
    int sign = d2r_fp80_sign(a) ^ d2r_fp80_sign(b);
    d2r_fp80_class ka = d2r_fp80_classify(a), kb = d2r_fp80_classify(b);
    if (ka == D2R_FP80_INF || kb == D2R_FP80_INF) {
        if (ka == D2R_FP80_ZERO || kb == D2R_FP80_ZERO) return invalid(flags);
        return inf(sign);
    }
    if (ka == D2R_FP80_ZERO || kb == D2R_FP80_ZERO) return zero(sign);
    int32_t ea, eb;
    u128 ma, mb;
    unpack(a, 0, &ea, &ma); /* value = sig * 2^(e - 127), e = ub + 64 */
    unpack(b, 0, &eb, &mb);
    /* sigA*sigB * 2^(ea-127 + eb-127) = m * 2^(e-127) */
    u128 m = (u128)a.sig * b.sig;
    int32_t e = ea + eb - 127;
    return pack_ext(sign, round_core(sign, e, m, ext_fmt(c.prec), c.rc, flags));
}

d2r_fp80 d2r_fp80_div(d2r_fp80 a, d2r_fp80 b, d2r_fp80_ctl c, uint32_t *flags) {
    d2r_fp80 out;
    if (nan_front(a, b, &out, flags)) return out;
    int sign = d2r_fp80_sign(a) ^ d2r_fp80_sign(b);
    d2r_fp80_class ka = d2r_fp80_classify(a), kb = d2r_fp80_classify(b);
    if (ka == D2R_FP80_INF)
        return kb == D2R_FP80_INF ? invalid(flags) : inf(sign);
    if (kb == D2R_FP80_INF) return zero(sign);
    if (kb == D2R_FP80_ZERO) {
        if (ka == D2R_FP80_ZERO) return invalid(flags);
        set_flags(flags, D2R_FP80_ZE);
        return inf(sign);
    }
    if (ka == D2R_FP80_ZERO) return zero(sign);

    /* Normalize both significands so bit 63 is set. */
    int32_t ea = (d2r_fp80_exp80(a) ? d2r_fp80_exp80(a) : 1) - D2R_FP80_BIAS;
    int32_t eb = (d2r_fp80_exp80(b) ? d2r_fp80_exp80(b) : 1) - D2R_FP80_BIAS;
    uint64_t sa = a.sig, sb = b.sig;
    int na = __builtin_clzll(sa), nb = __builtin_clzll(sb);
    sa <<= na; ea -= na;
    sb <<= nb; eb -= nb;
    /* a/b = (sa/sb) * 2^(ea-eb), sa/sb in (1/2, 2). Build a 128-bit quotient
     * with bit 127 set by two 64-bit long-division steps. */
    u128 num;
    int32_t e;
    if (sa < sb) {
        num = (u128)sa << 64; /* q ~ (sa/sb) * 2^128 */
        e = ea - eb - 1;
    } else {
        num = (u128)sa << 63; /* q ~ (sa/sb) * 2^127 */
        e = ea - eb;
    }
    uint64_t q1 = (uint64_t)(num / sb);
    u128 r1 = num % sb;
    u128 num2 = r1 << 64;
    uint64_t q2 = (uint64_t)(num2 / sb);
    u128 r2 = num2 % sb;
    u128 m = ((u128)q1 << 64) | q2 | (r2 != 0);
    return pack_ext(sign, round_core(sign, e, m, ext_fmt(c.prec), c.rc, flags));
}

/* ---- integer rounding ---------------------------------------------------- */

/* Round finite x to an integer magnitude with rc. Returns 0 and sets *mag
 * (< 2^64 + 1 fits in u128) or returns 1 when |x| >= 2^64 (no rounding
 * needed and too big for any FIST width). */
static int int_round(d2r_fp80 x, int rc, u128 *mag, uint32_t *flags) {
    int sign = d2r_fp80_sign(x);
    int32_t be = d2r_fp80_exp80(x);
    if (be == 0) be = 1;
    int32_t ue = be - D2R_FP80_BIAS; /* value = sig * 2^(ue - 63) */
    if (ue >= 64) return 1;
    u128 m = (u128)x.sig << 64;      /* value = m * 2^(ue - 127) */
    int32_t k = 127 - ue;            /* fractional bits in m, >= 64 */
    u128 ip, frac, half;
    if (k > 128) {
        /* |x| < 1/2: all fraction, below one half. */
        ip = 0;
        frac = m != 0;
        half = (u128)1 << 127; /* any value strictly greater than frac */
        if (frac) half = 2;
    } else if (k == 128) {
        ip = 0;
        frac = m;
        half = (u128)1 << 127;
    } else {
        ip = m >> k;
        frac = m & (((u128)1 << k) - 1);
        half = (u128)1 << (k - 1);
    }
    int inc = 0;
    if (frac) {
        set_flags(flags, D2R_FP80_PE);
        switch (rc) {
        case D2R_FP80_RC_NEAREST:
            inc = frac > half || (frac == half && (ip & 1));
            break;
        case D2R_FP80_RC_DOWN: inc = sign; break;
        case D2R_FP80_RC_UP:   inc = !sign; break;
        default:               inc = 0; break;
        }
        if (inc) set_flags(flags, D2R_FP80_C1);
    }
    *mag = ip + (u128)inc;
    return 0;
}

d2r_fp80 d2r_fp80_round_int(d2r_fp80 x, d2r_fp80_ctl c, uint32_t *flags) {
    switch (d2r_fp80_classify(x)) {
    case D2R_FP80_UNSUPPORTED: return invalid(flags);
    case D2R_FP80_SNAN: set_flags(flags, D2R_FP80_IE); return quiet(x);
    case D2R_FP80_QNAN: case D2R_FP80_INF: case D2R_FP80_ZERO: return x;
    case D2R_FP80_SUBNORMAL: set_flags(flags, D2R_FP80_DE); break;
    default: break;
    }
    u128 mag;
    if (int_round(x, c.rc, &mag, flags)) return x;
    if (mag >> 64) /* 2^64 exactly, from rounding up 2^64 - fraction */
        return d2r_fp80_make(d2r_fp80_sign(x), D2R_FP80_BIAS + 64, SIG_J);
    return from_u64(d2r_fp80_sign(x), (uint64_t)mag);
}

int64_t d2r_fp80_to_int(d2r_fp80 x, int width, int rc, uint32_t *flags) {
    if (width != 16 && width != 32) width = 64;
    int64_t indef = width == 16 ? INT16_MIN : width == 32 ? INT32_MIN
                                                          : INT64_MIN;
    switch (d2r_fp80_classify(x)) {
    case D2R_FP80_ZERO: return 0;
    case D2R_FP80_SUBNORMAL: /* FIST/FISTP exception list omits #D. */
    case D2R_FP80_NORMAL: break;
    default: set_flags(flags, D2R_FP80_IE); return indef;
    }
    u128 mag;
    uint32_t local = 0;
    if (int_round(x, rc & 3, &mag, &local)) {
        set_flags(flags, D2R_FP80_IE);
        return indef;
    }
    u128 lim = (u128)1 << (width - 1); /* |min| */
    int neg = d2r_fp80_sign(x);
    if (mag > lim || (!neg && mag == lim)) {
        set_flags(flags, D2R_FP80_IE);
        return indef;
    }
    set_flags(flags, local);
    uint64_t u = (uint64_t)mag;
    if (!neg) return (int64_t)u;
    return u == 0 ? 0 : -(int64_t)(u - 1) - 1; /* no signed overflow */
}

/* ---- FSCALE -------------------------------------------------------------- */

d2r_fp80 d2r_fp80_scale(d2r_fp80 st0, d2r_fp80 st1, d2r_fp80_ctl c,
                        uint32_t *flags) {
    d2r_fp80 out;
    if (nan_front(st0, st1, &out, flags)) return out;
    d2r_fp80_class k0 = d2r_fp80_classify(st0), k1 = d2r_fp80_classify(st1);
    int s0 = d2r_fp80_sign(st0), s1 = d2r_fp80_sign(st1);
    if (k1 == D2R_FP80_INF) {
        if (!s1) /* * 2^+inf */
            return k0 == D2R_FP80_ZERO ? invalid(flags) : inf(s0);
        return k0 == D2R_FP80_INF ? invalid(flags) : zero(s0);
    }
    if (k0 == D2R_FP80_ZERO || k0 == D2R_FP80_INF) return st0;

    /* n = trunc(st1), clamped far beyond any reachable exponent. */
    int32_t n = 0;
    int32_t be1 = d2r_fp80_exp80(st1);
    int32_t ue1 = (be1 ? be1 : 1) - D2R_FP80_BIAS;
    if (ue1 >= 20) {
        n = 1 << 20;
    } else if (ue1 >= 0) {
        n = (int32_t)(st1.sig >> (63 - ue1));
    }
    if (s1) n = -n;

    int32_t e;
    u128 m;
    unpack(st0, 64, &e, &m);
    return pack_ext(s0, round_core(s0, e + n, m, ext_fmt(64), c.rc, flags));
}

/* ---- FSQRT ---------------------------------------------------------------- */

/* floor(sqrt(r)) for 0 < r <= 2^65, Newton from above on u128. */
static uint64_t isqrt_u128(u128 r) {
    int bl = 128 - clz128(r);
    u128 x = (u128)1 << ((bl + 1) / 2); /* >= sqrt(r) */
    for (;;) {
        u128 y = (x + r / x) >> 1;
        if (y >= x) break;
        x = y;
    }
    while (x * x > r) --x; /* land exactly on the floor */
    return (uint64_t)x;
}

/* floor(sqrt(r * 4^frac_bits)), plus whether the remainder is nonzero.
 * Restoring digit-by-digit square root: the invariant out^2 + rem == r*4^k
 * holds after every step, so the final |rem != 0| is an exact sticky bit
 * for the irrational tail. 0 < r <= 2^65. */
static u128 sqrt_frac(u128 r, int frac_bits, int *sticky) {
    uint64_t root = isqrt_u128(r);
    u128 rem = r - (u128)root * root;
    u128 out = root;
    for (int i = 0; i < frac_bits; ++i) {
        out <<= 1;
        rem <<= 2;
        u128 trial = (out << 1) | 1;
        if (trial <= rem) {
            rem -= trial;
            out |= 1;
        }
    }
    *sticky = rem != 0;
    return out;
}

d2r_fp80 d2r_fp80_sqrt(d2r_fp80 x, d2r_fp80_ctl c, uint32_t *flags) {
    switch (d2r_fp80_classify(x)) {
    case D2R_FP80_UNSUPPORTED: return invalid(flags);
    case D2R_FP80_SNAN: set_flags(flags, D2R_FP80_IE); return quiet(x);
    case D2R_FP80_QNAN: return x;
    case D2R_FP80_INF:
        if (d2r_fp80_sign(x)) return invalid(flags); /* SDM Table 8-10 */
        return x;
    case D2R_FP80_ZERO: return x; /* sqrt(+-0) = +-0, no flags */
    case D2R_FP80_SUBNORMAL: set_flags(flags, D2R_FP80_DE); break;
    default: break;
    }
    if (d2r_fp80_sign(x)) return invalid(flags); /* negative (nonzero) */

    /* value = s0 * 2^e with s0 normalized (bit 63 set); fold one factor
     * two so the exponent halving stays dyadic, then take a 64-fraction-bit
     * integer square root with an exact sticky remainder. */
    int32_t be = d2r_fp80_exp80(x);
    if (be == 0) be = 1;
    int t = __builtin_clzll(x.sig); /* sig != 0 (classified finite) */
    uint64_t s0 = x.sig << t;
    int32_t e = be - D2R_FP80_BIAS - 63 - t;
    int odd = e & 1;
    u128 r = odd ? (u128)s0 << 1 : (u128)s0; /* value = r * 2^(e - odd) */
    int sticky = 0;
    u128 m = sqrt_frac(r, 64, &sticky);
    if (sticky) m |= 1;
    /* sqrt(value) = m * 2^((e - odd)/2 - 64) = m * 2^(e_out - 127). */
    int32_t e_out = (e - odd) / 2 + 63;
    /* Positive finite inputs have exact roots in [2^-8222.5, 2^8192).
     * Rounding can reach the upper endpoint, still without OE/UE. */
    return pack_ext(0, round_core(0, e_out, m, ext_fmt(c.prec), c.rc, flags));
}

/* ---- comparison ------------------------------------------------------------ */

d2r_fp80_cmp d2r_fp80_compare(d2r_fp80 a, d2r_fp80 b, int signaling,
                              uint32_t *flags) {
    d2r_fp80_class ka = d2r_fp80_classify(a), kb = d2r_fp80_classify(b);
    if (ka == D2R_FP80_UNSUPPORTED || kb == D2R_FP80_UNSUPPORTED) {
        set_flags(flags, D2R_FP80_IE);
        return D2R_FP80_UNORDERED;
    }
    if (d2r_fp80_is_nan(a) || d2r_fp80_is_nan(b)) {
        if (signaling || ka == D2R_FP80_SNAN || kb == D2R_FP80_SNAN)
            set_flags(flags, D2R_FP80_IE);
        return D2R_FP80_UNORDERED;
    }
    if (is_denormal(a) || is_denormal(b)) set_flags(flags, D2R_FP80_DE);
    if (ka == D2R_FP80_ZERO && kb == D2R_FP80_ZERO) return D2R_FP80_EQ;
    int sa = d2r_fp80_sign(a), sb = d2r_fp80_sign(b);
    if (ka == D2R_FP80_ZERO) return sb ? D2R_FP80_GT : D2R_FP80_LT;
    if (kb == D2R_FP80_ZERO) return sa ? D2R_FP80_LT : D2R_FP80_GT;
    if (sa != sb) return sa ? D2R_FP80_LT : D2R_FP80_GT;
    /* Same sign: magnitude order is lexicographic (effective exp, sig). */
    uint32_t xa = d2r_fp80_exp80(a) ? d2r_fp80_exp80(a) : 1;
    uint32_t xb = d2r_fp80_exp80(b) ? d2r_fp80_exp80(b) : 1;
    int mag;
    if (xa != xb) mag = xa < xb ? -1 : 1;
    else if (a.sig != b.sig) mag = a.sig < b.sig ? -1 : 1;
    else return D2R_FP80_EQ;
    if (sa) mag = -mag;
    return mag < 0 ? D2R_FP80_LT : D2R_FP80_GT;
}

/* ---- bounded lifted-value bridge ----------------------------------------
 * These wrappers use the integer primitives above, not SoftFloat or the
 * optional host-double fast paths. Only EXC and (where defined here) C1
 * change; the caller owns instruction boundaries, stack and trap delivery.
 */
static d2r_fp80_ctl bridge_ctl(const d2r_cpu *c) {
    return d2r_fp80_ctl_from_cw(d2r_x87_cw(c));
}

/* Exception bits the reference fnstsw surfaces (docs/fleet/SW_EXACT.md).
 * A 20-probe matrix against the difftest oracle (Unicorn 2.1.4 x86-32,
 * the corpus ground truth) shows its fnstsw raises no DE, PE, OE or UE on
 * any arithmetic, load, store, compare or round op, and no IE at all
 * (even 0/0 reports ZE only); divide-by-zero alone sets ZE. The
 * arithmetic/load/compare/store/round bridges therefore promote only
 * IE and ZE into the sticky EXC ledger, so d2r_x87_sw_exact reproduces
 * the reference status word on fnstsw-reading code (the corpus row
 * FUN_00604fe0: FLD m64 of a subnormal double and inexact FADD must not
 * set DE/PE). The IA-32 rules stay intact one layer down: every
 * d2r_fp80_* primitive still reports the full IE DE ZE OE UE PE C1 set
 * through its flags output, and FIST/FISTP keeps the full IA-32 ledger
 * (the fist_recognizer gate pins its PE/IE/C1). The mask is spelled
 * inline (not a #define) because the fp80-standalone preamble extracts
 * function bodies, not fp80.c macros. */
static void bridge_flags(d2r_cpu *c, uint32_t flags, int writes_c1) {
    d2r_x87_exc_or(c, flags & (D2R_FP80_IE | D2R_FP80_ZE));
    if (writes_c1) c->reg[D2R_X87_REG_C1] = (flags & D2R_FP80_C1) != 0;
}

/* FIST/FISTP and TRUNC keep the full IA-32 ledger: their PE (inexact
 * integer conversion) and IE (integer indefinite) are pinned by
 * tests/glm_wave2/fist_recognizer_test.py and float_lift golden cases. */
static void bridge_flags_int(d2r_cpu *c, uint32_t flags, int writes_c1) {
    d2r_x87_exc_or(c, flags);
    if (writes_c1) c->reg[D2R_X87_REG_C1] = (flags & D2R_FP80_C1) != 0;
}

d2r_u128 d2r_x87_add_x(d2r_cpu *c, d2r_u128 a, d2r_u128 b) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_add(d2r_fp80_from_bits(a),
        d2r_fp80_from_bits(b), bridge_ctl(c), &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

d2r_u128 d2r_x87_sub_x(d2r_cpu *c, d2r_u128 a, d2r_u128 b) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_sub(d2r_fp80_from_bits(a),
        d2r_fp80_from_bits(b), bridge_ctl(c), &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

d2r_u128 d2r_x87_mul_x(d2r_cpu *c, d2r_u128 a, d2r_u128 b) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_mul(d2r_fp80_from_bits(a),
        d2r_fp80_from_bits(b), bridge_ctl(c), &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

d2r_u128 d2r_x87_div_x(d2r_cpu *c, d2r_u128 a, d2r_u128 b) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_div(d2r_fp80_from_bits(a),
        d2r_fp80_from_bits(b), bridge_ctl(c), &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

d2r_u128 d2r_x87_sqrt_x(d2r_cpu *c, d2r_u128 a) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_sqrt(d2r_fp80_from_bits(a), bridge_ctl(c), &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

d2r_u128 d2r_x87_rndint_x(d2r_cpu *c, d2r_u128 a) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_round_int(d2r_fp80_from_bits(a), bridge_ctl(c), &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

uint32_t d2r_x87_to_f32_x(d2r_cpu *c, d2r_u128 a) {
    uint32_t flags = 0;
    uint32_t out = d2r_fp80_to_f32_bits(d2r_fp80_from_bits(a),
        bridge_ctl(c).rc, &flags);
    bridge_flags(c, flags, 1);
    return out;
}

d2r_u128 d2r_x87_from_f32_x(d2r_cpu *c, uint32_t bits) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_from_f32_bits(bits, &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

uint64_t d2r_x87_to_f64_x(d2r_cpu *c, d2r_u128 a) {
    uint32_t flags = 0;
    uint64_t out = d2r_fp80_to_f64_bits(d2r_fp80_from_bits(a),
        bridge_ctl(c).rc, &flags);
    bridge_flags(c, flags, 1);
    return out;
}

d2r_u128 d2r_x87_from_f64_x(d2r_cpu *c, uint64_t bits) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_from_f64_bits(bits, &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

static uint64_t bridge_to_int(d2r_cpu *c, d2r_u128 a, unsigned nbytes, int rc,
                              int writes_c1) {
    /* Invalid API widths have a defined masked-invalid fallback. */
    if (nbytes != 2 && nbytes != 4 && nbytes != 8) {
        bridge_flags_int(c, D2R_FP80_IE, writes_c1);
        return UINT64_C(0x8000000000000000);
    }
    uint32_t flags = 0;
    uint64_t out = (uint64_t)d2r_fp80_to_int(d2r_fp80_from_bits(a),
        (int)(8 * nbytes), rc, &flags);
    bridge_flags_int(c, flags, writes_c1);
    return nbytes == 8 ? out : out & ((UINT64_C(1) << (8 * nbytes)) - 1);
}

uint64_t d2r_x87_trunc_x(d2r_cpu *c, d2r_u128 a, unsigned nbytes) {
    /* P-code TRUNC is also the second half of ROUND/TRUNC: preserve the
     * rounding step's C1. This is not a complete FISTTP instruction hook. */
    return bridge_to_int(c, a, nbytes, D2R_FP80_RC_ZERO, 0);
}

uint64_t d2r_x87_fist_x(d2r_cpu *c, d2r_u128 a, unsigned nbytes) {
    return bridge_to_int(c, a, nbytes, bridge_ctl(c).rc, 1);
}

d2r_u128 d2r_x87_fscale(d2r_cpu *c, d2r_u128 st0, d2r_u128 st1) {
    uint32_t flags = 0;
    d2r_fp80 out = d2r_fp80_scale(d2r_fp80_from_bits(st0),
        d2r_fp80_from_bits(st1), bridge_ctl(c), &flags);
    bridge_flags(c, flags, 1);
    return d2r_fp80_to_bits(out);
}

/* ---- CALLOTHER transcendental userops (oracle-scoped) ---------------------
 * Ghidra models F2XM1 and FYL2X as the pure userops `f2xm1` / `log2`
 * (10-byte in, 10-byte out); FYL2X's ST1 multiply and stack pop are
 * surrounding p-code, so these are value functions only.
 *
 * Probe evidence (docs/reversing/FP80.md §transcendental, probe script
 * tools/recomp/probe_x87_transcendentals.py, 2026-10-09): the difftest
 * oracle (Unicorn 2.1.4, QEMU x87 helpers) computes BOTH ops as
 * fp80 -> binary64 -> its libm -> fp80 widening and reports NO status
 * bits at all — no PE even on inexact results, no C1. f2xm1 matches
 * pow(2.0, (double)x) - 1.0 on 64/64 probed inputs (pow and exp2 agree
 * throughout the |x| <= 1 domain on this toolchain); log2 matches
 * log2((double)x) on 27/40 — the oracle's frozen libm differs from the
 * link-time libm by one binary64 ulp on the rest, which is the named
 * FYL2X oracle-narrowing divergence class (the lifted FYL2X multiply
 * also stays in fp80 per the p-code model, where the oracle narrows the
 * product to binary64). Per the bridge_flags convention only IE/ZE would
 * be promoted — neither op raises any on the exercised domain, so no
 * flag writes here. */
d2r_u128 d2r_x87_f2xm1_x(d2r_cpu *c, d2r_u128 a) {
    uint32_t flags = 0;
    uint64_t xb, rb;
    double x, r;
    xb = d2r_fp80_to_f64_bits(d2r_fp80_from_bits(a), bridge_ctl(c).rc,
                              &flags);
    memcpy(&x, &xb, sizeof x);
    r = pow(2.0, x) - 1.0;
    memcpy(&rb, &r, sizeof rb);
    return d2r_fp80_to_bits(d2r_fp80_from_f64_bits(rb, &flags));
}

d2r_u128 d2r_x87_log2_x(d2r_cpu *c, d2r_u128 a) {
    uint32_t flags = 0;
    uint64_t xb, rb;
    double x, r;
    xb = d2r_fp80_to_f64_bits(d2r_fp80_from_bits(a), bridge_ctl(c).rc,
                              &flags);
    memcpy(&x, &xb, sizeof x);
    r = log2(x);
    memcpy(&rb, &r, sizeof rb);
    return d2r_fp80_to_bits(d2r_fp80_from_f64_bits(rb, &flags));
}

/* ---- status word ----------------------------------------------------------
 * The full architectural status word fnstsw reports, composed the way the
 * difftest reference does it: the stored FPUSW image (Ghidra's FCOM
 * p-code composes C0..C3 there and clobbers the rest), with the sticky
 * private EXC ledger ORed over bits 0..5, C0..C3 from their byte
 * registers, TOP from the stack model, and ES/B (bit 7) when any ledger
 * exception is unmasked in FPUCW. Bit 6 (SF) stays as stored (0 unless a
 * lifted stack-fault path set it). EXC holds the reference-scoped flag
 * set (bridge_flags above), so the result is the reference fnstsw, not
 * the full IA-32 ledger. This is the runtime body of the composition the
 * lifted TUs inline as d2r_x87_sw_exact; see docs/fleet/SW_EXACT.md. */
uint16_t d2r_x87_status(const d2r_cpu *c) {
    uint32_t sw = (uint32_t)d2r_x87_sw(c);
    uint32_t exc = (sw | c->reg[D2R_X87_REG_EXC]) & 0x3fu;
    uint32_t cw = (uint32_t)d2r_le_get(&c->reg[D2R_X87_REG_CW], 2);
    sw = (sw & ~0x47bfu) | exc;
    sw |= (uint32_t)(c->reg[D2R_X87_REG_C0] & 1u) << 8;
    sw |= (uint32_t)(c->reg[D2R_X87_REG_C1] & 1u) << 9;
    sw |= (uint32_t)(c->reg[D2R_X87_REG_C2] & 1u) << 10;
    sw |= (uint32_t)(c->reg[D2R_X87_REG_C3] & 1u) << 14;
    if (exc & ~cw) sw |= 0x80u;
    return (uint16_t)sw;
}
