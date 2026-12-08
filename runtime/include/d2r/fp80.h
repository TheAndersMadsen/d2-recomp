/* fp80.h — exact x87 80-bit extended values in portable software.
 *
 * Independent, self-contained primitives for the x87 approximation gaps
 * listed in docs/reversing/X87_VERIFICATION.md. Nothing here touches the
 * CPU state, the lifter or the host FPU: every result is computed with
 * integer arithmetic (uint64_t / unsigned __int128). No host long double is
 * used anywhere. See docs/reversing/FP80.md for the contract and its limits.
 *
 * Value layout (identical to the bit pattern held in a d2r_u128 by cpu.h):
 *   bits  0..63  significand, explicit integer bit J at bit 63
 *   bits 64..78  biased exponent (bias 16383)
 *   bit  79      sign
 *
 * Every arithmetic primitive takes a d2r_fp80_ctl (guest precision control
 * and rounding control, normally decoded from FPUCW) and ORs IEEE-style
 * status bits into *flags (may be NULL). Exceptions are always handled with
 * the x87 *masked* response; unmasked traps, stack/tag effects and TOP are
 * the caller's business.
 */
#ifndef D2R_FP80_H
#define D2R_FP80_H

#include <stdint.h>

#if !defined(__SIZEOF_INT128__)
#error "d2r/fp80.h needs unsigned __int128 (gcc/clang, 64-bit host)"
#endif

typedef struct {
    uint64_t sig; /* significand, J bit at 63                    */
    uint16_t se;  /* sign << 15 | biased exponent (15 bits)      */
} d2r_fp80;

#define D2R_FP80_BIAS    16383
#define D2R_FP80_EXP_MAX 0x7FFF

/* Rounding control: same encoding as FPUCW bits 10-11 / MXCSR RC. */
enum { D2R_FP80_RC_NEAREST = 0, D2R_FP80_RC_DOWN = 1,
       D2R_FP80_RC_UP = 2, D2R_FP80_RC_ZERO = 3 };

/* Precision control (significand bits), from FPUCW bits 8-9. */
enum { D2R_FP80_PC_24 = 24, D2R_FP80_PC_53 = 53, D2R_FP80_PC_64 = 64 };

typedef struct {
    uint8_t prec; /* 24, 53 or 64 */
    uint8_t rc;   /* D2R_FP80_RC_* */
} d2r_fp80_ctl;

/* Status bits, positioned as in the x87 status word (masked responses).
 * C1 is set when the last rounding increased the magnitude (x87 "rounded
 * up"); it is cleared by nothing here — callers that model C1 should clear
 * their copy before an operation. */
enum {
    D2R_FP80_IE = 0x0001, /* invalid operation       */
    D2R_FP80_DE = 0x0002, /* denormal operand        */
    D2R_FP80_ZE = 0x0004, /* divide by zero          */
    D2R_FP80_OE = 0x0008, /* overflow                */
    D2R_FP80_UE = 0x0010, /* underflow               */
    D2R_FP80_PE = 0x0020, /* precision (inexact)     */
    D2R_FP80_C1 = 0x0200  /* rounded away from zero  */
};

typedef enum {
    D2R_FP80_ZERO, D2R_FP80_SUBNORMAL, D2R_FP80_NORMAL, D2R_FP80_INF,
    D2R_FP80_QNAN, D2R_FP80_SNAN,
    D2R_FP80_UNSUPPORTED /* unnormal, pseudo-NaN, pseudo-infinity */
} d2r_fp80_class;

typedef enum { D2R_FP80_LT, D2R_FP80_EQ, D2R_FP80_GT,
               D2R_FP80_UNORDERED } d2r_fp80_cmp;

/* ---- bits, fields, construction --------------------------------------- */

d2r_fp80_ctl d2r_fp80_ctl_from_cw(uint16_t fpucw); /* PC reserved(01)->64 */
d2r_fp80_ctl d2r_fp80_ctl_make(int prec, int rc);

d2r_fp80 d2r_fp80_make(int sign, uint16_t biased_exp, uint64_t sig);
static inline int      d2r_fp80_sign(d2r_fp80 x) { return x.se >> 15; }
static inline uint16_t d2r_fp80_exp80(d2r_fp80 x) { return x.se & 0x7FFFu; }
static inline uint64_t d2r_fp80_significand64(d2r_fp80 x) { return x.sig; }

d2r_fp80 d2r_fp80_from_bits(unsigned __int128 bits);  /* cpu.h d2r_u128 */
unsigned __int128 d2r_fp80_to_bits(d2r_fp80 x);
d2r_fp80 d2r_fp80_load(const uint8_t bytes[10]);      /* little-endian  */
void d2r_fp80_store(d2r_fp80 x, uint8_t bytes[10]);

d2r_fp80_class d2r_fp80_classify(d2r_fp80 x);
int d2r_fp80_is_nan(d2r_fp80 x); /* QNaN or SNaN */

/* Default "real indefinite" QNaN: sign 1, exp 0x7FFF, sig C000...0. */
d2r_fp80 d2r_fp80_indefinite(void);

/* ---- conversions -------------------------------------------------------- */

/* FILD: exact for every width (never rounds). */
d2r_fp80 d2r_fp80_from_i64(int64_t v);
d2r_fp80 d2r_fp80_from_i32(int32_t v);
d2r_fp80 d2r_fp80_from_i16(int16_t v);

/* FLD m32/m64: exact. SNaN input -> quieted NaN + IE; subnormal -> DE. */
d2r_fp80 d2r_fp80_from_f64_bits(uint64_t bits, uint32_t *flags);
d2r_fp80 d2r_fp80_from_f32_bits(uint32_t bits, uint32_t *flags);

/* FST m64/m32: one direct rounding with the given RC into the narrow
 * format's precision AND exponent range (no double rounding). NaNs keep
 * the high payload bits and are quieted; SNaN raises IE. Denormal and
 * pseudo-denormal sources do not add DE, following the instruction-specific
 * FST/FSTP contract (Intel SDM rev093 Vol.2A), rather than the general
 * arithmetic classification. Hardware flags remain unverified. */
uint64_t d2r_fp80_to_f64_bits(d2r_fp80 x, int rc, uint32_t *flags);
uint32_t d2r_fp80_to_f32_bits(d2r_fp80 x, int rc, uint32_t *flags);

/* FIST/FISTP with guest RC (width 16, 32 or 64). NaN, infinity, unsupported
 * or out-of-range -> integer indefinite (most negative value) + IE.
 * Denormal/pseudo-denormal sources do not add DE (Vol.2A FIST/FISTP).
 * FISTTP is this with rc = D2R_FP80_RC_ZERO. */
int64_t d2r_fp80_to_int(d2r_fp80 x, int width, int rc, uint32_t *flags);

/* ---- arithmetic (PC applies to add/sub/mul/div, as on the x87) ---------- */

d2r_fp80 d2r_fp80_add(d2r_fp80 a, d2r_fp80 b, d2r_fp80_ctl c, uint32_t *flags);
d2r_fp80 d2r_fp80_sub(d2r_fp80 a, d2r_fp80 b, d2r_fp80_ctl c, uint32_t *flags);
d2r_fp80 d2r_fp80_mul(d2r_fp80 a, d2r_fp80 b, d2r_fp80_ctl c, uint32_t *flags);
d2r_fp80 d2r_fp80_div(d2r_fp80 a, d2r_fp80 b, d2r_fp80_ctl c, uint32_t *flags);

/* FRNDINT: round to integral value with c.rc; PC is ignored. */
d2r_fp80 d2r_fp80_round_int(d2r_fp80 x, d2r_fp80_ctl c, uint32_t *flags);

/* FSCALE: st0 * 2^trunc(st1), rounded to 64 bits with c.rc; PC ignored. */
d2r_fp80 d2r_fp80_scale(d2r_fp80 st0, d2r_fp80 st1, d2r_fp80_ctl c,
                        uint32_t *flags);

/* FSQRT: exact integer square root rounded once at c.prec with c.rc
 * (PC applies to FSQRT per Intel SDM 8.1.5.2). Denormal operand raises
 * DE; sqrt(-0) = -0 without IE; any other negative operand (including
 * -inf) and unsupported encodings raise IE and
 * return real indefinite; NaN inputs follow the x87 propagation rules.
 * Combined IE|DE on negative denormals is hardware-unverified policy.
 * The result of FSQRT on a positive finite extended operand is inside the
 * normal range, so OE/UE can never be raised. */
d2r_fp80 d2r_fp80_sqrt(d2r_fp80 x, d2r_fp80_ctl c, uint32_t *flags);

d2r_fp80 d2r_fp80_neg(d2r_fp80 x); /* FCHS: sign flip only, no flags */
d2r_fp80 d2r_fp80_abs(d2r_fp80 x); /* FABS                          */

/* FCOM-style (signaling=1: any NaN raises IE) or FUCOM-style (signaling=0:
 * only SNaN raises IE). +0 == -0. Unsupported encodings -> unordered + IE. */
d2r_fp80_cmp d2r_fp80_compare(d2r_fp80 a, d2r_fp80 b, int signaling,
                              uint32_t *flags);

/* ======================================================================
 * Inherited proposed x87 execution layer; bounded subset implemented below
 * ======================================================================
 *
 * Per-context state is the lifted thread's d2r_cpu register file (cpu.h),
 * in Ghidra's x86:LE:32 layout plus lifter-private bytes:
 *
 *   ST0..ST7      0x1100 + 16*i, 10 bytes, *stack-relative* (Ghidra rotates
 *                 the eight registers on push/pop instead of moving TOP)
 *   C0 C1 C2 C3   0x1090..0x1093, one byte each (0/1)
 *   FPUCW         0x10A0  control word: PC bits 8-9, RC bits 10-11
 *   FPUSW         0x10A2  status word as Ghidra composes it (C bits only:
 *                 every FCOM rewrites the whole word)
 *   FPUTagWord    0x10A4  only written by FLDENV/FRSTOR p-code
 *   TOP           0x1F00  lifter-private (DT-010)
 *   VALID         0x1F01  lifter-private: bit j = physical register j is
 *                 non-empty (abridged tag word), kept by d2r_x87_push/pop
 *   EXC           0x1F02  lifter-private: sticky IE DE ZE OE UE PE (bits
 *                 0..5), because Ghidra's FCOM p-code clobbers FPUSW
 *
 * Values travel as the 80-bit pattern in the low bits of a d2r_u128, i.e.
 * exactly what the lifter's 10-byte varnode reads and writes carry.
 *
 * Wave12: only arithmetic/conversion *_x and fscale are implemented, using
 * the integer primitives above. Other out-of-line declarations below remain
 * proposals, not linkable functionality. No SoftFloat dependency is needed.
 * The inherited fast paths below have not been accepted or validated here;
 * they omit flags and rely on host rounding. Integrators must call *_x
 * directly (or define D2R_X87_ALWAYS_EXACT for split-path wrappers).
 *
 * Inherited intended two-path design (not an acceptance claim):
 *   d2r_x87_<op>     guarded fast path: when FPUCW selects PC=53 and
 *                    RC=nearest and every operand is exactly a binary64
 *                    normal (or zero), the host IEEE double operation gives
 *                    the identical 80-bit result; the result is checked
 *                    against the cases where IEEE double and PC53 x87 can
 *                    differ (overflow, underflow/double-rounding near the
 *                    binary64 subnormal range) and anything else falls
 *                    through to the exact path. Sticky exception bits are
 *                    NOT updated when the fast case hits.
 *   d2r_x87_<op>_x   exact path: integer primitives in fp80.c
 *                    with PC/RC from FPUCW, specials and unsupported encodings
 *                    through the reference library above; ORs IE DE ZE OE UE
 *                    PE into EXC.
 * Build -DD2R_X87_ALWAYS_EXACT to route every op through the exact path.
 * The fast path requires the host FPU in IEEE round-to-nearest without
 * flush-to-zero (the arm64/x86-64 default; d2r_x87_host_ok() checks it) and
 * code compiled without -ffast-math.
 */
#include "d2r/cpu.h"

#define D2R_X87_REG_C0    0x1090u
#define D2R_X87_REG_C1    0x1091u
#define D2R_X87_REG_C2    0x1092u
#define D2R_X87_REG_C3    0x1093u
#define D2R_X87_REG_CW    0x10A0u
#define D2R_X87_REG_SW    0x10A2u
#define D2R_X87_REG_TW    0x10A4u
#define D2R_X87_REG_ST0   0x1100u
#define D2R_X87_REG_TOP   0x1F00u
#define D2R_X87_REG_VALID 0x1F01u
#define D2R_X87_REG_EXC   0x1F02u

/* Ghidra x87 constant loads arrive as FLOAT2FLOAT of these binary64
 * constants; the x87 loads 64-bit-precision constants rounded per RC. */
enum { D2R_X87_K_L2T, D2R_X87_K_L2E, D2R_X87_K_PI, D2R_X87_K_LG2,
       D2R_X87_K_LN2 };

/* ---- state ------------------------------------------------------------- */
static inline uint16_t d2r_x87_cw(const d2r_cpu *c) {
    return (uint16_t)d2r_le_get(&c->reg[D2R_X87_REG_CW], 2);
}
static inline void d2r_x87_exc_or(d2r_cpu *c, uint32_t f) {
    c->reg[D2R_X87_REG_EXC] |= (uint8_t)(f & 0x3Fu);
}
/* Full architectural status word as fnstsw reports it: stored FPUSW with
 * the sticky EXC ledger ORed over bits 0..5, C0..C3 from their byte
 * registers, TOP from the stack model, ES/B when any ledger exception is
 * unmasked in FPUCW. EXC carries the reference-scoped set (see the bridge
 * notes below), so this reproduces the difftest oracle's fnstsw rather
 * than the full IA-32 ledger; fp80.c documents the probe matrix. */
uint16_t d2r_x87_status(const d2r_cpu *c);
/* FNINIT/FINIT: CW 0x037F, SW 0, all registers empty, TOP 0. */
void d2r_x87_fninit(d2r_cpu *c);
/* FNCLEX: clear EXC (and ES/B). */
void d2r_x87_fnclex(d2r_cpu *c);
/* Push/pop bookkeeping that also maintains the abridged tag (VALID).
 * Drop-in replacements for cpu.h d2r_x87_top_add(c, -1/+1). */
static inline void d2r_x87_push(d2r_cpu *c) {
    uint8_t top = (uint8_t)((c->reg[D2R_X87_REG_TOP] - 1u) & 7u);
    c->reg[D2R_X87_REG_TOP] = top;
    c->reg[D2R_X87_REG_VALID] |= (uint8_t)(1u << top);
}
static inline void d2r_x87_pop(d2r_cpu *c) {
    uint8_t top = (uint8_t)(c->reg[D2R_X87_REG_TOP] & 7u);
    c->reg[D2R_X87_REG_VALID] &= (uint8_t)~(1u << top);
    c->reg[D2R_X87_REG_TOP] = (uint8_t)((top + 1u) & 7u);
}
/* Full 16-bit tag word (physical order, 2 bits per register: 00 valid,
 * 01 zero, 10 special, 11 empty) from VALID, TOP and ST contents — the
 * FNSTENV/FNSAVE value. FLDENV/FRSTOR: d2r_x87_set_tag_word. */
uint16_t d2r_x87_tag_word(const d2r_cpu *c);
void d2r_x87_set_tag_word(d2r_cpu *c, uint16_t tw);
/* Physical register R(j) <-> ST((j - TOP) & 7) mapping helpers. */
d2r_u128 d2r_x87_phys_get(const d2r_cpu *c, unsigned j);
void d2r_x87_phys_put(d2r_cpu *c, unsigned j, d2r_u128 v);
/* Host FPU check for the fast path: round-to-nearest, subnormals kept. */
int d2r_x87_host_ok(void);

/* ---- implemented exact bridge (fp80.c; integer primitives) ------------ */
/* Flag policy (docs/fleet/SW_EXACT.md): the *_x arithmetic, load, store,
 * compare, sqrt, round and fscale bridges promote only IE and ZE into the
 * sticky EXC ledger — the difftest oracle's fnstsw provably surfaces no
 * DE/PE/OE/UE and no IE, so promoting them diverges on fnstsw-reading
 * code (corpus row FUN_00604fe0). C1 stays the round-up byte. FIST/FISTP
 * (fist_x) and TRUNC keep the full IA-32 ledger (IE..PE) and the C1
 * round-up byte; the d2r_fp80_* primitives above always report the full
 * flag set through their own flags output. */
d2r_u128 d2r_x87_add_x(d2r_cpu *c, d2r_u128 a, d2r_u128 b);
d2r_u128 d2r_x87_sub_x(d2r_cpu *c, d2r_u128 a, d2r_u128 b);
d2r_u128 d2r_x87_mul_x(d2r_cpu *c, d2r_u128 a, d2r_u128 b);
d2r_u128 d2r_x87_div_x(d2r_cpu *c, d2r_u128 a, d2r_u128 b);
d2r_u128 d2r_x87_sqrt_x(d2r_cpu *c, d2r_u128 a);
d2r_u128 d2r_x87_rndint_x(d2r_cpu *c, d2r_u128 a);     /* FRNDINT       */
uint32_t d2r_x87_to_f32_x(d2r_cpu *c, d2r_u128 a);     /* FST m32       */
uint64_t d2r_x87_to_f64_x(d2r_cpu *c, d2r_u128 a);     /* FST m64       */
d2r_u128 d2r_x87_from_f32_x(d2r_cpu *c, uint32_t bits); /* FLD m32      */
d2r_u128 d2r_x87_from_f64_x(d2r_cpu *c, uint64_t bits); /* FLD m64      */
/* p-code TRUNC of a 10-byte value into nbytes (2, 4, 8): toward zero; NaN,
 * infinity, unsupported or out of range -> integer indefinite (most
 * negative value of the width) + IE; inexact -> PE. Result is the
 * two's-complement pattern zero-extended to 64 bits. */
uint64_t d2r_x87_trunc_x(d2r_cpu *c, d2r_u128 a, unsigned nbytes);
/* Complete masked FIST/FISTP value conversion with guest RC. Prefer this
 * over ROUND/TRUNC: invalid conversion suppresses newly generated PE/C1.
 * No pop/trap handling. Valid widths: 2, 4, 8; invalid width -> 64-bit
 * indefinite + IE. TRUNC uses the same fallback and preserves existing C1.
 * Bridge operations OR flags into EXC only, not Ghidra's composed SW.
 * Arithmetic, loads, stores, FIST, FRNDINT and FSCALE replace the C1 byte;
 * other state is untouched. Unmasked exceptions still return masked values.
 */
uint64_t d2r_x87_fist_x(d2r_cpu *c, d2r_u128 a, unsigned nbytes);
d2r_u128 d2r_x87_fscale(d2r_cpu *c, d2r_u128 st0, d2r_u128 st1);
/* CALLOTHER x87 transcendental userops (Ghidra's pure `f2xm1` / `log2`
 * models — FYL2X's ST1 multiply and pop are surrounding p-code). Computed
 * oracle-scoped: fp80 -> binary64 -> libm -> fp80 widening, no exception
 * or C1 writes — probe evidence in docs/reversing/FP80.md shows the
 * difftest oracle (Unicorn/QEMU helpers) reports none and computes in
 * binary64 exactly like this. */
d2r_u128 d2r_x87_f2xm1_x(d2r_cpu *c, d2r_u128 a);
d2r_u128 d2r_x87_log2_x(d2r_cpu *c, d2r_u128 a);
d2r_u128 d2r_x87_const(const d2r_cpu *c, int k);       /* FLDPI etc.    */
/* Lifter hook for FLOAT2FLOAT(const 8-byte) -> 10: returns the x87 FLDxx
 * constant when `dbits` is the binary64 image Ghidra uses for one, else
 * the exact widening of `dbits`. */
d2r_u128 d2r_x87_fld_const64(const d2r_cpu *c, uint64_t dbits);
/* Instruction-level operations Ghidra's p-code approximates. They read and
 * write ST0/ST1 and C0..C3 in the register file directly. */
void d2r_x87_fprem(d2r_cpu *c);   /* ST0 = partial rem, C2 incomplete,
                                     C0 C3 C1 = quotient bits 2 1 0     */
void d2r_x87_fprem1(d2r_cpu *c);  /* IEEE (round-to-nearest) variant    */
d2r_u128 d2r_x87_f2xm1(d2r_cpu *c, d2r_u128 st0);
d2r_u128 d2r_x87_fyl2x(d2r_cpu *c, d2r_u128 st0, d2r_u128 st1);
d2r_u128 d2r_x87_fyl2xp1(d2r_cpu *c, d2r_u128 st0, d2r_u128 st1);
d2r_u128 d2r_x87_fpatan(d2r_cpu *c, d2r_u128 st0, d2r_u128 st1);
/* FSIN/FCOS/FPTAN on ST0: |x| >= 2^63 -> C2=1 and ST0 unchanged (the
 * caller then reduces with FPREM1); otherwise C2=0. */
d2r_u128 d2r_x87_fsin(d2r_cpu *c, d2r_u128 st0);
d2r_u128 d2r_x87_fcos(d2r_cpu *c, d2r_u128 st0);
/* FSINCOS/FPTAN deliver two values: *st0_out goes to the pushed ST0
 * (cos / 1.0), the return value replaces the old ST0 (sin / tan). */
d2r_u128 d2r_x87_fsincos(d2r_cpu *c, d2r_u128 st0, d2r_u128 *st0_out);
d2r_u128 d2r_x87_fptan(d2r_cpu *c, d2r_u128 st0, d2r_u128 *st0_out);

/* ---- exact and cheap in pure integer arithmetic (no fast/exact split) -- */
static inline d2r_u128 d2r_x87_pack(uint32_t se, uint64_t sig) {
    return ((d2r_u128)(se & 0xFFFFu) << 64) | sig;
}
/* FILD of any width (INT2FLOAT): exact, no flags. */
static inline d2r_u128 d2r_x87_from_int(int64_t v) {
    if (v == 0) return 0;
    uint32_t s = v < 0 ? 0x8000u : 0u;
    uint64_t m = v < 0 ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
    int lz = __builtin_clzll(m);
    return d2r_x87_pack(s | (uint32_t)(16383 + 63 - lz), m << lz);
}
static inline d2r_u128 d2r_x87_neg(d2r_u128 a) {    /* FCHS */
    return a ^ ((d2r_u128)0x8000u << 64);
}
static inline d2r_u128 d2r_x87_abs(d2r_u128 a) {    /* FABS */
    return a & ~((d2r_u128)0x8000u << 64);
}
/* Unordered operand for FCOM/FUCOM/FCOMI: NaN, or an encoding the 387+
 * rejects (unnormal, pseudo-NaN, pseudo-infinity). p-code FLOAT_NAN. */
static inline int d2r_x87_isnan(d2r_u128 a) {
    uint64_t sig = (uint64_t)a;
    uint32_t e = (uint32_t)(a >> 64) & 0x7FFFu;
    if (e == 0) return 0;
    if (!(sig >> 63)) return 1;                       /* unsupported */
    return e == 0x7FFFu && (sig << 1) != 0;
}
/* Total-order key of an ordered operand (pseudo-denormals equal their
 * normal twins; +0 == -0). Only meaningful when !d2r_x87_isnan(a). */
static inline __int128 d2r_x87__key(d2r_u128 a) {
    uint64_t sig = (uint64_t)a;
    uint32_t se = (uint32_t)(a >> 64) & 0xFFFFu, e = se & 0x7FFFu;
    if (e == 0 && (sig >> 63)) e = 1;                 /* pseudo-denormal */
    __int128 k = (__int128)(((d2r_u128)e << 64) | sig);
    return (se & 0x8000u) ? -k : k;
}
static inline int d2r_x87_eq(d2r_u128 a, d2r_u128 b) {   /* FLOAT_EQUAL */
    return !d2r_x87_isnan(a) && !d2r_x87_isnan(b) &&
           d2r_x87__key(a) == d2r_x87__key(b);
}
static inline int d2r_x87_lt(d2r_u128 a, d2r_u128 b) {   /* FLOAT_LESS  */
    return !d2r_x87_isnan(a) && !d2r_x87_isnan(b) &&
           d2r_x87__key(a) < d2r_x87__key(b);
}
static inline int d2r_x87_le(d2r_u128 a, d2r_u128 b) {   /* FLOAT_LESSEQUAL */
    return !d2r_x87_isnan(a) && !d2r_x87_isnan(b) &&
           d2r_x87__key(a) <= d2r_x87__key(b);
}

/* ---- guarded fast path -------------------------------------------------- */
#define D2R_X87_FAST_MASK 0x0F00u   /* PC | RC                         */
#define D2R_X87_FAST_CW   0x0200u   /* PC = 53 bits, RC = nearest      */

/* Is `a` exactly a binary64 normal or zero? Then store its value. */
static inline int d2r_x87__as_f64(d2r_u128 a, double *out) {
    uint64_t sig = (uint64_t)a;
    uint32_t se = (uint32_t)(a >> 64) & 0xFFFFu, e = se & 0x7FFFu;
    uint64_t b;
    if ((sig & 0x80000000000007FFull) == 0x8000000000000000ull &&
        e - 0x3C01u <= 0x43FEu - 0x3C01u)
        b = ((uint64_t)(se >> 15) << 63) | ((uint64_t)(e - 0x3C00u) << 52) |
            ((sig >> 11) & 0x000FFFFFFFFFFFFFull);
    else if (sig == 0 && e == 0)
        b = (uint64_t)(se >> 15) << 63;
    else
        return 0;
    memcpy(out, &b, sizeof b);
    return 1;
}
/* Widen a binary64 normal or zero (exact); other classes go out of line. */
static inline d2r_u128 d2r_x87__from_f64_bits(uint64_t b, d2r_cpu *c) {
    uint32_t de = (uint32_t)(b >> 52) & 0x7FFu;
    uint32_t s = (uint32_t)(b >> 63) << 15;
    if (de - 1u < 0x7FEu)
        return d2r_x87_pack(s | (de + 0x3C00u),
                            (b << 11) | 0x8000000000000000ull);
    if (!(b << 1)) return d2r_x87_pack(s, 0);
    return d2r_x87_from_f64_x(c, b);
}
/* Result filters. add/sub of binary64 operands is exact whenever the
 * result is subnormal, so only overflow can differ. mul/div must stay
 * strictly above the smallest normal: an exact result just below it
 * rounds differently at 53 bits with the extended exponent range. */
static inline int d2r_x87__ok_addsub(uint64_t rb) {
    return ((rb >> 52) & 0x7FFu) != 0x7FFu;
}
static inline int d2r_x87__ok_muldiv(uint64_t rb) {
    uint32_t e = (uint32_t)(rb >> 52) & 0x7FFu;
    return e - 1u < 0x7FEu && (rb << 1) != 0x0020000000000000ull;
}

static inline d2r_u128 d2r_x87_add(d2r_cpu *c, d2r_u128 a, d2r_u128 b) {
#ifndef D2R_X87_ALWAYS_EXACT
    double x, y;
    if ((d2r_x87_cw(c) & D2R_X87_FAST_MASK) == D2R_X87_FAST_CW &&
        d2r_x87__as_f64(a, &x) && d2r_x87__as_f64(b, &y)) {
        uint64_t rb = d2r_d2bits(x + y);
        if (d2r_x87__ok_addsub(rb)) return d2r_x87__from_f64_bits(rb, c);
    }
#endif
    return d2r_x87_add_x(c, a, b);
}
static inline d2r_u128 d2r_x87_sub(d2r_cpu *c, d2r_u128 a, d2r_u128 b) {
#ifndef D2R_X87_ALWAYS_EXACT
    double x, y;
    if ((d2r_x87_cw(c) & D2R_X87_FAST_MASK) == D2R_X87_FAST_CW &&
        d2r_x87__as_f64(a, &x) && d2r_x87__as_f64(b, &y)) {
        uint64_t rb = d2r_d2bits(x - y);
        if (d2r_x87__ok_addsub(rb)) return d2r_x87__from_f64_bits(rb, c);
    }
#endif
    return d2r_x87_sub_x(c, a, b);
}
static inline d2r_u128 d2r_x87_mul(d2r_cpu *c, d2r_u128 a, d2r_u128 b) {
#ifndef D2R_X87_ALWAYS_EXACT
    double x, y;
    if ((d2r_x87_cw(c) & D2R_X87_FAST_MASK) == D2R_X87_FAST_CW &&
        d2r_x87__as_f64(a, &x) && d2r_x87__as_f64(b, &y)) {
        uint64_t rb = d2r_d2bits(x * y);
        if (d2r_x87__ok_muldiv(rb)) return d2r_x87__from_f64_bits(rb, c);
        if (!(rb << 1) && (x == 0 || y == 0)) return d2r_x87_pack(
            (uint32_t)(rb >> 63) << 15, 0);
    }
#endif
    return d2r_x87_mul_x(c, a, b);
}
static inline d2r_u128 d2r_x87_div(d2r_cpu *c, d2r_u128 a, d2r_u128 b) {
#ifndef D2R_X87_ALWAYS_EXACT
    double x, y;
    if ((d2r_x87_cw(c) & D2R_X87_FAST_MASK) == D2R_X87_FAST_CW &&
        d2r_x87__as_f64(a, &x) && d2r_x87__as_f64(b, &y) && y != 0) {
        uint64_t rb = d2r_d2bits(x / y);
        if (d2r_x87__ok_muldiv(rb)) return d2r_x87__from_f64_bits(rb, c);
        if (!(rb << 1) && x == 0) return d2r_x87_pack(
            (uint32_t)(rb >> 63) << 15, 0);
    }
#endif
    return d2r_x87_div_x(c, a, b);
}
/* sqrt of a binary64 normal is a binary64 normal: no range checks. */
static inline d2r_u128 d2r_x87_sqrt(d2r_cpu *c, d2r_u128 a) {
#ifndef D2R_X87_ALWAYS_EXACT
    double x;
    if ((d2r_x87_cw(c) & D2R_X87_FAST_MASK) == D2R_X87_FAST_CW &&
        d2r_x87__as_f64(a, &x) && !((uint32_t)(a >> 64) & 0x8000u))
        return d2r_x87__from_f64_bits(d2r_d2bits(__builtin_sqrt(x)), c);
#endif
    return d2r_x87_sqrt_x(c, a);
}
/* p-code ROUND on a 10-byte value: FRNDINT and FIST's rounding step.
 * Integral results of binary64 inputs are binary64; PC does not apply. */
static inline d2r_u128 d2r_x87_rndint(d2r_cpu *c, d2r_u128 a) {
#ifndef D2R_X87_ALWAYS_EXACT
    double x, r;
    if (d2r_x87__as_f64(a, &x)) {
        switch ((d2r_x87_cw(c) >> 10) & 3u) {
        case 0: r = __builtin_nearbyint(x); break; /* host RN = even ties */
        case 1: r = __builtin_floor(x); break;
        case 2: r = __builtin_ceil(x); break;
        default: r = __builtin_trunc(x); break;
        }
        return d2r_x87__from_f64_bits(d2r_d2bits(r), c);
    }
#endif
    return d2r_x87_rndint_x(c, a);
}
/* FST m32: one rounding with guest RC; binary64 inputs round identically
 * on the host when RC = nearest. PC does not apply to stores. */
static inline uint32_t d2r_x87_to_f32(d2r_cpu *c, d2r_u128 a) {
#ifndef D2R_X87_ALWAYS_EXACT
    double x;
    if (!(d2r_x87_cw(c) & 0x0C00u) && d2r_x87__as_f64(a, &x))
        return d2r_f2bits((float)x);
#endif
    return d2r_x87_to_f32_x(c, a);
}
/* FST m64: a binary64-exact value stores without rounding in any RC. */
static inline uint64_t d2r_x87_to_f64(d2r_cpu *c, d2r_u128 a) {
#ifndef D2R_X87_ALWAYS_EXACT
    double x;
    if (d2r_x87__as_f64(a, &x)) return d2r_d2bits(x);
#endif
    return d2r_x87_to_f64_x(c, a);
}
/* FLD m64 / m32: exact widening; SNaN -> quiet + IE, subnormal -> DE. */
static inline d2r_u128 d2r_x87_from_f64(d2r_cpu *c, uint64_t bits) {
    return d2r_x87__from_f64_bits(bits, c);
}
static inline d2r_u128 d2r_x87_from_f32(d2r_cpu *c, uint32_t bits) {
    uint32_t fe = (bits >> 23) & 0xFFu;
    if (fe - 1u < 0xFEu)
        return d2r_x87_pack(((bits >> 31) << 15) | (fe + 16383u - 127u),
                            ((uint64_t)bits << 40) | 0x8000000000000000ull);
    if (!(bits << 1)) return d2r_x87_pack((bits >> 31) << 15, 0);
    return d2r_x87_from_f32_x(c, bits);
}
/* p-code TRUNC 10 -> nbytes (after ROUND: FIST/FISTP). */
static inline uint64_t d2r_x87_trunc(d2r_cpu *c, d2r_u128 a, unsigned nbytes) {
    uint64_t sig = (uint64_t)a;
    uint32_t se = (uint32_t)(a >> 64) & 0xFFFFu, e = se & 0x7FFFu;
    if (e >= 16383u && e < 16383u + 8u * nbytes - 1u && (sig >> 63)) {
        unsigned sh = 63u - (e - 16383u);
        if (!(sig << 1 << (63u - sh))) {              /* integral, in range */
            uint64_t m = sig >> sh;
            uint64_t v = (se & 0x8000u) ? (uint64_t)0 - m : m;
            return nbytes >= 8 ? v : v & (((uint64_t)1 << (8u * nbytes)) - 1u);
        }
    }
    return d2r_x87_trunc_x(c, a, nbytes);
}

#endif /* D2R_FP80_H */
