/* fp80_test.c — GLM wave-1 independent validation vectors for runtime/src/fp80.c.
 *
 * Every expectation is a literal bit pattern derived from exact dyadic
 * integer arithmetic (no host long double, no host float). Three evidence
 * sources back the vectors, documented per section:
 *   - Intel SDM (primary; paraphrased contracts in
 *     docs/reversing/glm/FP80_VALIDATION.md),
 *   - Unicorn 2.1.4 / QEMU softfloat delivered VALUES (tests/glm_wave1/
 *     fp80_oracle.py, artifacts under build/glm-wave1/fp80/oracle.json),
 *   - hand derivation from the exact integer quotients/products/square
 *     roots themselves (Python integer math re-derivation noted inline).
 *
 * Discriminating regression checks pin the selected policies; they do not
 * execute mutated implementations. Private review artifacts run alternate
 * reference policies and source mutants separately.
 *
 * Build (same flags as docs/reversing/FP80.md, no -frounding-math needed —
 * this file contains no host floating point):
 *   cc -std=c11 -Wall -Wextra -Werror -fno-strict-aliasing \
 *      -I runtime/include runtime/src/fp80.c tests/glm_wave1/fp80_test.c \
 *      -o build/glm-wave1/fp80/fp80_test && ./build/glm-wave1/fp80/fp80_test
 */
#include "d2r/fp80.h"

#include <stdio.h>
#include <string.h>

static int g_total, g_fail;
static const char *g_section = "";

#define J    0x8000000000000000ull
#define BIAS 16383

enum { RN = D2R_FP80_RC_NEAREST, RD = D2R_FP80_RC_DOWN, RU = D2R_FP80_RC_UP,
       RZ = D2R_FP80_RC_ZERO };

#define IE D2R_FP80_IE
#define DE D2R_FP80_DE
#define ZE D2R_FP80_ZE
#define OE D2R_FP80_OE
#define UE D2R_FP80_UE
#define PE D2R_FP80_PE
#define C1 D2R_FP80_C1
#define ALLF (IE | DE | ZE | OE | UE | PE | C1)

static d2r_fp80 X(int s, unsigned e, uint64_t sig) {
    return d2r_fp80_make(s, (uint16_t)e, sig);
}
static d2r_fp80 P2(int k) { return X(0, (unsigned)(BIAS + k), J); }
static d2r_fp80_ctl C(int prec, int rc) { return d2r_fp80_ctl_make(prec, rc); }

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

static void chk_f(const char *name, uint32_t got, uint32_t want) {
    g_total++;
    if ((got & ALLF) == (want & ALLF)) return;
    fail_hdr(name);
    printf("flags got %04x want %04x\n", got & ALLF, want & ALLF);
}

/* ---- policy 4: FST m32/m64 of a denormal extended source --------------- */

static void test_fst_denormal_de(void) {
    g_section = "fst_de";
    uint32_t f;
    /* Instruction-specific FST/FSTP excludes #D. True subnormals and
     * pseudo-denormals (exp=0,J=1) narrow to zero with UE|PE here. */
    f = 0;
    chk_u("m64_min_sub", d2r_fp80_to_f64_bits(X(0, 0, 1), RN, &f), 0);
    chk_f("m64_min_sub_flags", f, UE | PE);
    f = 0;
    chk_u("m64_half_min_normal", d2r_fp80_to_f64_bits(X(0, 0, 0x4000000000000000ull),
                                                    RN, &f), 0);
    chk_f("m64_half_min_normal_flags", f, UE | PE);
    f = 0;
    chk_u("m32_min_sub", d2r_fp80_to_f32_bits(X(0, 0, 1), RN, &f), 0);
    chk_f("m32_min_sub_flags", f, UE | PE);
    f = 0;
    chk_u("m32_half_min_normal", d2r_fp80_to_f32_bits(X(0, 0, 0x4000000000000000ull),
                                                    RN, &f), 0);
    chk_f("m32_half_min_normal_flags", f, UE | PE);
    /* Normal extended source that stores exactly to binary64. */
    f = 0;
    chk_u("m64_normal_source_no_de",
          d2r_fp80_to_f64_bits(X(0, BIAS - 1022, J | 0x800), RN, &f),
          0x0010000000000001ull); /* min normal + 1 ulp, exact */
    chk_f("m64_normal_source_flags", f, 0);
    /* zero and NaN sources never raise DE */
    f = 0;
    d2r_fp80_to_f64_bits(X(1, 0, 0), RN, &f);
    chk_f("m64_neg_zero_flags", f, 0);
    f = 0;
    d2r_fp80_to_f64_bits(X(0, 0x7FFF, 0xC000000000000001ull), RN, &f);
    chk_f("m64_qnan_flags", f, 0);
    /* FSTP m80 / register moves stay non-arithmetic: no narrowing here, the
     * exact bit copy is covered by load/store round trips below. */
    uint8_t in[10] = {1, 0, 0, 0, 0, 0, 0, 0, 0, 0}, out[10];
    d2r_fp80_store(d2r_fp80_load(in), out);
    chk_u("m80_roundtrip_denormal", (uint64_t)memcmp(in, out, 10), 0);
}

/* ---- policy 1: tininess detected after rounding ------------------------ */

static void test_tininess_boundary(void) {
    g_section = "tininess";
    /* FDIV of a = ext(0,100,sig) by 2^100: exact quotient sig*2^-16446,
     * the subnormal binade [2^-16383, 2^-16382) directly below emin.
     * Delivered values cross-checked against Unicorn (oracle.json p1_*). */
    d2r_fp80 b = P2(100);
    struct { const char *n; uint64_t sig; int prec; int s; unsigned e;
             uint64_t rsig; uint32_t fl; } v[] = {
        /* exact tie between max subnormal and min normal: the delivery
         * rounds up to the min normal, but the SDM 4.9.1.5 tininess test
         * rounds the exact quotient to PC bits with UNBOUNDED exponent,
         * which for PC64 is exact and stays strictly below 2^-16382,
         * so UE is raised (an inexact result that rounds to the minimum
         * normal can still underflow). */
        {"tie_pc64", ~(uint64_t)0, 64, 0, 1, J, PE | C1 | UE},
        /* one quantum below: exact max subnormal, tiny and exact: no UE */
        {"maxsub_pc64", ~(uint64_t)0 - 1, 64, 0, 0,
         0x7FFFFFFFFFFFFFFFull, 0},
        /* half a quantum below the tie: exact delivery tie after the
         * denormal shift rounds down (kept part even): UE|PE, no C1 */
        {"below_tie_pc64", ~(uint64_t)0 - 2, 64, 0, 0,
         0x7FFFFFFFFFFFFFFEull, PE | UE},
        /* the same exact tie at PC53: the unbounded-exponent 53-bit
         * rounding of (2^64-1)*2^-16446 carries to 2^-16382, so the
         * result is NOT strictly inside the threshold: no UE (SDM
         * footnote "taking into account precision control"). */
        {"tie_pc53", ~(uint64_t)0, 53, 0, 1, J, PE | C1},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; ++i) {
        uint32_t f = 0;
        d2r_fp80 r = d2r_fp80_div(X(0, 100, v[i].sig), b,
                                  C(v[i].prec, RN), &f);
        char n[64];
        snprintf(n, sizeof n, "%s_val", v[i].n);
        chk_x(n, r, v[i].s, v[i].e, v[i].rsig);
        snprintf(n, sizeof n, "%s_flags", v[i].n);
        chk_f(n, f, v[i].fl);
    }
    /* the same deep value at PC53 must underflow to zero on the emin
     * lattice (QEMU p1_deep_exact_pc53): 24*2^-16445 = 3*2^-16441,
     * quantum 2^-16434 -> 0 */
    uint32_t f = 0;
    chk_x("deep24_pc64", d2r_fp80_div(X(0, 0, 0x18), X(0, BIAS, J),
                                      C(64, RN), &f), 0, 0, 0x18ull);
    chk_f("deep24_pc64_flags", f, DE); /* tiny and exact: no UE */
    f = 0;
    chk_x("deep24_pc53", d2r_fp80_div(X(0, 0, 0x18), X(0, BIAS, J),
                                      C(53, RN), &f), 0, 0, 0);
    chk_f("deep24_pc53_flags", f, DE | PE | UE);
    /* FSTP m64 of a value that is tiny before rounding but reaches the
     * binary64 min normal after rounding: no UE (SDM 4.9.1.5 store case;
     * also the pre-existing store/sub_to_min_normal vector). */
    f = 0;
    chk_u("store_to_min_normal",
          d2r_fp80_to_f64_bits(X(0, BIAS - 1023, ~(uint64_t)0 << 3), RN, &f),
          0x0010000000000000ull);
    chk_f("store_to_min_normal_flags", f, PE | C1);
    /* exact store tie exactly halfway below the min normal: the binary64
     * unbounded rounding of 2^-1022-2^-1075 is exact (53 bits) and stays
     * strictly inside the threshold: UE is raised, delivery rounds the
     * subnormal-lattice tie up to the min normal. */
    f = 0;
    chk_u("store_tie_ue",
          d2r_fp80_to_f64_bits(X(0, BIAS - 1023, 0xFFFFFFFFFFFFF800ull), RN,
                               &f),
          0x0010000000000000ull);
    chk_f("store_tie_ue_flags", f, PE | C1 | UE);
}

/* ---- policy 2: reduced-PC subnormal delivery lattice ------------------- */

static void test_pc_lattice(void) {
    g_section = "pc_lattice";
    /* FMUL 1.5*2^-8195 * 2^-8247 = 1.5*2^-16442 (two significant bits).
     * Unicorn p2_mul_deep_exact_3_*: PC64 delivers sig 0x0C exactly;
     * PC53 and PC24 round to zero on the emin-anchored lattice
     * (quantum 2^(emin+1-p)), they do NOT keep p relative bits. */
    d2r_fp80 a = X(0, 8188, 0xC000000000000000ull);
    uint32_t f;
    f = 0;
    chk_x("deep2_pc64", d2r_fp80_mul(a, P2(-8247), C(64, RN), &f), 0, 0,
          0xCull);
    chk_f("deep2_pc64_flags", f, 0);
    f = 0;
    chk_x("deep2_pc53", d2r_fp80_mul(a, P2(-8247), C(53, RN), &f), 0, 0, 0);
    chk_f("deep2_pc53_flags", f, PE | UE);
    f = 0;
    chk_x("deep2_pc24", d2r_fp80_mul(a, P2(-8247), C(24, RN), &f), 0, 0, 0);
    chk_f("deep2_pc24_flags", f, PE | UE);
    /* values exactly ON the p-lattice are delivered exactly:
     * 1.5*2^-16433 = 3*2^16434*2^-16434*... = multiple of 2^-16434 (PC53),
     * 1.5*2^-16404 multiple of 2^-16405 (PC24). Unicorn p2_mul_exact_on_*. */
    f = 0;
    chk_x("on_lattice_pc53", d2r_fp80_mul(a, P2(-8238), C(53, RN), &f), 0, 0,
          0x1800ull);
    chk_f("on_lattice_pc53_flags", f, 0);
    f = 0;
    chk_x("on_lattice_pc24", d2r_fp80_mul(a, P2(-8209), C(24, RN), &f), 0, 0,
          3ull << 40);
    chk_f("on_lattice_pc24_flags", f, 0);
    /* the minimum subnormal itself: exact at PC64, zero at PC53/PC24 */
    f = 0;
    chk_x("min_sub_pc64", d2r_fp80_mul(P2(-8222), P2(-8223), C(64, RN), &f),
          0, 0, 1);
    chk_f("min_sub_pc64_flags", f, 0);
    f = 0;
    chk_x("min_sub_pc53", d2r_fp80_mul(P2(-8222), P2(-8223), C(53, RN), &f),
          0, 0, 0);
    chk_f("min_sub_pc53_flags", f, PE | UE);
    f = 0;
    chk_x("min_sub_pc24", d2r_fp80_mul(P2(-8222), P2(-8223), C(24, RN), &f),
          0, 0, 0);
    chk_f("min_sub_pc24_flags", f, PE | UE);
    /* inexact rounding inside the subnormal range: the exact tie
     * 1.5*2^-16405 = 1.5 PC24 quanta (quantum 2^-16405) rounds up to the
     * even 2 quanta -> 2^-16404 (sig 2^41); FDIV a15 / 2^8210 keeps the
     * quotient dyadic. A hair below the tie (0.75 quanta) rounds to one
     * quantum: sig 2^40. */
    f = 0;
    d2r_fp80 r = d2r_fp80_div(X(0, 8188, 0xC000000000000000ull), P2(8210),
                              C(24, RN), &f);
    chk_x("r24_tie_pc24", r, 0, 0, 1ull << 41);
    chk_f("r24_tie_pc24_flags", f, PE | UE | C1);
    f = 0;
    r = d2r_fp80_div(X(0, 8188, 0xC000000000000000ull), P2(8211),
                     C(24, RN), &f);
    chk_x("r24_075_pc24", r, 0, 0, 1ull << 40);
    chk_f("r24_075_pc24_flags", f, PE | UE | C1);
}

/* ---- policy 3: NaN selection ------------------------------------------- */

static void test_nan_policy(void) {
    g_section = "nan";
    /* SDM Table 4-8: two same-kind NaNs -> larger significand; equal
     * significands are UNSPECIFIED by the SDM. Unicorn 2.1.4 (oracle.json
     * p3_*) picks the POSITIVE operand in every operand order; the library
     * pins the same choice. Still a documented policy, not hardware-proven. */
    d2r_fp80 qn_pos = X(0, 0x7FFF, 0xC000000000000007ull);
    d2r_fp80 qn_neg = X(1, 0x7FFF, 0xC000000000000007ull);
    d2r_fp80 sn_pos = X(0, 0x7FFF, 0x8000000000000077ull);
    d2r_fp80 sn_neg = X(1, 0x7FFF, 0x8000000000000077ull);
    uint32_t f;
    f = 0;
    chk_x("qq_equal_st0neg", d2r_fp80_add(qn_neg, qn_pos, C(64, RN), &f), 0,
          0x7FFF, 0xC000000000000007ull);
    chk_f("qq_equal_st0neg_flags", f, 0);
    f = 0;
    chk_x("qq_equal_st0pos", d2r_fp80_add(qn_pos, qn_neg, C(64, RN), &f), 0,
          0x7FFF, 0xC000000000000007ull);
    f = 0;
    chk_x("qq_equal_div", d2r_fp80_div(qn_neg, qn_pos, C(64, RN), &f), 0,
          0x7FFF, 0xC000000000000007ull);
    f = 0;
    chk_x("ss_equal_quieted", d2r_fp80_add(sn_neg, sn_pos, C(64, RN), &f), 0,
          0x7FFF, 0xC000000000000077ull);
    chk_f("ss_equal_flags", f, IE);
    /* controls pinned by the SDM itself */
    f = 0;
    chk_x("qq_larger_sig", d2r_fp80_add(X(0, 0x7FFF, 0xC000000000000001ull),
                                        X(1, 0x7FFF, 0xC0000000000000FFull),
                                        C(64, RN), &f),
          1, 0x7FFF, 0xC0000000000000FFull);
    f = 0;
    chk_x("qs_qnan_wins", d2r_fp80_add(qn_pos, sn_neg, C(64, RN), &f), 0,
          0x7FFF, 0xC000000000000007ull);
    chk_f("qs_flags", f, IE);
    /* FSQRT of NaNs follows the same rules (QNaN returned as-is, sign and
     * payload kept; SNaN quieted + IE). Unicorn p3_sqrt_qnan / sqrt_snan. */
    f = 0;
    chk_x("sqrt_qnan", d2r_fp80_sqrt(qn_neg, C(64, RN), &f), 1, 0x7FFF,
          0xC000000000000007ull);
    chk_f("sqrt_qnan_flags", f, 0);
    f = 0;
    chk_x("sqrt_snan", d2r_fp80_sqrt(X(0, 0x7FFF, 0x8000000000000001ull),
                                     C(64, RN), &f),
          0, 0x7FFF, 0xC000000000000001ull);
    chk_f("sqrt_snan_flags", f, IE);
}

/* ---- FSQRT --------------------------------------------------------------- */

static void test_sqrt(void) {
    g_section = "sqrt";
    uint32_t f;
    /* exact squares (all RCs identical) */
    struct { const char *n; d2r_fp80 x; int s; unsigned e; uint64_t sig; } ex[] = {
        {"4", X(0, BIAS + 2, J), 0, BIAS + 1, J},
        {"0.25", X(0, BIAS - 2, J), 0, BIAS - 1, J},
        {"(2^31-1)^2", X(0, 0x403C, 0xFFFFFFFC00000004ull), 0, 0x401D,
         0xFFFFFFFE00000000ull},
        {"(2^32-1)^2", X(0, 0x403E, 0xFFFFFFFE00000001ull), 0, 0x401E,
         0xFFFFFFFF00000000ull},
        {"2^126", P2(126), 0, BIAS + 63, J},
        /* 2^63.5 is irrational: PE in every RC (RU also C1) */
        {"2^127", P2(127), 0, BIAS + 63, 0xB504F333F9DE6484ull},
    };
    for (size_t i = 0; i < sizeof ex / sizeof ex[0]; ++i)
        for (int rc = 0; rc < 4; ++rc) {
            uint32_t fl = 0;
            char n[64];
            int is_2e127 = strcmp(ex[i].n, "2^127") == 0;
            snprintf(n, sizeof n, "%s_rc%d", ex[i].n, rc);
            d2r_fp80 got = d2r_fp80_sqrt(ex[i].x, C(64, rc), &fl);
            if (is_2e127 && rc == RU)
                chk_x(n, got, 0, BIAS + 63, 0xB504F333F9DE6485ull);
            else
                chk_x(n, got, ex[i].s, ex[i].e, ex[i].sig);
            snprintf(n, sizeof n, "%s_rc%d_flags", ex[i].n, rc);
            chk_f(n, fl, is_2e127 ? ((rc == RU) ? (PE | C1) : PE) : 0);
        }
    /* sqrt(2) across PC x RC — 64-bit significand 0xB504F333F9DE6484 is
     * exact math.isqrt derivation; Unicorn sqrt2_* agrees on all 12. */
    d2r_fp80 two = X(0, BIAS + 1, J);
    static const uint64_t s2[3][4] = {
        {0xB504F333F9DE6484ull, 0xB504F333F9DE6484ull, 0xB504F333F9DE6485ull,
         0xB504F333F9DE6484ull},
        {0xB504F333F9DE6800ull, 0xB504F333F9DE6000ull, 0xB504F333F9DE6800ull,
         0xB504F333F9DE6000ull},
        {0xB504F30000000000ull, 0xB504F30000000000ull, 0xB504F40000000000ull,
         0xB504F30000000000ull},
    };
    /* exact integer re-derivation of the flag pattern (see
     * FP80_VALIDATION.md): PC64 RN truncates (PE only), PC53/PC24 RN carry
     * into the kept bits (PE|C1); RU always increments, RD/RZ never. */
    static const int pcs[3] = {64, 53, 24};
    static const uint32_t s2f[3][4] = {
        {PE, PE, PE | C1, PE},
        {PE | C1, PE, PE | C1, PE},
        {PE, PE, PE | C1, PE},
    };
    for (int p = 0; p < 3; ++p)
        for (int rc = 0; rc < 4; ++rc) {
            uint32_t fl = 0;
            char n[64];
            snprintf(n, sizeof n, "sqrt2_pc%d_rc%d", pcs[p], rc);
            chk_x(n, d2r_fp80_sqrt(two, C(pcs[p], rc), &fl), 0, BIAS,
                  s2[p][rc]);
            snprintf(n, sizeof n, "sqrt2_pc%d_rc%d_flags", pcs[p], rc);
            chk_f(n, fl, s2f[p][rc]);
        }
    /* n^2+1 sits a hair above the integer n = 2^31-1: exact delta is
     * ~2^-32 = 2 ulp, so RN/RD/RZ give n+2ulp and RU gives n+3ulp;
     * at PC53/PC24 the delta is far below the lattice and n comes back. */
    d2r_fp80 sq1 = X(0, 0x403C, 0xFFFFFFFC00000008ull);
    f = 0;
    chk_x("sq1_rn", d2r_fp80_sqrt(sq1, C(64, RN), &f), 0, 0x401D,
          0xFFFFFFFE00000002ull);
    chk_f("sq1_rn_flags", f, PE);
    f = 0;
    chk_x("sq1_ru", d2r_fp80_sqrt(sq1, C(64, RU), &f), 0, 0x401D,
          0xFFFFFFFE00000003ull);
    chk_f("sq1_ru_flags", f, PE | C1);
    f = 0;
    chk_x("sq1_rz", d2r_fp80_sqrt(sq1, C(64, RZ), &f), 0, 0x401D,
          0xFFFFFFFE00000002ull);
    f = 0;
    chk_x("sq1_pc53", d2r_fp80_sqrt(sq1, C(53, RN), &f), 0, 0x401D,
          0xFFFFFFFE00000000ull);
    chk_f("sq1_pc53_flags", f, PE);
    f = 0;
    chk_x("sq1_pc24", d2r_fp80_sqrt(sq1, C(24, RN), &f), 0, 0x401E, J);
    chk_f("sq1_pc24_flags", f, PE | C1);
    /* m^2+2 with m = 2^32-1: delta ~1 ulp + 2^-64 above m+1ulp: RN/RD/RZ
     * deliver m+1ulp, RU m+2ulp (exact integer re-derivation). */
    d2r_fp80 mm2 = X(0, 0x403E, 0xFFFFFFFE00000003ull);
    f = 0;
    chk_x("mm2_rn", d2r_fp80_sqrt(mm2, C(64, RN), &f), 0, 0x401E,
          0xFFFFFFFF00000001ull);
    chk_f("mm2_rn_flags", f, PE);
    f = 0;
    chk_x("mm2_ru", d2r_fp80_sqrt(mm2, C(64, RU), &f), 0, 0x401E,
          0xFFFFFFFF00000002ull);
    chk_f("mm2_ru_flags", f, PE | C1);
    /* sqrt(2 + 2^-63) at PC64: the exact root is 0x...6485.0E8... (exact
     * integer re-derivation), so RN truncates: PE without C1. */
    f = 0;
    chk_x("two_plus_eps", d2r_fp80_sqrt(X(0, BIAS + 1, J | 1), C(64, RN), &f),
          0, BIAS, 0xB504F333F9DE6485ull);
    chk_f("two_plus_eps_flags", f, PE);
    /* specials per SDM Table 8-10 and Unicorn sqrt_*: */
    f = 0;
    chk_x("neg", d2r_fp80_sqrt(X(1, BIAS, J), C(64, RN), &f), 1, 0x7FFF,
          0xC000000000000000ull);
    chk_f("neg_flags", f, IE);
    f = 0;
    chk_x("neg_inf", d2r_fp80_sqrt(X(1, 0x7FFF, J), C(64, RN), &f), 1, 0x7FFF,
          0xC000000000000000ull);
    chk_f("neg_inf_flags", f, IE);
    f = 0;
    chk_x("neg_zero", d2r_fp80_sqrt(X(1, 0, 0), C(64, RN), &f), 1, 0, 0);
    chk_f("neg_zero_flags", f, 0);
    f = 0;
    chk_x("pos_inf", d2r_fp80_sqrt(X(0, 0x7FFF, J), C(64, RN), &f), 0, 0x7FFF,
          J);
    chk_f("pos_inf_flags", f, 0);
    f = 0;
    chk_x("pos_zero", d2r_fp80_sqrt(X(0, 0, 0), C(64, RN), &f), 0, 0, 0);
    chk_f("pos_zero_flags", f, 0);
    f = 0;
    chk_x("unnormal", d2r_fp80_sqrt(X(0, BIAS, 1), C(64, RN), &f), 1, 0x7FFF,
          0xC000000000000000ull);
    chk_f("unnormal_flags", f, IE);
    /* denormal operands: DE raised, value normalizes (sqrt can never
     * underflow); sqrt(2^-16445) = sqrt(2)*2^-8222 (Unicorn sqrt_denorm):
     * be 0x1FE0, sig B504F333F9DE6484 at PC64, ...6800 at PC53. */
    f = 0;
    chk_x("min_sub_operand", d2r_fp80_sqrt(X(0, 0, 1), C(64, RN), &f), 0,
          0x1FE0, 0xB504F333F9DE6484ull);
    chk_f("min_sub_operand_flags", f, DE | PE);
    f = 0;
    chk_x("min_sub_operand_pc53", d2r_fp80_sqrt(X(0, 0, 1), C(53, RN), &f), 0,
          0x1FE0, 0xB504F333F9DE6800ull);
    chk_f("min_sub_operand_pc53_flags", f, DE | PE | C1);
    f = 0;
    /* Ordinary subnormal operand 2^-16383: DE + sqrt = sqrt(2)*2^-8192 */
    chk_x("half_min_normal_operand", d2r_fp80_sqrt(X(0, 0, 0x4000000000000000ull),
                                                 C(64, RN), &f), 0, 0x1FFF,
          0xB504F333F9DE6484ull);
    chk_f("half_min_normal_operand_flags", f, DE | PE);
}

/* deterministic pseudo-random perfect-square identity: sqrt(a*a) == |a|
 * exactly for every a built from i64 conversion; also verify the flags
 * stay clear (exact result) — 100k samples. */
static uint64_t g_rng = 0xA5A5C3C314141414ull;
static uint64_t rnd(void) {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 7;
    g_rng ^= g_rng << 17;
    return g_rng;
}

static void test_sqrt_identity(void) {
    g_section = "sqrt_identity";
    int bad = 0;
    for (int i = 0; i < 100000; ++i) {
        /* |a| < 2^31 so a*a has at most 62 significant bits: the product
         * is exact in the 64-bit extended format and sqrt must return |a|
         * with no precision flag. */
        int64_t a = (int64_t)(int32_t)(uint32_t)rnd() *
                    ((rnd() & 1) ? 1 : -1);
        if (a == 0) continue;
        d2r_fp80 sq = d2r_fp80_mul(d2r_fp80_from_i64(a), d2r_fp80_from_i64(a),
                                   C(64, RN), NULL);
        uint32_t f = 0;
        d2r_fp80 r = d2r_fp80_sqrt(sq, C(64, (int)(rnd() & 3)), &f);
        d2r_fp80 want = d2r_fp80_from_i64(a < 0 ? -a : a);
        if (r.se != want.se || r.sig != want.sig || (f & PE)) bad++;
    }
    g_total++;
    if (bad) {
        fail_hdr("perfect_squares");
        printf("%d mismatches\n", bad);
    }
    printf("INFO sqrt_identity samples=100000 mismatches=%d\n", bad);
}

/* ---- discriminating regression vectors (not executable mutants) ------ */

static void test_negative_controls(void) {
    g_section = "negative";

    /* 1. before-rounding tininess: any result whose pre-rounding magnitude
     * is below 2^emin would raise UE, including store/sub_to_min_normal.
     * The library must NOT raise UE there (SDM 4.9.1.5). */
    {
        uint32_t f = 0;
        d2r_fp80_to_f64_bits(X(0, BIAS - 1023, ~(uint64_t)0 << 3), RN, &f);
        g_total++;
        if (!(f & UE)) {
            printf("OK negative/tininess_before_rounding_killed "
                   "(store/sub_to_min_normal raised no UE)\n");
        } else {
            fail_hdr("tininess_before_rounding_killed");
            printf("vector does not discriminate\n");
        }
    }
    /* 2. relative-lattice subnormal delivery at reduced PC would return
     * the exact 0x0C significand for 1.5*2^-16442 at PC53; the library
     * must deliver zero (Unicorn p2_mul_deep_exact_3_pc53). */
    {
        uint32_t f = 0;
        d2r_fp80 r = d2r_fp80_mul(X(0, 8188, 0xC000000000000000ull),
                                  P2(-8247), C(53, RN), &f);
        g_total++;
        if (r.sig == 0 && r.se == 0) {
            printf("OK negative/relative_pc53_lattice_killed "
                   "(delivered zero on the emin lattice)\n");
        } else {
            fail_hdr("relative_pc53_lattice_killed");
            printf("vector does not discriminate\n");
        }
    }
    /* 3. negative-preference NaN tie-break would return the negative
     * operand on equal significands; the library picks positive (the
     * pinned policy, corroborated by Unicorn p3_qq_equal_*). */
    {
        uint32_t f = 0;
        d2r_fp80 r = d2r_fp80_add(X(1, 0x7FFF, 0xC000000000000007ull),
                                  X(0, 0x7FFF, 0xC000000000000007ull),
                                  C(64, RN), &f);
        g_total++;
        if (d2r_fp80_sign(r) == 0) {
            printf("OK negative/nan_tie_negative_killed "
                   "(positive operand chosen)\n");
        } else {
            fail_hdr("nan_tie_negative_killed");
            printf("vector does not discriminate\n");
        }
    }
    /* 4. Adding DE would contradict the instruction-specific store policy. */
    {
        uint32_t f = 0;
        d2r_fp80_to_f64_bits(X(0, 0, 1), RN, &f);
        g_total++;
        if (!(f & DE)) {
            printf("OK negative/fst_with_de_rejected (no DE)\n");
        } else {
            fail_hdr("fst_with_de_rejected");
            printf("vector does not discriminate\n");
        }
    }
}

/* Instruction-specific store policy across RC, signs, widths and J bit.
 * Exact dyadics here are nonzero and far below every destination quantum. */
static void test_store_policy_matrix(void) {
    g_section = "store_policy_matrix";
    const uint64_t sigs[] = {1, J - 1, J, J + 1};
    const int widths[] = {16, 32, 64};
    for (unsigned k = 0; k < sizeof sigs / sizeof sigs[0]; ++k)
        for (int sign = 0; sign < 2; ++sign)
            for (int rc = 0; rc < 4; ++rc) {
                d2r_fp80 x = X(sign, 0, sigs[k]);
                int inc = (sign && rc == RD) || (!sign && rc == RU);
                uint32_t f = 0, pf = PE | (inc ? C1 : 0);
                chk_u("m64", d2r_fp80_to_f64_bits(x, rc, &f),
                      ((uint64_t)sign << 63) | (unsigned)inc);
                chk_f("m64_flags", f, UE | pf);
                f = 0;
                chk_u("m32", d2r_fp80_to_f32_bits(x, rc, &f),
                      ((uint32_t)sign << 31) | (unsigned)inc);
                chk_f("m32_flags", f, UE | pf);
                for (unsigned w = 0; w < 3; ++w) {
                    f = 0;
                    chk_u("fist", (uint64_t)d2r_fp80_to_int(x, widths[w], rc, &f),
                          (uint64_t)(int64_t)(sign ? -inc : inc));
                    chk_f("fist_flags", f, pf);
                }
            }
    uint32_t f = DE;
    d2r_fp80_to_f64_bits(X(0, 0, J), RN, &f);
    chk_f("fst_preserves_prior_de", f, DE | UE | PE);
    f = DE;
    d2r_fp80_to_int(X(0, 0, J), 64, RN, &f);
    chk_f("fist_preserves_prior_de", f, DE | PE);
    /* Overflow/inexact and invalid remain intact when DE is removed. */
    f = 0;
    chk_u("fst_overflow", d2r_fp80_to_f64_bits(P2(1024), RN, &f),
          0x7ff0000000000000ull);
    chk_f("fst_overflow_flags", f, OE | PE | C1);
    f = 0;
    chk_u("fist_invalid", (uint64_t)d2r_fp80_to_int(P2(63), 64, RN, &f), J);
    chk_f("fist_invalid_flags", f, IE);
    f = 0;
    d2r_fp80_to_f64_bits(X(0, 0x7fff, J | 1), RN, &f);
    chk_f("fst_snan_flags", f, IE);
}

static void test_qualified_policy_and_pc64(void) {
    g_section = "qualified_policy";
    uint32_t f = 0;
    /* These simultaneous flags pin software policy, not hardware proof. */
    chk_x("sqrt_negative_subnormal", d2r_fp80_sqrt(X(1, 0, 1), C(64, RN), &f),
          1, 0x7fff, 0xc000000000000000ull);
    chk_f("sqrt_negative_subnormal_flags", f, IE | DE);
    f = 0;
    chk_x("subnormal_div_zero", d2r_fp80_div(X(0, 0, 1), X(0, 0, 0), C(64, RN), &f),
          0, 0x7fff, J);
    chk_f("subnormal_div_zero_flags", f, ZE | DE);
    f = 0;
    chk_x("nan_suppresses_de", d2r_fp80_add(X(0, 0, 1),
          X(0, 0x7fff, 0xc000000000000007ull), C(64, RN), &f),
          0, 0x7fff, 0xc000000000000007ull);
    chk_f("nan_suppresses_de_flags", f, 0);
    f = 0;
    chk_x("sqrt_true_pseudo", d2r_fp80_sqrt(X(0, 0, J), C(64, RN), &f),
          0, BIAS - 8191, J);
    chk_f("sqrt_true_pseudo_flags", f, DE);
    /* Both inputs are binary64-representable; PC64 keeps their exact sum.
     * Binary64/RN instead gives 1. No universal bridge equivalence follows. */
    f = 0;
    chk_x("one_plus_half_binary64_ulp_pc64",
          d2r_fp80_add(P2(0), P2(-53), C(64, RN), &f), 0, BIAS, J | 0x400);
    chk_f("pc64_sum_exact", f, 0);
    f = 0;
    chk_x("one_plus_half_binary64_ulp_pc53",
          d2r_fp80_add(P2(0), P2(-53), C(53, RN), &f), 0, BIAS, J);
    chk_f("pc53_sum_inexact", f, PE);
}

int main(void) {
    test_fst_denormal_de();
    test_tininess_boundary();
    test_pc_lattice();
    test_nan_policy();
    test_sqrt();
    test_sqrt_identity();
    test_negative_controls();
    test_store_policy_matrix();
    test_qualified_policy_and_pc64();
    printf("fp80_glm: %s (%d checks, %d failed)\n", g_fail ? "FAIL" : "PASS",
           g_total, g_fail);
    return g_fail ? 1 : 0;
}
