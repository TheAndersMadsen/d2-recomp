/* fp80_test.c — status-word golden suite for the fp80 bridge layer.
 * Auto-built by `make runtime` linking fp80.c + address_space.c.
 *
 * Pins the fnstsw rules the wave-44 float corpus falsified/verified
 * (docs/fleet/SW_EXACT.md, the FUN_00604fe0 lane):
 *   - the difftest oracle's fnstsw surfaces only ZE (divide-by-zero) plus
 *     the C0..C3/TOP fields: no DE from subnormal FLD m64, no PE from
 *     inexact FADD — the two spurious bits that failed the corpus row;
 *   - the IA-32 rules stay exact one layer down (d2r_fp80_* primitive
 *     flags: PE via inexact 1/3 with the C1 round-up bit, IE via invalid,
 *     ZE via 1/0, DE via denormal load, OE/UE per case);
 *   - FIST/FISTP keeps the full IA-32 ledger (PE/IE + C1 byte), pinned by
 *     tests/glm_wave2/fist_recognizer_test.py;
 *   - TOP composition after push/pop patterns, ES/B masking, and
 *     d2r_x87_status == the lifted d2r_x87_sw_exact composition.
 * The primitive-level 419-check value suite lives in
 * tests/claude_wave4/fp80_test.c (registered as fp80_baseline_test); this
 * file covers only the status-word surface it does not touch. */
#include "d2r/fp80.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static int g_checks;

static void check(int cond) {
    g_checks++;
    assert(cond);
}

/* Fresh thread state: Win32-start FPUCW 0x027F (difftest value), clean
 * status, TOP 0. */
static d2r_cpu mk_cpu(void) {
    d2r_cpu c;
    memset(&c, 0, sizeof c);
    c.reg[D2R_X87_REG_CW] = 0x7F;
    c.reg[D2R_X87_REG_CW + 1] = 0x02;
    return c;
}

static void set_top(d2r_cpu *c, unsigned top) {
    c->reg[D2R_X87_REG_TOP] = (uint8_t)(top & 7u);
}

static void set_cbytes(d2r_cpu *c, unsigned c0, unsigned c1, unsigned c2,
                       unsigned c3) {
    c->reg[D2R_X87_REG_C0] = (uint8_t)c0;
    c->reg[D2R_X87_REG_C1] = (uint8_t)c1;
    c->reg[D2R_X87_REG_C2] = (uint8_t)c2;
    c->reg[D2R_X87_REG_C3] = (uint8_t)c3;
}

static d2r_u128 pack80(unsigned se, uint64_t sig) {
    return d2r_x87_pack(se, sig);
}

static d2r_fp80_ctl pc64_rn(void) {
    d2r_fp80_ctl c = {64, D2R_FP80_RC_NEAREST};
    return c;
}

int main(void) {
    /* ---- the corpus goldens: reference fnstsw bits --------------------- */
    {
        d2r_cpu c = mk_cpu();
        /* FUN_00604fe0 seed 0: fld m64 of the subnormal argument
         * 0x000000062002f3b0 -> widened exactly, NO denormal (DE) flag:
         * the reference fnstsw stays 0x…100/0x…000. */
        d2r_u128 w = d2r_x87_from_f64_x(&c, UINT64_C(0x000000062002f3b0));
        check(w == pack80(0x3BEF, UINT64_C(0xC4005E7600000000)));
        check(c.reg[D2R_X87_REG_EXC] == 0x00);
        set_top(&c, 6);
        set_cbytes(&c, 1, 0, 0, 0);          /* the fcom that follows: C0 */
        check(d2r_x87_sw_exact(&c) == 0x3100);
        set_cbytes(&c, 0, 0, 0, 0);          /* ... and the later clean read */
        check(d2r_x87_sw_exact(&c) == 0x3000);
    }
    {
        d2r_cpu c = mk_cpu();
        /* FUN_00604fe0 seed 3: faddp 360.0 + 4.0137..e-25 is inexact at
         * 64-bit mantissa, yet the reference fnstsw carries no PE. */
        d2r_u128 r = d2r_x87_add_x(&c, pack80(0xBFAE, UINT64_C(0x9A74400000000000)),
                                   pack80(0x4007, UINT64_C(0xB400000000000000)));
        check(r == pack80(0x4007, UINT64_C(0xB400000000000000))); /* -> 360.0 */
        check(c.reg[D2R_X87_REG_EXC] == 0x00);
        set_top(&c, 5);
        set_cbytes(&c, 1, 0, 0, 0);          /* the trailing fcom state */
        check(d2r_x87_sw_exact(&c) == 0x2900);
    }
    {
        d2r_cpu c = mk_cpu();
        /* Divide-by-zero: the one flag the reference surfaces. */
        (void)d2r_x87_div_x(&c, pack80(0x3FFF, UINT64_C(0x8000000000000000)),
                            pack80(0x0000, 0)); /* 1.0 / 0.0 */
        check(c.reg[D2R_X87_REG_EXC] == D2R_FP80_ZE);
        set_top(&c, 6);
        check(d2r_x87_sw_exact(&c) == 0x3004);
    }

    /* ---- bridge surface rules (reference scope) ------------------------ */
    {
        d2r_cpu c = mk_cpu();
        /* Inexact division 1/3 promotes no PE into the ledger (PC64:
         * CW 0x037F, so the quotient rounds up). */
        c.reg[D2R_X87_REG_CW] = 0x7F;
        c.reg[D2R_X87_REG_CW + 1] = 0x03;
        (void)d2r_x87_div_x(&c, pack80(0x3FFF, UINT64_C(0x8000000000000000)),
                            pack80(0x4000, UINT64_C(0xC000000000000000)));
        check(c.reg[D2R_X87_REG_EXC] == 0x00);
        /* C1 byte still records the round-up (bit 9 when composed). */
        check(c.reg[D2R_X87_REG_C1] == 1);
        check((d2r_x87_sw_exact(&c) >> 9) & 1);
    }
    {
        d2r_cpu c = mk_cpu();
        /* sqrt(-1): invalid -> IE in the ledger, indefinite result. */
        d2r_u128 r = d2r_x87_sqrt_x(&c, pack80(0xBFFF, UINT64_C(0x8000000000000000)));
        check(c.reg[D2R_X87_REG_EXC] == D2R_FP80_IE);
        check(r == d2r_fp80_to_bits(d2r_fp80_indefinite()));
        /* ES/B stays clear while IE is masked (CW 0x027F). */
        check((d2r_x87_sw_exact(&c) & 0x80u) == 0);
    }
    {
        d2r_cpu c = mk_cpu();
        /* FLD m64 of an SNaN: IE (quieting), not DE. */
        (void)d2r_x87_from_f64_x(&c, UINT64_C(0x7FF4000000000001));
        check(c.reg[D2R_X87_REG_EXC] == D2R_FP80_IE);
    }
    {
        d2r_cpu c = mk_cpu();
        /* ES/B set when the exception is unmasked (CW bit 0 = 0). */
        c.reg[D2R_X87_REG_CW] = 0x7E; /* 0x037E: IE unmasked */
        (void)d2r_x87_sqrt_x(&c, pack80(0xBFFF, UINT64_C(0x8000000000000000)));
        check(c.reg[D2R_X87_REG_EXC] == D2R_FP80_IE);
        check((d2r_x87_sw_exact(&c) & 0x80u) == 0x80u);
    }

    /* ---- FIST/FISTP keeps the full IA-32 ledger ------------------------ */
    {
        d2r_cpu c = mk_cpu();
        /* 3.5 -> 4 (RN, round-up): sticky PE + C1 byte. */
        uint64_t v = d2r_x87_fist_x(&c, pack80(0x4000, UINT64_C(0xE000000000000000)), 4);
        check(v == 4);
        check(c.reg[D2R_X87_REG_EXC] == D2R_FP80_PE);
        check(c.reg[D2R_X87_REG_C1] == 1);
        check((d2r_x87_sw_exact(&c) >> 5) & 1);  /* PE visible at bit 5 */
    }
    {
        d2r_cpu c = mk_cpu();
        /* fistp of +2^1041 (the FUN_0069d0be oracle edge): integer
         * indefinite + sticky IE, C1 suppressed. */
        uint64_t v = d2r_x87_fist_x(&c, pack80(0x4410, UINT64_C(0x8000000000000000)), 4);
        check(v == UINT64_C(0x80000000));
        check(c.reg[D2R_X87_REG_EXC] == D2R_FP80_IE);
        check(c.reg[D2R_X87_REG_C1] == 0);
    }

    /* ---- IA-32 rule table at the primitive layer ----------------------- */
    {
        uint32_t f = 0;
        d2r_fp80 q = d2r_fp80_div(d2r_fp80_make(0, 0x3FFF, UINT64_C(0x8000000000000000)),
                                  d2r_fp80_make(0, 0x4000, UINT64_C(0xC000000000000000)),
                                  pc64_rn(), &f);
        /* 1/3: inexact, rounded up (C1), no exponent events. */
        check(f == (D2R_FP80_PE | D2R_FP80_C1));
        check(d2r_fp80_exp80(q) == 0x3FFD);
        check(d2r_fp80_significand64(q) == UINT64_C(0xAAAAAAAAAAAAAAAB));
    }
    {
        d2r_fp80_ctl pc53 = {53, D2R_FP80_RC_NEAREST};
        uint32_t f = 0;
        /* Round-up boundary: 2.5 ties-to-even -> 2, no C1; 2.625 -> 3, C1. */
        d2r_fp80 q = d2r_fp80_round_int(d2r_fp80_make(0, 0x4000, UINT64_C(0xA000000000000000)),
                                        pc53, &f);
        check(d2r_fp80_significand64(q) == UINT64_C(0x8000000000000000)); /* 2 */
        check((f & D2R_FP80_C1) == 0);
        check((f & D2R_FP80_PE) != 0);
        f = 0;
        q = d2r_fp80_round_int(d2r_fp80_make(0, 0x4000, UINT64_C(0xA800000000000000)),
                               pc53, &f);
        /* 3 = 1.5 * 2^1 */
        check(d2r_fp80_exp80(q) == 0x4000);
        check(d2r_fp80_significand64(q) == UINT64_C(0xC000000000000000));
        check((f & D2R_FP80_C1) != 0);
    }
    {
        uint32_t f = 0;
        /* 0/0: invalid (not divide-by-zero). */
        (void)d2r_fp80_div(d2r_fp80_make(0, 0, 0), d2r_fp80_make(0, 0, 0),
                           pc64_rn(), &f);
        check(f == D2R_FP80_IE);
        /* 1/0: divide-by-zero only. */
        f = 0;
        d2r_fp80 q = d2r_fp80_div(d2r_fp80_make(0, 0x3FFF, UINT64_C(0x8000000000000000)),
                                  d2r_fp80_make(0, 0, 0), pc64_rn(), &f);
        check(f == D2R_FP80_ZE);
        check(d2r_fp80_classify(q) == D2R_FP80_INF);
    }
    {
        uint32_t f = 0;
        /* Denormal m64 source keeps DE at the primitive layer. */
        (void)d2r_fp80_from_f64_bits(UINT64_C(0x000000062002f3b0), &f);
        check(f == D2R_FP80_DE);
    }
    {
        uint32_t f = 0;
        /* Overflow: OE | PE with C1, masked response = infinity. */
        d2r_fp80 a = d2r_fp80_make(0, 0x7FFE, UINT64_C(0xFFFFFFFFFFFFFFFF));
        d2r_fp80 q = d2r_fp80_mul(a, a, pc64_rn(), &f);
        check(f == (D2R_FP80_OE | D2R_FP80_PE | D2R_FP80_C1));
        check(d2r_fp80_classify(q) == D2R_FP80_INF);
    }
    {
        uint32_t f = 0;
        /* Underflow: tiny + inexact -> UE | PE, value kept (masked). */
        d2r_fp80 a = d2r_fp80_make(0, 1, UINT64_C(0x8000000000000001)); /* 2^-16382*(1+2^-63) */
        d2r_fp80 half = d2r_fp80_make(0, 0x3FFE, UINT64_C(0x8000000000000000));
        d2r_fp80 q = d2r_fp80_mul(a, half, pc64_rn(), &f);
        check(f == (D2R_FP80_UE | D2R_FP80_PE));
        check(d2r_fp80_classify(q) == D2R_FP80_SUBNORMAL);
    }

    /* ---- TOP after push/pop patterns (the stack model) ------------------ */
    {
        d2r_cpu c = mk_cpu();
        check((d2r_x87_sw_exact(&c) >> 11 & 7) == 0);
        d2r_x87_push(&c);
        d2r_x87_push(&c);
        d2r_x87_push(&c);
        check((d2r_x87_sw_exact(&c) >> 11 & 7) == 5);   /* 0-3 -> 5 */
        d2r_x87_pop(&c);
        check((d2r_x87_sw_exact(&c) >> 11 & 7) == 6);
        for (int i = 0; i < 9; i++) d2r_x87_push(&c);   /* wrap: 6-9 -> 5 */
        check((d2r_x87_sw_exact(&c) >> 11 & 7) == 5);
        for (int i = 0; i < 12; i++) d2r_x87_pop(&c);   /* 5+12 -> 1 */
        check((d2r_x87_sw_exact(&c) >> 11 & 7) == 1);
        set_top(&c, 7);                                  /* corpus TOP=7 word */
        check(d2r_x87_sw_exact(&c) == 0x3800);
    }

    /* ---- d2r_x87_status == the lifted composition ----------------------- */
    {
        d2r_cpu c = mk_cpu();
        (void)d2r_x87_from_f64_x(&c, UINT64_C(0x000000062002f3b0));
        (void)d2r_x87_div_x(&c, pack80(0x3FFF, UINT64_C(0x8000000000000000)),
                            pack80(0x0000, 0));
        set_top(&c, 5);
        set_cbytes(&c, 1, 1, 0, 1);
        check(d2r_x87_sw_exact(&c) == d2r_x87_status(&c));
        check(d2r_x87_sw_exact(&c) == 0x6B04); /* C3|C1|C0|TOP5|ZE */
    }

    printf("runtime fp80: PASS (%d status-word checks)\n", g_checks);
    return 0;
}
