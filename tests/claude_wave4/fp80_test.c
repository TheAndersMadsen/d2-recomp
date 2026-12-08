/* fp80_test.c — authored vectors for runtime/src/fp80.c.
 *
 * Every expectation is a literal bit pattern derived by hand from an exact
 * dyadic value (sign, biased exponent, 64-bit significand). No host long
 * double is used. Section "differential" additionally compares PC53/PC24
 * results against host IEEE double/float arithmetic under fesetround; it is
 * reported separately and only covers inputs where the x87 extended exponent
 * range cannot matter.
 *
 * Build/run: see docs/reversing/FP80.md.
 */
#include "d2r/fp80.h"

#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_total, g_fail;
static const char *g_section = "";

#define J 0x8000000000000000ull
#define BIAS 16383

enum { RN = D2R_FP80_RC_NEAREST, RD = D2R_FP80_RC_DOWN, RU = D2R_FP80_RC_UP,
       RZ = D2R_FP80_RC_ZERO };

static d2r_fp80 X(int s, unsigned e, uint64_t sig) {
    return d2r_fp80_make(s, (uint16_t)e, sig);
}
static d2r_fp80_ctl C(int prec, int rc) { return d2r_fp80_ctl_make(prec, rc); }

/* Powers of two 2^k as extended values (k within the normal range). */
static d2r_fp80 P2(int k) { return X(0, (unsigned)(BIAS + k), J); }

static void fail_hdr(const char *name) {
    printf("FAIL %s/%s: ", g_section, name);
    g_fail++;
}

static void chk_x(const char *name, d2r_fp80 got, int s, unsigned e,
                  uint64_t sig) {
    g_total++;
    if (got.se == (uint16_t)((s << 15) | e) && got.sig == sig) return;
    fail_hdr(name);
    printf("got se=%04x sig=%016llx want se=%04x sig=%016llx\n", got.se,
           (unsigned long long)got.sig, (unsigned)((s << 15) | e),
           (unsigned long long)sig);
}

static void chk_u(const char *name, uint64_t got, uint64_t want) {
    g_total++;
    if (got == want) return;
    fail_hdr(name);
    printf("got %016llx want %016llx\n", (unsigned long long)got,
           (unsigned long long)want);
}

/* Flags: compare only the bits in mask. */
static void chk_fl(const char *name, uint32_t got, uint32_t want,
                   uint32_t mask) {
    g_total++;
    if ((got & mask) == (want & mask)) return;
    fail_hdr(name);
    printf("flags got %04x want %04x (mask %04x)\n", got & mask, want & mask,
           mask);
}

#define ALLF (D2R_FP80_IE | D2R_FP80_DE | D2R_FP80_ZE | D2R_FP80_OE | \
              D2R_FP80_UE | D2R_FP80_PE | D2R_FP80_C1)
#define IE D2R_FP80_IE
#define DE D2R_FP80_DE
#define ZE D2R_FP80_ZE
#define OE D2R_FP80_OE
#define UE D2R_FP80_UE
#define PE D2R_FP80_PE
#define C1 D2R_FP80_C1

static void hex_to_bytes(const char *hex, uint8_t *out, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned v;
        sscanf(hex + 2 * i, "%2x", &v);
        out[i] = (uint8_t)v;
    }
}

static void chk_le(const char *name, d2r_fp80 got, const char *want_hex) {
    uint8_t g[10], w[10];
    d2r_fp80_store(got, g);
    hex_to_bytes(want_hex, w, 10);
    g_total++;
    if (!memcmp(g, w, 10)) {
        printf("RESOLVED gap/%s expected_le=%s\n", name, want_hex);
        return;
    }
    fail_hdr(name);
    printf("got_le=");
    for (int i = 0; i < 10; ++i) printf("%02x", g[i]);
    printf(" want_le=%s\n", want_hex);
}

/* ---- the eight X87_VERIFICATION.md approximation probes ----------------- */

static void test_gaps(void) {
    g_section = "gap";
    d2r_fp80_ctl pc53 = d2r_fp80_ctl_from_cw(0x027F);
    d2r_fp80_ctl pc53up = d2r_fp80_ctl_from_cw(0x0A7F);
    d2r_fp80 one = P2(0), one_eps = X(0, BIAS, J | 1); /* 1 + 2^-63 */
    uint32_t f = 0;

    chk_le("extended_exponent_add", d2r_fp80_add(P2(1024), X(0, 0, 0), pc53, &f),
           "0000000000000080ff43");
    chk_le("extended_input_cancellation", d2r_fp80_sub(one_eps, one, pc53, &f),
           "0000000000000080c03f");
    chk_le("guest_RC_upward_add_PC53", d2r_fp80_add(one, P2(-53), pc53up, &f),
           "0008000000000080ff3f");
    {
        d2r_fp80_cmp r = d2r_fp80_compare(one_eps, one, 0, &f);
        uint8_t eq = r == D2R_FP80_EQ;
        g_total++;
        if (eq == 0) printf("RESOLVED gap/comparison_low_significand expected_le=00\n");
        else { fail_hdr("comparison_low_significand"); printf("got equal\n"); }
    }
    {
        /* 1 + 2^-24 + 2^-63 */
        uint32_t b = d2r_fp80_to_f32_bits(X(0, BIAS, J | (1ull << 39) | 1), RN, &f);
        g_total++;
        if (b == 0x3F800001u)
            printf("RESOLVED gap/double_round_extended_to_single expected_le=0100803f\n");
        else { fail_hdr("double_round_extended_to_single"); printf("got %08x\n", b); }
    }
    chk_le("FILD_int64_low_significand",
           d2r_fp80_from_i64((int64_t)((1ull << 53) + 1)), "00040000000000803440");
    /* 2.5 + 2^-62: exp 0x4000, sig = 1.01 followed by a 1 at 2^-63 rel. */
    chk_le("FRNDINT_low_significand",
           d2r_fp80_round_int(X(0, BIAS + 1, 0xA000000000000001ull), pc53, &f),
           "00000000000000c00040");
    chk_le("FSCALE_extended_underflow",
           d2r_fp80_scale(one, d2r_fp80_from_i32(-1075), pc53, &f),
           "0000000000000080cc3b");
}

/* ---- bits, control word, classification --------------------------------- */

static void test_bits(void) {
    g_section = "bits";
    uint8_t b[10] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef, 0x34, 0xc1};
    d2r_fp80 x = d2r_fp80_load(b);
    chk_x("load", x, 1, 0x4134, 0xefcdab8967452301ull);
    uint8_t o[10];
    d2r_fp80_store(x, o);
    chk_u("store_roundtrip", (uint64_t)memcmp(o, b, 10), 0);
    unsigned __int128 bits = d2r_fp80_to_bits(x);
    chk_u("to_bits_hi", (uint64_t)(bits >> 64), 0xc134);
    chk_u("to_bits_lo", (uint64_t)bits, 0xefcdab8967452301ull);
    d2r_fp80 y = d2r_fp80_from_bits(bits | ((unsigned __int128)0xFFFF << 80));
    chk_x("from_bits_ignores_high", y, 1, 0x4134, 0xefcdab8967452301ull);
    chk_u("exp80", d2r_fp80_exp80(x), 0x4134);
    chk_u("significand64", d2r_fp80_significand64(x), 0xefcdab8967452301ull);

    static const struct { uint16_t cw; int prec, rc; } cws[] = {
        {0x027F, 53, RN}, {0x0A7F, 53, RU}, {0x037F, 64, RN},
        {0x007F, 24, RN}, {0x017F, 64, RN}, {0x0E7F, 53, RZ},
        {0x077F, 64, RD},
    };
    for (size_t i = 0; i < sizeof cws / sizeof cws[0]; ++i) {
        d2r_fp80_ctl c = d2r_fp80_ctl_from_cw(cws[i].cw);
        char n[32];
        snprintf(n, sizeof n, "cw_%04x", cws[i].cw);
        chk_u(n, (uint64_t)c.prec << 8 | c.rc,
              (uint64_t)cws[i].prec << 8 | (unsigned)cws[i].rc);
    }

    static const struct { unsigned e; uint64_t sig; d2r_fp80_class k; } cl[] = {
        {0, 0, D2R_FP80_ZERO},
        {0, 1, D2R_FP80_SUBNORMAL},
        {0, J, D2R_FP80_SUBNORMAL}, /* pseudo-denormal */
        {1, J, D2R_FP80_NORMAL},
        {0x3FFF, 0x4000000000000000ull, D2R_FP80_UNSUPPORTED}, /* unnormal */
        {0x7FFF, J, D2R_FP80_INF},
        {0x7FFF, 0, D2R_FP80_UNSUPPORTED},                    /* pseudo-inf */
        {0x7FFF, 0x4000000000000000ull, D2R_FP80_UNSUPPORTED}, /* pseudo-NaN */
        {0x7FFF, 0xC000000000000000ull, D2R_FP80_QNAN},
        {0x7FFF, 0x8000000000000001ull, D2R_FP80_SNAN},
    };
    for (size_t i = 0; i < sizeof cl / sizeof cl[0]; ++i) {
        char n[32];
        snprintf(n, sizeof n, "classify_%zu", i);
        chk_u(n, d2r_fp80_classify(X(0, cl[i].e, cl[i].sig)), cl[i].k);
    }
    d2r_fp80 ind = d2r_fp80_indefinite();
    chk_x("indefinite", ind, 1, 0x7FFF, 0xC000000000000000ull);
    chk_x("neg", d2r_fp80_neg(P2(0)), 1, BIAS, J);
    chk_x("abs", d2r_fp80_abs(X(1, 5, 7)), 0, 5, 7);
}

/* ---- FILD / FLD m32/m64 ---------------------------------------------------- */

static void test_load(void) {
    g_section = "load";
    chk_x("i64_zero", d2r_fp80_from_i64(0), 0, 0, 0);
    chk_x("i64_minus_one", d2r_fp80_from_i64(-1), 1, BIAS, J);
    chk_x("i64_min", d2r_fp80_from_i64(INT64_MIN), 1, BIAS + 63, J);
    chk_x("i64_max", d2r_fp80_from_i64(INT64_MAX), 0, BIAS + 62,
          0xFFFFFFFFFFFFFFFEull);
    chk_x("i32_min", d2r_fp80_from_i32(INT32_MIN), 1, BIAS + 31, J);
    chk_x("i16_min", d2r_fp80_from_i16(INT16_MIN), 1, BIAS + 15, J);
    chk_x("i16_5", d2r_fp80_from_i16(5), 0, BIAS + 2, 0xA000000000000000ull);
    chk_x("i64_2p63m1_odd", d2r_fp80_from_i64((int64_t)0x7000000000000001ll), 0,
          BIAS + 62, 0xE000000000000002ull);

    uint32_t f;
    f = 0;
    chk_x("f64_one", d2r_fp80_from_f64_bits(0x3FF0000000000000ull, &f), 0, BIAS, J);
    chk_fl("f64_one_flags", f, 0, ALLF);
    f = 0;
    chk_x("f64_min_sub", d2r_fp80_from_f64_bits(1, &f), 0, BIAS - 1074, J);
    chk_fl("f64_min_sub_DE", f, DE, ALLF);
    f = 0;
    chk_x("f64_max_sub", d2r_fp80_from_f64_bits(0x000FFFFFFFFFFFFFull, &f), 0,
          BIAS - 1023, 0xFFFFFFFFFFFFF000ull);
    chk_x("f64_max", d2r_fp80_from_f64_bits(0x7FEFFFFFFFFFFFFFull, &f), 0,
          BIAS + 1023, 0xFFFFFFFFFFFFF800ull);
    chk_x("f64_neg_zero", d2r_fp80_from_f64_bits(0x8000000000000000ull, &f), 1, 0, 0);
    chk_x("f64_ninf", d2r_fp80_from_f64_bits(0xFFF0000000000000ull, &f), 1,
          0x7FFF, J);
    f = 0;
    chk_x("f64_snan", d2r_fp80_from_f64_bits(0x7FF0000000000001ull, &f), 0,
          0x7FFF, 0xC000000000000800ull);
    chk_fl("f64_snan_IE", f, IE, ALLF);
    f = 0;
    chk_x("f64_qnan", d2r_fp80_from_f64_bits(0xFFF8000000000000ull, &f), 1,
          0x7FFF, 0xC000000000000000ull);
    chk_fl("f64_qnan_noflags", f, 0, ALLF);
    f = 0;
    chk_x("f32_min_sub", d2r_fp80_from_f32_bits(1, &f), 0, BIAS - 149, J);
    chk_fl("f32_min_sub_DE", f, DE, ALLF);
    chk_x("f32_1p5", d2r_fp80_from_f32_bits(0x3FC00000u, &f), 0, BIAS,
          0xC000000000000000ull);
    chk_x("f32_max", d2r_fp80_from_f32_bits(0x7F7FFFFFu, &f), 0, BIAS + 127,
          0xFFFFFF0000000000ull);
}

/* ---- FST m64 / m32: direct rounding ----------------------------------------- */

static void test_store(void) {
    g_section = "store";
    uint32_t f;
    struct { const char *n; d2r_fp80 x; int rc; uint64_t want; uint32_t fl; } v[] = {
        {"one", P2(0), RN, 0x3FF0000000000000ull, 0},
        {"tie_even_down", X(0, BIAS, J | (1ull << 10)), RN, 0x3FF0000000000000ull, PE},
        {"above_tie", X(0, BIAS, J | (1ull << 10) | 1), RN, 0x3FF0000000000001ull, PE | C1},
        {"below_tie", X(0, BIAS, J | ((1ull << 10) - 1)), RN, 0x3FF0000000000000ull, PE},
        {"tie_odd_up", X(0, BIAS, J | (3ull << 10)), RN, 0x3FF0000000000002ull, PE | C1},
        {"ru_tiny", X(0, BIAS, J | 1), RU, 0x3FF0000000000001ull, PE | C1},
        {"rd_neg_tiny", X(1, BIAS, J | 1), RD, 0xBFF0000000000001ull, PE | C1},
        {"rd_pos_tiny", X(0, BIAS, J | 1), RD, 0x3FF0000000000000ull, PE},
        {"rz_neg", X(1, BIAS, J | 0x7FF), RZ, 0xBFF0000000000000ull, PE},
        {"carry_to_2", X(0, BIAS, ~0ull), RN, 0x4000000000000000ull, PE | C1},
        {"ovf_rn", P2(1024), RN, 0x7FF0000000000000ull, OE | PE | C1},
        {"ovf_rz", P2(1024), RZ, 0x7FEFFFFFFFFFFFFFull, OE | PE},
        {"ovf_rd_pos", P2(1024), RD, 0x7FEFFFFFFFFFFFFFull, OE | PE},
        {"ovf_ru_neg", X(1, BIAS + 1024, J), RU, 0xFFEFFFFFFFFFFFFFull, OE | PE},
        {"ovf_rd_neg", X(1, BIAS + 1024, J), RD, 0xFFF0000000000000ull, OE | PE | C1},
        /* max finite + half ulp: tie, odd lsb -> overflows in RN */
        {"ovf_by_round", X(0, BIAS + 1023, ~0ull << 10), RN, 0x7FF0000000000000ull,
         OE | PE | C1},
        {"max_minus", X(0, BIAS + 1023, (~0ull << 11) | 0x3FF), RN,
         0x7FEFFFFFFFFFFFFFull, PE},
        {"sub_half_min_tie", P2(-1075), RN, 0, UE | PE},
        {"sub_half_min_plus", X(0, BIAS - 1075, J | 1), RN, 1, UE | PE | C1},
        {"sub_3half_tie", X(0, BIAS - 1074, 0xC000000000000000ull), RN, 2, UE | PE | C1},
        {"sub_ru_tiny", P2(-16000), RU, 1, UE | PE | C1},
        {"sub_rd_tiny", P2(-16000), RD, 0, UE | PE},
        {"sub_exact", P2(-1074), RN, 1, 0},
        {"sub_exact_big", X(0, BIAS - 1023, 0xFFFFFFFFFFFFF000ull), RN,
         0x000FFFFFFFFFFFFFull, 0},
        /* 2^-1022 (1 - 2^-61): tiny before rounding, rounds to the min
         * normal. Tininess-after-rounding policy => no UE. */
        {"sub_to_min_normal", X(0, BIAS - 1023, ~0ull << 3), RN,
         0x0010000000000000ull, PE | C1},
        {"qnan_payload", X(0, 0x7FFF, 0xC000000000000800ull), RN,
         0x7FF8000000000001ull, 0},
        {"snan_quiet", X(1, 0x7FFF, 0x8000000000001800ull), RN,
         0xFFF8000000000003ull, IE},
        {"unsupported", X(0, 0x3FFF, 1), RN, 0xFFF8000000000000ull, IE},
        {"inf", X(1, 0x7FFF, J), RN, 0xFFF0000000000000ull, 0},
        {"neg_zero", X(1, 0, 0), RN, 0x8000000000000000ull, 0},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) {
        f = 0;
        chk_u(v[i].n, d2r_fp80_to_f64_bits(v[i].x, v[i].rc, &f), v[i].want);
        char n[64];
        snprintf(n, sizeof n, "%s_flags", v[i].n);
        chk_fl(n, f, v[i].fl, ALLF);
    }

    struct { const char *n; d2r_fp80 x; int rc; uint32_t want; uint32_t fl; } s[] = {
        {"f32_tie", X(0, BIAS, J | (1ull << 39)), RN, 0x3F800000u, PE},
        {"f32_tie_odd", X(0, BIAS, J | (3ull << 39)), RN, 0x3F800002u, PE | C1},
        {"f32_ru", X(0, BIAS, J | 1), RU, 0x3F800001u, PE | C1},
        {"f32_flt_max_tie", X(0, BIAS + 127, ~0ull << 39), RN, 0x7F800000u,
         OE | PE | C1},
        {"f32_flt_max_rz", X(0, BIAS + 127, ~0ull << 39), RZ, 0x7F7FFFFFu, PE},
        {"f32_min_sub", P2(-149), RN, 1, 0},
        {"f32_sub_tie", X(0, BIAS - 149, 0xC000000000000000ull), RN, 2, UE | PE | C1},
        {"f32_nan", X(1, 0x7FFF, 0xC000010000000000ull), RN, 0xFFC00001u, 0},
        {"f32_indefinite", d2r_fp80_indefinite(), RN, 0xFFC00000u, 0},
    };
    for (size_t i = 0; i < sizeof s / sizeof s[0]; ++i) {
        f = 0;
        chk_u(s[i].n, d2r_fp80_to_f32_bits(s[i].x, s[i].rc, &f), s[i].want);
        char n[64];
        snprintf(n, sizeof n, "%s_flags", s[i].n);
        chk_fl(n, f, s[i].fl, ALLF);
    }
}

/* ---- FADD / FSUB ------------------------------------------------------------ */

static void test_addsub(void) {
    g_section = "addsub";
    uint32_t f;
    d2r_fp80 one = P2(0);
    struct { const char *n; d2r_fp80 a, b; int sub, prec, rc; int s; unsigned e;
             uint64_t sig; uint32_t fl; } v[] = {
        {"pc64_tie_even", one, P2(-64), 0, 64, RN, 0, BIAS, J, PE},
        {"pc64_above_tie", one, X(0, BIAS - 64, J | (1ull << 27)), 0, 64, RN, 0,
         BIAS, J | 1, PE | C1},
        {"pc64_tie_odd", X(0, BIAS, J | 1), P2(-64), 0, 64, RN, 0, BIAS, J | 2,
         PE | C1},
        {"carry_exact", X(0, BIAS, ~0ull), P2(-63), 0, 64, RN, 0, BIAS + 1, J, 0},
        {"carry_round", X(0, BIAS, ~0ull), P2(-64), 0, 64, RN, 0, BIAS + 1, J,
         PE | C1},
        {"ru_far", one, P2(-100), 0, 64, RU, 0, BIAS, J | 1, PE | C1},
        {"rd_far_neg", X(1, BIAS, J), X(1, BIAS - 100, J), 0, 64, RD, 1, BIAS,
         J | 1, PE | C1},
        {"rz_far", one, P2(-100), 0, 64, RZ, 0, BIAS, J, PE},
        /* exponent gaps beyond the 128-bit alignment window: only the
         * sticky bit carries the discarded operand */
        {"ru_beyond_window", one, P2(-200), 0, 64, RU, 0, BIAS, J | 1, PE | C1},
        {"rd_borrow_beyond_window", one, P2(-200), 1, 64, RD, 0, BIAS - 1, ~0ull, PE},
        /* 1 + 2^-64 + 2^-127: the 2^-127 bit leaves the shift window, so
         * only the sticky bit breaks the tie upward */
        {"rn_tie_broken_by_sticky", one, X(0, BIAS - 64, J | 1), 0, 64, RN, 0,
         BIAS, J | 1, PE | C1},
        {"borrow_rn", one, P2(-100), 1, 64, RN, 0, BIAS, J, PE | C1},
        {"borrow_rd", one, P2(-100), 1, 64, RD, 0, BIAS - 1, ~0ull, PE},
        {"borrow_rz", one, P2(-100), 1, 64, RZ, 0, BIAS - 1, ~0ull, PE},
        {"borrow_ru", one, P2(-100), 1, 64, RU, 0, BIAS, J, PE | C1},
        {"x_minus_x", one, one, 1, 64, RN, 0, 0, 0, 0},
        {"x_minus_x_rd", one, one, 1, 64, RD, 1, 0, 0, 0},
        {"nz_plus_nz", X(1, 0, 0), X(1, 0, 0), 0, 64, RN, 1, 0, 0, 0},
        {"pz_plus_nz", X(0, 0, 0), X(1, 0, 0), 0, 64, RN, 0, 0, 0, 0},
        {"pz_plus_nz_rd", X(0, 0, 0), X(1, 0, 0), 0, 64, RD, 1, 0, 0, 0},
        {"zero_plus_x_pc53_rounds", X(0, 0, 0), X(0, BIAS, J | 0x400), 0, 53, RN,
         0, BIAS, J, PE},
        {"pc24_tie", one, P2(-24), 0, 24, RN, 0, BIAS, J, PE},
        {"pc24_tie_odd", X(0, BIAS, J | (1ull << 40)), P2(-24), 0, 24, RN, 0, BIAS,
         J | (2ull << 40), PE | C1},
        {"pc53_rz", one, X(0, BIAS - 53, ~0ull), 0, 53, RZ, 0, BIAS, J, PE},
        {"pc53_ext_ovf", X(0, 0x7FFE, ~0ull << 11), X(0, 0x7FFE - 53, J), 0, 53,
         RN, 0, 0x7FFF, J, OE | PE | C1},
        {"pc53_ext_ovf_rz", X(0, 0x7FFE, ~0ull << 11), X(0, 0x7FFE - 53, J), 0, 53,
         RZ, 0, 0x7FFE, ~0ull << 11, PE},
        {"pc53_ext_max_rz_overflow", X(0, 0x7FFE, ~0ull << 11), X(0, 0x7FFE, J), 0,
         53, RZ, 0, 0x7FFE, ~0ull << 11, OE | PE},
        {"pc64_ovf_ru_neg", X(1, 0x7FFE, J), X(1, 0x7FFE, J), 0, 64, RU, 1, 0x7FFE,
         ~0ull, OE | PE},
        {"denorm_exact", X(0, 1, J), X(0, 0, 1), 1, 64, RN, 0, 0,
         0x7FFFFFFFFFFFFFFFull, DE},
        {"denorm_sum_to_normal", X(0, 0, 0x4000000000000000ull),
         X(0, 0, 0x4000000000000000ull), 0, 64, RN, 0, 1, J, DE},
        {"pseudo_denorm_operand", X(0, 0, J), X(0, 1, J), 0, 64, RN, 0, 2, J, DE},
        {"inf_plus_x", X(0, 0x7FFF, J), one, 0, 64, RN, 0, 0x7FFF, J, 0},
        {"inf_minus_inf", X(0, 0x7FFF, J), X(0, 0x7FFF, J), 1, 64, RN, 1, 0x7FFF,
         0xC000000000000000ull, IE},
        {"unnormal", X(0, 0x3FFF, 0x4000000000000000ull), one, 0, 64, RN, 1, 0x7FFF,
         0xC000000000000000ull, IE},
        {"nan_q_vs_s", X(0, 0x7FFF, 0xC000000000000001ull),
         X(0, 0x7FFF, 0x80000000000000FFull), 0, 64, RN, 0, 0x7FFF,
         0xC000000000000001ull, IE},
        {"nan_s_vs_s_larger", X(0, 0x7FFF, 0x8000000000000001ull),
         X(1, 0x7FFF, 0x80000000000000FFull), 0, 64, RN, 1, 0x7FFF,
         0xC0000000000000FFull, IE},
        {"nan_q_vs_q_larger", X(0, 0x7FFF, 0xC000000000000001ull),
         X(1, 0x7FFF, 0xC0000000000000FFull), 0, 64, RN, 1, 0x7FFF,
         0xC0000000000000FFull, 0},
        /* equal significands: positive sign chosen (documented policy) */
        {"nan_equal_sig_policy", X(1, 0x7FFF, 0xC000000000000007ull),
         X(0, 0x7FFF, 0xC000000000000007ull), 0, 64, RN, 0, 0x7FFF,
         0xC000000000000007ull, 0},
        {"nan_one_snan", one, X(1, 0x7FFF, 0x8000000000000005ull), 0, 64, RN, 1,
         0x7FFF, 0xC000000000000005ull, IE},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) {
        f = 0;
        d2r_fp80_ctl c = C(v[i].prec, v[i].rc);
        d2r_fp80 r = v[i].sub ? d2r_fp80_sub(v[i].a, v[i].b, c, &f)
                              : d2r_fp80_add(v[i].a, v[i].b, c, &f);
        chk_x(v[i].n, r, v[i].s, v[i].e, v[i].sig);
        char n[64];
        snprintf(n, sizeof n, "%s_flags", v[i].n);
        chk_fl(n, f, v[i].fl, ALLF);
    }
    /* Commutativity of the operand roles for finite values. */
    f = 0;
    chk_x("commute", d2r_fp80_add(P2(-64), one, C(64, RN), &f), 0, BIAS, J);
}

/* ---- FMUL / FDIV --------------------------------------------------------------- */

static void test_muldiv(void) {
    g_section = "muldiv";
    uint32_t f;
    d2r_fp80 one = P2(0), three = d2r_fp80_from_i32(3);
    d2r_fp80 one_eps = X(0, BIAS, J | 1), two_m = X(0, BIAS, ~0ull);
    struct { const char *n; d2r_fp80 a, b; int div, prec, rc; int s; unsigned e;
             uint64_t sig; uint32_t fl; } v[] = {
        {"sq_eps_rn", one_eps, one_eps, 0, 64, RN, 0, BIAS, J | 2, PE},
        {"sq_eps_ru", one_eps, one_eps, 0, 64, RU, 0, BIAS, J | 3, PE | C1},
        {"sq_2m_rn", two_m, two_m, 0, 64, RN, 0, BIAS + 1, ~1ull, PE},
        {"sq_2m_ru", two_m, two_m, 0, 64, RU, 0, BIAS + 1, ~0ull, PE | C1},
        {"mul_exact_int", d2r_fp80_from_i64(0xFFFFFFFFll), d2r_fp80_from_i64(0xFFFFFFFFll),
         0, 64, RN, 0, BIAS + 63, 0xFFFFFFFE00000001ull, 0},
        {"mul_neg", X(1, BIAS, J), three, 0, 64, RN, 1, BIAS + 1,
         0xC000000000000000ull, 0},
        {"mul_ovf", P2(16000), P2(1000), 0, 64, RN, 0, 0x7FFF, J, OE | PE | C1},
        {"mul_to_denorm_exact", P2(-16000), P2(-400), 0, 64, RN, 0, 0,
         1ull << 45, 0},
        {"mul_denorm_pc53", X(0, 0, 0x4000000000000008ull), one, 0, 53, RN, 0, 0,
         0x4000000000000000ull, DE | UE | PE},
        {"mul_inf_zero", X(0, 0x7FFF, J), X(1, 0, 0), 0, 64, RN, 1, 0x7FFF,
         0xC000000000000000ull, IE},
        {"third_pc64_rn", one, three, 1, 64, RN, 0, BIAS - 2, 0xAAAAAAAAAAAAAAABull,
         PE | C1},
        {"third_pc64_rz", one, three, 1, 64, RZ, 0, BIAS - 2, 0xAAAAAAAAAAAAAAAAull, PE},
        {"third_pc53_rn", one, three, 1, 53, RN, 0, BIAS - 2, 0xAAAAAAAAAAAAA800ull, PE},
        {"two_thirds_pc24", P2(1), three, 1, 24, RN, 0, BIAS - 1,
         0xAAAAAB0000000000ull, PE | C1},
        {"div_exact", d2r_fp80_from_i32(12), three, 1, 64, RN, 0, BIAS + 2, J, 0},
        {"div_sa_lt_sb", one, X(0, BIAS, 0xC000000000000000ull), 1, 64, RZ, 0,
         BIAS - 1, 0xAAAAAAAAAAAAAAAAull, PE},
        {"div_denorm_exact", P2(-16382), P2(20), 1, 64, RN, 0, 0, 1ull << 43, 0},
        /* 1/(2^64-1) = 2^-64 (1 + 2^-64 + 2^-128 + ...): the 128-bit
         * quotient is an exact PC64 tie; only the remainder breaks it. */
        {"div_tie_broken_by_remainder", one, X(0, BIAS + 63, ~0ull), 1, 64, RN, 0,
         BIAS - 64, J | 1, PE | C1},
        {"div_remainder_rd", one, X(0, BIAS + 63, ~0ull), 1, 64, RD, 0,
         BIAS - 64, J, PE},
        {"div_by_zero", one, X(1, 0, 0), 1, 64, RN, 1, 0x7FFF, J, ZE},
        {"zero_by_zero", X(0, 0, 0), X(0, 0, 0), 1, 64, RN, 1, 0x7FFF,
         0xC000000000000000ull, IE},
        {"inf_by_inf", X(0, 0x7FFF, J), X(1, 0x7FFF, J), 1, 64, RN, 1, 0x7FFF,
         0xC000000000000000ull, IE},
        {"x_by_inf", one, X(1, 0x7FFF, J), 1, 64, RN, 1, 0, 0, 0},
        {"denorm_divisor", P2(-16000), X(0, 0, 1), 1, 64, RN, 0, BIAS + 445, J, DE},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) {
        f = 0;
        d2r_fp80_ctl c = C(v[i].prec, v[i].rc);
        d2r_fp80 r = v[i].div ? d2r_fp80_div(v[i].a, v[i].b, c, &f)
                              : d2r_fp80_mul(v[i].a, v[i].b, c, &f);
        chk_x(v[i].n, r, v[i].s, v[i].e, v[i].sig);
        char n[64];
        snprintf(n, sizeof n, "%s_flags", v[i].n);
        chk_fl(n, f, v[i].fl, ALLF);
    }
}

/* ---- FRNDINT / FIST ----------------------------------------------------------- */

static void test_rounding(void) {
    g_section = "frndint";
    /* value table as (sign, exp, sig); expected per RC: RN RD RU RZ */
    struct { const char *n; d2r_fp80 x; struct { int s; unsigned e; uint64_t sig; } r[4]; } v[] = {
        {"2.5", X(0, BIAS + 1, 0xA000000000000000ull),
         {{0, BIAS + 1, J}, {0, BIAS + 1, J}, {0, BIAS + 1, 0xC000000000000000ull},
          {0, BIAS + 1, J}}},
        {"3.5", X(0, BIAS + 1, 0xE000000000000000ull),
         {{0, BIAS + 2, J}, {0, BIAS + 1, 0xC000000000000000ull}, {0, BIAS + 2, J},
          {0, BIAS + 1, 0xC000000000000000ull}}},
        {"-2.5", X(1, BIAS + 1, 0xA000000000000000ull),
         {{1, BIAS + 1, J}, {1, BIAS + 1, 0xC000000000000000ull}, {1, BIAS + 1, J},
          {1, BIAS + 1, J}}},
        {"0.5", P2(-1), {{0, 0, 0}, {0, 0, 0}, {0, BIAS, J}, {0, 0, 0}}},
        {"-0.25", X(1, BIAS - 2, J), {{1, 0, 0}, {1, BIAS, J}, {1, 0, 0}, {1, 0, 0}}},
        {"0.75", X(0, BIAS - 1, 0xC000000000000000ull),
         {{0, BIAS, J}, {0, 0, 0}, {0, BIAS, J}, {0, 0, 0}}},
        {"denorm", X(0, 0, 1), {{0, 0, 0}, {0, 0, 0}, {0, BIAS, J}, {0, 0, 0}}},
        {"2^63-0.5", X(0, BIAS + 62, ~0ull),
         {{0, BIAS + 63, J}, {0, BIAS + 62, ~1ull}, {0, BIAS + 63, J},
          {0, BIAS + 62, ~1ull}}},
        {"2^70", P2(70), {{0, BIAS + 70, J}, {0, BIAS + 70, J}, {0, BIAS + 70, J},
                          {0, BIAS + 70, J}}},
        {"-0", X(1, 0, 0), {{1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}}},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i)
        for (int rc = 0; rc < 4; ++rc) {
            uint32_t f = 0;
            char n[64];
            snprintf(n, sizeof n, "%s_rc%d", v[i].n, rc);
            chk_x(n, d2r_fp80_round_int(v[i].x, C(53, rc), &f), v[i].r[rc].s,
                  v[i].r[rc].e, v[i].r[rc].sig);
        }
    uint32_t f = 0;
    d2r_fp80_round_int(P2(70), C(64, RN), &f);
    chk_fl("exact_no_flags", f, 0, ALLF);
    f = 0;
    d2r_fp80_round_int(X(0, BIAS + 1, 0xE000000000000000ull), C(64, RN), &f);
    chk_fl("3.5_flags", f, PE | C1, ALLF);
    f = 0;
    d2r_fp80_round_int(X(0, 0x7FFF, 0x8000000000000001ull), C(64, RN), &f);
    chk_fl("snan_IE", f, IE, ALLF);

    g_section = "fist";
    struct { const char *n; d2r_fp80 x; int w, rc; int64_t want; uint32_t fl; } t[] = {
        {"2.5_rn", X(0, BIAS + 1, 0xA000000000000000ull), 32, RN, 2, PE},
        {"3.5_rn", X(0, BIAS + 1, 0xE000000000000000ull), 32, RN, 4, PE | C1},
        {"-2.5_rd", X(1, BIAS + 1, 0xA000000000000000ull), 32, RD, -3, PE | C1},
        {"-2.5_rz", X(1, BIAS + 1, 0xA000000000000000ull), 32, RZ, -2, PE},
        {"32767.5_rn_ovf", X(0, BIAS + 14, 0xFFFF000000000000ull), 16, RN, INT16_MIN, IE},
        {"32767.5_rz", X(0, BIAS + 14, 0xFFFF000000000000ull), 16, RZ, 32767, PE},
        {"-32768.5_rn", X(1, BIAS + 15, 0x8000800000000000ull), 16, RN, -32768, PE},
        {"-32768.5_rd_ovf", X(1, BIAS + 15, 0x8000800000000000ull), 16, RD, INT16_MIN, IE},
        {"2^31", P2(31), 32, RN, INT32_MIN, IE},
        {"-2^31", X(1, BIAS + 31, J), 32, RN, INT32_MIN, 0},
        {"2^63", P2(63), 64, RN, INT64_MIN, IE},
        {"-2^63", X(1, BIAS + 63, J), 64, RN, INT64_MIN, 0},
        {"2^63-1", X(0, BIAS + 62, ~1ull), 64, RN, INT64_MAX, 0},
        {"2^63-0.5_rn_ovf", X(0, BIAS + 62, ~0ull), 64, RN, INT64_MIN, IE},
        {"2^63-0.5_rz", X(0, BIAS + 62, ~0ull), 64, RZ, INT64_MAX, PE},
        {"2^64", P2(64), 64, RZ, INT64_MIN, IE},
        {"nan", d2r_fp80_indefinite(), 32, RN, INT32_MIN, IE},
        {"inf", X(0, 0x7FFF, J), 16, RN, INT16_MIN, IE},
        {"half_ru", P2(-1), 32, RU, 1, PE | C1},
        {"tiny_neg_rd", X(1, BIAS - 30, J), 64, RD, -1, PE | C1},
        {"neg_zero", X(1, 0, 0), 32, RN, 0, 0},
        {"fild_roundtrip", d2r_fp80_from_i64(-123456789012345ll), 64, RN,
         -123456789012345ll, 0},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; ++i) {
        f = 0;
        chk_u(t[i].n, (uint64_t)d2r_fp80_to_int(t[i].x, t[i].w, t[i].rc, &f),
              (uint64_t)t[i].want);
        char n[64];
        snprintf(n, sizeof n, "%s_flags", t[i].n);
        chk_fl(n, f, t[i].fl, ALLF);
    }
}

/* ---- FSCALE --------------------------------------------------------------------- */

static void test_fscale(void) {
    g_section = "fscale";
    d2r_fp80 one = P2(0), d2875 = X(0, BIAS + 1, 0xB800000000000000ull);
    struct { const char *n; d2r_fp80 a, b; int rc; int s; unsigned e; uint64_t sig;
             uint32_t fl; } v[] = {
        {"trunc_pos", one, d2875, RN, 0, BIAS + 2, J, 0},
        {"trunc_neg", one, d2r_fp80_neg(d2875), RN, 0, BIAS - 2, J, 0},
        {"frac_only", X(1, BIAS, 0xC000000000000000ull), P2(-1), RN, 1, BIAS,
         0xC000000000000000ull, 0},
        {"sub_tie_even", X(0, BIAS, 0xC000000000000000ull), d2r_fp80_from_i32(-16445),
         RN, 0, 0, 2, UE | PE | C1},
        {"sub_tie_rd", X(0, BIAS, 0xC000000000000000ull), d2r_fp80_from_i32(-16445),
         RD, 0, 0, 1, UE | PE},
        {"sub_exact", one, d2r_fp80_from_i32(-16445), RN, 0, 0, 1, 0},
        {"under_to_zero", one, d2r_fp80_from_i32(-20000), RN, 0, 0, 0, UE | PE},
        {"over", one, d2r_fp80_from_i32(20000), RN, 0, 0x7FFF, J, OE | PE | C1},
        {"over_rz", one, d2r_fp80_from_i32(20000), RZ, 0, 0x7FFE, ~0ull, OE | PE},
        {"huge_exp_operand", one, P2(200), RN, 0, 0x7FFF, J, OE | PE | C1},
        {"pinf_exp", X(1, BIAS, J), X(0, 0x7FFF, J), RN, 1, 0x7FFF, J, 0},
        {"ninf_exp", one, X(1, 0x7FFF, J), RN, 0, 0, 0, 0},
        {"zero_pinf", X(1, 0, 0), X(0, 0x7FFF, J), RN, 1, 0x7FFF,
         0xC000000000000000ull, IE},
        {"inf_ninf", X(0, 0x7FFF, J), X(1, 0x7FFF, J), RN, 1, 0x7FFF,
         0xC000000000000000ull, IE},
        {"zero_finite", X(1, 0, 0), P2(10), RN, 1, 0, 0, 0},
        {"inf_finite", X(0, 0x7FFF, J), X(1, BIAS + 10, J), RN, 0, 0x7FFF, J, 0},
        {"denorm_up", X(0, 0, 1), d2r_fp80_from_i32(16445), RN, 0, BIAS, J, DE},
        {"pc_ignored_64bit", X(0, BIAS, ~0ull), one, RN, 0, BIAS + 1, ~0ull, 0},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) {
        uint32_t f = 0;
        d2r_fp80 r = d2r_fp80_scale(v[i].a, v[i].b, C(24, v[i].rc), &f);
        chk_x(v[i].n, r, v[i].s, v[i].e, v[i].sig);
        char n[64];
        snprintf(n, sizeof n, "%s_flags", v[i].n);
        chk_fl(n, f, v[i].fl, ALLF);
    }
}

/* ---- FCOM / FUCOM ----------------------------------------------------------- */

static void test_compare(void) {
    g_section = "compare";
    d2r_fp80 qn = X(0, 0x7FFF, 0xC000000000000000ull);
    d2r_fp80 sn = X(0, 0x7FFF, 0x8000000000000001ull);
    struct { const char *n; d2r_fp80 a, b; int sig; d2r_fp80_cmp want; uint32_t fl; } v[] = {
        {"eq", P2(3), P2(3), 1, D2R_FP80_EQ, 0},
        {"zeros", X(1, 0, 0), X(0, 0, 0), 1, D2R_FP80_EQ, 0},
        {"low_bit", X(0, BIAS, J | 1), P2(0), 0, D2R_FP80_GT, 0},
        {"neg_order", X(1, BIAS, J), X(1, BIAS + 1, J), 0, D2R_FP80_GT, 0},
        {"neg_low_bit", X(1, BIAS, J | 1), X(1, BIAS, J), 0, D2R_FP80_LT, 0},
        {"sign", X(1, BIAS, J), P2(-100), 0, D2R_FP80_LT, 0},
        {"inf_vs_max", X(0, 0x7FFF, J), X(0, 0x7FFE, ~0ull), 0, D2R_FP80_GT, 0},
        {"ninf_vs_nmax", X(1, 0x7FFF, J), X(1, 0x7FFE, ~0ull), 0, D2R_FP80_LT, 0},
        {"denorm_vs_zero", X(0, 0, 1), X(1, 0, 0), 0, D2R_FP80_GT, DE},
        {"denorm_vs_min_normal", X(0, 0, ~0ull >> 1), X(0, 1, J), 0, D2R_FP80_LT, DE},
        {"pseudo_denorm_eq", X(0, 0, J), X(0, 1, J), 0, D2R_FP80_EQ, DE},
        {"qnan_fucom", qn, P2(0), 0, D2R_FP80_UNORDERED, 0},
        {"qnan_fcom", qn, P2(0), 1, D2R_FP80_UNORDERED, IE},
        {"snan_fucom", P2(0), sn, 0, D2R_FP80_UNORDERED, IE},
        {"unnormal", X(0, 0x3FFF, 1), P2(0), 0, D2R_FP80_UNORDERED, IE},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) {
        uint32_t f = 0;
        chk_u(v[i].n, d2r_fp80_compare(v[i].a, v[i].b, v[i].sig, &f), v[i].want);
        char n[64];
        snprintf(n, sizeof n, "%s_flags", v[i].n);
        chk_fl(n, f, v[i].fl, ALLF);
    }
}

/* ---- exact integer identities (pseudo-random, deterministic) ----------- */

static uint64_t g_rng = 0x9E3779B97F4A7C15ull;
static uint64_t rnd(void) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return g_rng;
}

static void test_integer_identities(void) {
    g_section = "int_identity";
    int bad = 0, n = 0;
    for (int i = 0; i < 200000; ++i) {
        int64_t a = (int64_t)(rnd() >> 2) * ((rnd() & 1) ? 1 : -1);
        int64_t b = (int64_t)(rnd() >> 2) * ((rnd() & 1) ? 1 : -1);
        int rc = (int)(rnd() & 3);
        uint32_t f = 0;
        /* |a|,|b| < 2^62: a+b and a-b are exact in 64 bits. */
        d2r_fp80 s = d2r_fp80_add(d2r_fp80_from_i64(a), d2r_fp80_from_i64(b),
                                  C(64, rc), &f);
        d2r_fp80 w = d2r_fp80_from_i64(a + b);
        n++;
        if (s.se != w.se || s.sig != w.sig || (f & PE)) {
            if (!(a + b == 0 && s.sig == 0 && w.sig == 0)) bad++;
        }
        d2r_fp80 d = d2r_fp80_sub(d2r_fp80_from_i64(a), d2r_fp80_from_i64(b),
                                  C(64, rc), &f);
        d2r_fp80 wd = d2r_fp80_from_i64(a - b);
        n++;
        if ((d.se != wd.se || d.sig != wd.sig) && !(a == b)) bad++;
        /* 31-bit products are exact. */
        int64_t x = a >> 31, y = b >> 32;
        d2r_fp80 p = d2r_fp80_mul(d2r_fp80_from_i64(x), d2r_fp80_from_i64(y),
                                  C(64, rc), &f);
        d2r_fp80 wp = d2r_fp80_from_i64(x * y);
        n++;
        if ((p.se != wp.se || p.sig != wp.sig) && x * y != 0) bad++;
        /* exact quotient: (x*y)/y == x when y != 0 */
        if (y != 0) {
            d2r_fp80 q = d2r_fp80_div(wp, d2r_fp80_from_i64(y), C(64, rc), &f);
            d2r_fp80 wq = d2r_fp80_from_i64(x);
            n++;
            if ((q.se != wq.se || q.sig != wq.sig) && x != 0) bad++;
            /* FIST round trip */
            n++;
            if (d2r_fp80_to_int(d2r_fp80_from_i64(a), 64, rc, NULL) != a) bad++;
        }
    }
    g_total++;
    if (bad) {
        fail_hdr("random_exact");
        printf("%d of %d\n", bad, n);
    }
    printf("INFO int_identity samples=%d mismatches=%d\n", n, bad);
}

/* ---- differential vs host IEEE binary64/binary32 (separate section) ----- */

static double bits_d(uint64_t b) { double d; memcpy(&d, &b, 8); return d; }
static uint64_t d_bits(double d) { uint64_t b; memcpy(&b, &d, 8); return b; }
static float bits_f(uint32_t b) { float d; memcpy(&d, &b, 4); return d; }
static uint32_t f_bits(float d) { uint32_t b; memcpy(&b, &d, 4); return b; }

static uint64_t rand_double_bits(void) {
    /* Moderate exponents; significands biased toward short patterns that
     * create ties and carries. */
    uint64_t e = 1023 - 60 + (rnd() % 121);
    uint64_t frac;
    switch (rnd() & 3) {
    case 0: frac = rnd() & 0xFFFFFFFFFFFFFull; break;
    case 1: frac = (rnd() & 0xFF) << (rnd() % 45); break;
    case 2: frac = 0xFFFFFFFFFFFFFull ^ ((rnd() & 0xF) << (rnd() % 49)); break;
    default: frac = rnd() & 1; break;
    }
    return ((rnd() & 1) << 63) | (e << 52) | (frac & 0xFFFFFFFFFFFFFull);
}

static const int host_mode[4] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD,
                                 FE_TOWARDZERO};

static volatile double vd_a, vd_b;
static volatile float vf_a, vf_b;

static void test_differential(void) {
    g_section = "differential";
    long n = 0, bad = 0;
    for (int i = 0; i < 400000; ++i) {
        uint64_t ab = rand_double_bits(), bb = rand_double_bits();
        int rc = i & 3, op = (i >> 2) & 3;
        vd_a = bits_d(ab);
        vd_b = bits_d(bb);
        fesetround(host_mode[rc]);
        double h;
        switch (op) {
        case 0: h = vd_a + vd_b; break;
        case 1: h = vd_a - vd_b; break;
        case 2: h = vd_a * vd_b; break;
        default: h = vd_a / vd_b; break;
        }
        fesetround(FE_TONEAREST);
        d2r_fp80 a = d2r_fp80_from_f64_bits(ab, NULL);
        d2r_fp80 b = d2r_fp80_from_f64_bits(bb, NULL);
        d2r_fp80_ctl c = C(53, rc);
        d2r_fp80 r = op == 0 ? d2r_fp80_add(a, b, c, NULL)
                   : op == 1 ? d2r_fp80_sub(a, b, c, NULL)
                   : op == 2 ? d2r_fp80_mul(a, b, c, NULL)
                             : d2r_fp80_div(a, b, c, NULL);
        /* PC53 result is already a binary64 value; narrowing is exact. */
        uint32_t f = 0;
        uint64_t got = d2r_fp80_to_f64_bits(r, RN, &f);
        n++;
        if (got != d_bits(h) || (f & PE)) {
            if (bad < 5)
                printf("DIFF f64 op=%d rc=%d a=%016llx b=%016llx got=%016llx host=%016llx\n",
                       op, rc, (unsigned long long)ab, (unsigned long long)bb,
                       (unsigned long long)got, (unsigned long long)d_bits(h));
            bad++;
        }
        /* PC24 vs host float on the binary32 parts of the same bits. */
        uint32_t fa = (uint32_t)(ab >> 32), fb = (uint32_t)(bb >> 32);
        if (((fa >> 23) & 0xFF) < 80 || ((fa >> 23) & 0xFF) > 175) continue;
        if (((fb >> 23) & 0xFF) < 80 || ((fb >> 23) & 0xFF) > 175) continue;
        vf_a = bits_f(fa);
        vf_b = bits_f(fb);
        fesetround(host_mode[rc]);
        float hf;
        switch (op) {
        case 0: hf = vf_a + vf_b; break;
        case 1: hf = vf_a - vf_b; break;
        case 2: hf = vf_a * vf_b; break;
        default: hf = vf_a / vf_b; break;
        }
        fesetround(FE_TONEAREST);
        a = d2r_fp80_from_f32_bits(fa, NULL);
        b = d2r_fp80_from_f32_bits(fb, NULL);
        c = C(24, rc);
        r = op == 0 ? d2r_fp80_add(a, b, c, NULL)
          : op == 1 ? d2r_fp80_sub(a, b, c, NULL)
          : op == 2 ? d2r_fp80_mul(a, b, c, NULL)
                    : d2r_fp80_div(a, b, c, NULL);
        f = 0;
        uint32_t gotf = d2r_fp80_to_f32_bits(r, RN, &f);
        n++;
        if (gotf != f_bits(hf) || (f & PE)) {
            if (bad < 5)
                printf("DIFF f32 op=%d rc=%d a=%08x b=%08x got=%08x host=%08x\n",
                       op, rc, fa, fb, gotf, f_bits(hf));
            bad++;
        }
    }
    g_total++;
    if (bad) {
        fail_hdr("host_ieee");
        printf("%ld of %ld\n", bad, n);
    }
    printf("INFO differential samples=%ld mismatches=%ld\n", n, bad);
}

int main(int argc, char **argv) {
    int skip_diff = argc > 1 && !strcmp(argv[1], "--no-differential");
    test_gaps();
    test_bits();
    test_load();
    test_store();
    test_addsub();
    test_muldiv();
    test_rounding();
    test_fscale();
    test_compare();
    test_integer_identities();
    if (!skip_diff) test_differential();
    printf("fp80: %s (%d checks, %d failed)\n", g_fail ? "FAIL" : "PASS", g_total,
           g_fail);
    return g_fail ? 1 : 0;
}
