/* d2r/cpu.h — emulated x86 CPU context for lifted code.
 *
 * The lifter (tools/recomp/pcodelift.py) emits one C function per recovered
 * Ghidra function; every emitted function takes a d2r_cpu*. The register file
 * is a flat byte array indexed by Ghidra's x86 register-space offsets, so the
 * whole aliasing family (AL/AH/AX/EAX at offsets 0..3, CF/ZF/SF/OF/PF/AF/DF
 * around 0x200, EIP at 0x284, the x87 block at 0x1090-0x117F with ST0..ST7
 * 10-byte at 0x1100 + 16*i, XMM0..7 16-byte at 0x1200 + 0x40*i) is just byte
 * ranges — little-endian get/put helpers give 1..16-byte views and buffer
 * access covers any width. No name table is needed at runtime; the lifter
 * emits raw offsets.
 *
 * Values wider than 8 bytes (x87 80-bit, XMM 128-bit) travel as d2r_u128
 * (unsigned __int128, available on every gcc/clang 64-bit target we ship:
 * arm64 macOS/iOS, x86_64/arm64 Linux). x87 arithmetic runs in IEEE double —
 * a bring-up approximation of the Windows CRT's 53-bit precision-control
 * mode, with rounding-control honoured for FRNDINT/FIST. Binary64 does not
 * retain x87's extended exponent range or full extended input significands;
 * the supported cases and explicit gaps are in test_x87_regressions.py.
 * The lifter can opt into the bounded integer fp80 bridge; see LIFTER.md.
 *
 * ram-space traffic goes through d2r_memory (address_space.h), which owns
 * bounds checks and the trap hook; every accessor takes the original opcode
 * address (pc) so traps can be correlated with Ghidra.
 *
 * Portability note: signed casts of values with bit 63 set rely on the
 * gcc/clang two's-complement conversion rule (the only compilers targeted by
 * this project — Darwin/clang, Linux/gcc+clang). Helpers prefer explicit
 * xor/mask arithmetic where C11 alone is sufficient.
 */
#ifndef D2R_CPU_H
#define D2R_CPU_H

#include <stdint.h>
#include <string.h>

#include "d2r/address_space.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__SIZEOF_INT128__)
typedef unsigned __int128 d2r_u128;
#else
#error "d2r/cpu.h: lifted code needs unsigned __int128 (gcc/clang, 64-bit host)"
#endif

/* Ghidra's x86:LE:32 register space as used by Game.exe tops out at
 * 0x13D0 (XMM7 ends there; x87 control/status at 0x1090-0x10AF, ST0-7 at
 * 0x1100-0x117F). 0x2000 leaves headroom for register-space growth. */
#define D2R_REG_FILE_SIZE 0x2000u

/* Well-known register offsets (Ghidra x86:LE:32). */
#define D2R_REG_EAX  0x00u
#define D2R_REG_ECX  0x04u
#define D2R_REG_EDX  0x08u
#define D2R_REG_EBX  0x0Cu
#define D2R_REG_ESP  0x10u
#define D2R_REG_EBP  0x14u
#define D2R_REG_ESI  0x18u
#define D2R_REG_EDI  0x1Cu
#define D2R_REG_FS_OFFSET 0x110u /* FS segment base: fs:[x] = FS_OFFSET+x;
                                   set it to the thread's TEB address  */
#define D2R_REG_DF   0x20Au
#define D2R_REG_EIP  0x284u
#define D2R_REG_FPUCW 0x10A0u /* FPUControlWord (16-bit)                 */
#define D2R_REG_MXCSR 0x1094u
#define D2R_REG_FPUSW 0x10A2u /* FPUStatusWord (16-bit)                  */
#define D2R_REG_EFLAGS 0x280u /* packed eflags (pushfd/popfd only)        */
/* Lifter-private state inside the register file (no Ghidra register uses
 * 0x1F00+): the x87 stack TOP (0..7). Ghidra's x87 p-code keeps ST0..ST7
 * as fixed registers and rotates them on push/pop, so TOP never appears in
 * FPUStatusWord; the lifter maintains it here and splices it into every
 * FPUStatusWord read (fnstsw/fstsw/fnstenv), DT-010. */
#define D2R_REG_X87_TOP 0x1F00u
#define D2R_REG_X87_EXC 0x1F02u
#define D2R_REG_MOD_BASE 0x1F10u /* live module base for relocatable modules */

typedef struct d2r_guest_session d2r_guest_session;

typedef struct d2r_cpu {
    uint8_t     reg[D2R_REG_FILE_SIZE]; /* Ghidra x86 register space, LE bytes */
    d2r_memory *mem;                    /* flat 32-bit linear address space    */
    d2r_guest_session *session; /* NULL: legacy; owner retains through unwind */
} d2r_cpu;

/* Fresh thread state: zero registers, x87 control word 0x027F (Windows
 * default: all exceptions masked, 53-bit precision, round-to-nearest) and
 * MXCSR 0x1F80. Does not touch ESP — the caller places the stack. */
void d2r_cpu_init(d2r_cpu *c, d2r_memory *mem);

/* ---- traps -------------------------------------------------------------- */
typedef void (*d2r_cpu_trap_fn)(const char *what, uint32_t pc, void *user);
/* Default hook: fprintf(stderr) + abort(). Tests install counting hooks.
 * Hooks may return or escape to host recovery. CPU callbacks never infer
 * activation retirement. Optional seh_activation.h recovery marks must be
 * registered by the live host destination before execution, then explicitly
 * retired there after escape and before any CPU/owner reuse (or immediately
 * before the guaranteed escape). Returning hooks preserve owners. This also
 * applies to CALLOTHER/x87 hooks and independent memory/budget/signal exits;
 * every allowed exit needs coverage before enabling wrapper bookkeeping. */
void d2r_cpu_set_trap(d2r_cpu_trap_fn fn, void *user);

void d2r_trap(const char *what, uint32_t pc);            /* semantic edge  */
void d2r_callother(const char *name, uint32_t pc);       /* CALLOTHER hook */
void d2r_x87_todo(const char *op, uint32_t pc);          /* legacy stub    */

/* ---- guest exceptions raised by lifted instructions --------------------- */
/* A software interrupt (INT3, INT1, INTO, INT n) or a privileged instruction
 * (IN/OUT at IOPL 0) is not an instruction the lifter cannot translate: in a
 * 32-bit Windows process it has exactly one meaning — a specific exception
 * at a specific address. The lifter lowers those instructions to the entry
 * points below, which compute that exception and hand it to the runtime's
 * exception policy.
 *
 * The policy is the one RaiseException and the divide helpers already follow
 * (kernel32_boot_adapters.c, BOOT.md B6): this runtime has no SEH delivery,
 * so the exception is reported once through the trap channel with its code
 * and address. The entry points return only when the installed trap hook
 * returned; lifted code then continues with the instruction's remaining
 * p-code, exactly as it does after a returning RaiseException. */
#define D2R_EXC_BREAKPOINT            0x80000003u
#define D2R_EXC_SINGLE_STEP           0x80000004u
#define D2R_EXC_ACCESS_VIOLATION      0xC0000005u
#define D2R_EXC_INTEGER_OVERFLOW      0xC0000095u
#define D2R_EXC_PRIVILEGED_INSTRUCTION 0xC0000096u
#define D2R_EXC_STACK_BUFFER_OVERRUN  0xC0000409u  /* __fastfail (INT 29h) */
#define D2R_EXC_ASSERTION_FAILURE     0xC0000420u  /* INT 2Ch              */
#define D2R_EXC_NONCONTINUABLE        1u

typedef struct d2r_guest_exception {
    uint32_t code;      /* EXCEPTION_RECORD.ExceptionCode                    */
    uint32_t flags;     /* 0, or D2R_EXC_NONCONTINUABLE                      */
    uint32_t address;   /* EXCEPTION_RECORD.ExceptionAddress                 */
    uint32_t resume;    /* CONTEXT.Eip the handlers would observe            */
    uint32_t nparams;   /* NumberParameters (at most 2 here)                 */
    uint32_t params[2]; /* ExceptionInformation[]                            */
} d2r_guest_exception;

/* Opaque value the lifter gives Ghidra's `swi(n)` result (the "address of
 * interrupt handler n"): kernel space, never a guest code address. The
 * interrupt itself is the CALLIND through it, lowered to d2r_interrupt. */
#define D2R_SWI_VECTOR_BASE 0xFFFFFF00u

/* Pure classification of user-mode `INT vector` occupying [pc, next_pc):
 *   INT3 / CD 03  #BP  EXCEPTION_BREAKPOINT at next_pc-1 (the trap handler
 *                      assumes the one-byte form), one parameter 0
 *   INT1 (F1)     #DB  EXCEPTION_SINGLE_STEP at next_pc (a trap)
 *   INTO / CD 04  #OF  EXCEPTION_INT_OVERFLOW at next_pc-1
 *   INT 29h            __fastfail: non-continuable STATUS_STACK_BUFFER_OVERRUN,
 *                      parameter 0 = ECX (0 when c is NULL)
 *   INT 2Ch            STATUS_ASSERTION_FAILURE at pc
 *   anything else      the IDT gate is not reachable from ring 3: #GP, which
 *                      Windows reports as EXCEPTION_ACCESS_VIOLATION (read of
 *                      0xFFFFFFFF) at pc. This includes `CD 01`.
 * The lifter never emits the system-service gates 2Ah/2Bh/2Dh/2Eh (they are
 * kernel calls, not exceptions; it keeps them as traps). */
void d2r_interrupt_classify(const d2r_cpu *c, uint32_t vector, uint32_t pc,
                            uint32_t next_pc, d2r_guest_exception *out);
void d2r_interrupt(d2r_cpu *c, uint32_t vector, uint32_t pc,
                   uint32_t next_pc);
/* IN/OUT (and their string forms) in ring 3 at IOPL 0: #GP, reported by
 * Windows as EXCEPTION_PRIV_INSTRUCTION at pc. Guest state is untouched. */
void d2r_privileged(d2r_cpu *c, uint32_t pc, uint32_t next_pc);

/* ---- flat LE value plumbing (shared by registers, uniques and tests) --- */
/* Hosts are little-endian (arm64, x86_64), so fixed widths are plain
 * memcpys the compiler folds into single loads/stores once `size` is the
 * constant the lifter emits. */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "d2r/cpu.h: little-endian host required"
#endif
static inline uint64_t d2r_le_get(const void *p, uint32_t size) {
    switch (size) {
    case 1: return *(const uint8_t *)p;
    case 2: { uint16_t v; memcpy(&v, p, 2); return v; }
    case 4: { uint32_t v; memcpy(&v, p, 4); return v; }
    case 8: { uint64_t v; memcpy(&v, p, 8); return v; }
    default: {
        const uint8_t *b = (const uint8_t *)p;
        uint64_t v = 0;
        for (uint32_t i = 0; i < size && i < 8u; i++) v |= (uint64_t)b[i] << (8u * i);
        return v;
    }
    }
}
static inline void d2r_le_put(void *p, uint32_t size, uint64_t v) {
    switch (size) {
    case 1: *(uint8_t *)p = (uint8_t)v; return;
    case 2: { uint16_t x = (uint16_t)v; memcpy(p, &x, 2); return; }
    case 4: { uint32_t x = (uint32_t)v; memcpy(p, &x, 4); return; }
    case 8: memcpy(p, &v, 8); return;
    default: {
        uint8_t *b = (uint8_t *)p;
        for (uint32_t i = 0; i < size && i < 8u; i++) b[i] = (uint8_t)(v >> (8u * i));
    }
    }
}
static inline d2r_u128 d2r_le_get128(const void *p, uint32_t size) {
    if (size == 16) {
        d2r_u128 v;
        memcpy(&v, p, 16);
        return v;
    }
    const uint8_t *b = (const uint8_t *)p;
    d2r_u128 v = 0;
    for (uint32_t i = 0; i < size && i < 16u; i++) v |= (d2r_u128)b[i] << (8u * i);
    return v;
}
static inline void d2r_le_put128(void *p, uint32_t size, d2r_u128 v) {
    if (size == 16) {
        memcpy(p, &v, 16);
        return;
    }
    uint8_t *b = (uint8_t *)p;
    for (uint32_t i = 0; i < size && i < 16u; i++) b[i] = (uint8_t)(v >> (8u * i));
}

/* ---- register file ---------------------------------------------------- */
/* Width-limited LE access. Puts ignore value bits above the width, so
 * sub-register writes (AL into EAX, CF, ...) never disturb neighbouring
 * bytes. An out-of-range offset traps and reads as 0. The lifter only emits
 * constant in-range offsets, so the checks fold away when inlined. */
static inline int d2r__reg_ok(uint32_t off, uint32_t size) {
    return off <= D2R_REG_FILE_SIZE && size <= D2R_REG_FILE_SIZE - off;
}
static inline uint64_t d2r_reg_get(const d2r_cpu *c, uint32_t off, uint32_t size) {
    if (!d2r__reg_ok(off, size) || size > 8) {
        d2r_trap("register read out of range", off);
        return 0;
    }
    return d2r_le_get(&c->reg[off], size);
}
static inline void d2r_reg_put(d2r_cpu *c, uint32_t off, uint32_t size, uint64_t v) {
    if (!d2r__reg_ok(off, size) || size > 8) {
        d2r_trap("register write out of range", off);
        return;
    }
    d2r_le_put(&c->reg[off], size, v);
}
static inline d2r_u128 d2r_reg_get128(const d2r_cpu *c, uint32_t off, uint32_t size) {
    if (!d2r__reg_ok(off, size) || size > 16) {
        d2r_trap("register read out of range", off);
        return 0;
    }
    return d2r_le_get128(&c->reg[off], size);
}
static inline void d2r_reg_put128(d2r_cpu *c, uint32_t off, uint32_t size, d2r_u128 v) {
    if (!d2r__reg_ok(off, size) || size > 16) {
        d2r_trap("register write out of range", off);
        return;
    }
    d2r_le_put128(&c->reg[off], size, v);
}

/* Any-width register <-> host buffer copies (10-byte x87 ST(i), 16-byte
 * XMM). Out-of-range traps (reads then yield zeros). */
void d2r_reg_getbuf(const d2r_cpu *c, uint32_t off, void *out, uint32_t n);
void d2r_reg_putbuf(d2r_cpu *c, uint32_t off, const void *in, uint32_t n);

static inline uint32_t d2r_mod_base(const d2r_cpu *c) {
    return (uint32_t)d2r_reg_get(c, D2R_REG_MOD_BASE, 4u);
}
static inline void d2r_mod_base_set(d2r_cpu *c, uint32_t base) {
    d2r_reg_put(c, D2R_REG_MOD_BASE, 4u, base);
}

/* ---- ram space --------------------------------------------------------- */
/* LE access for widths 1/2/4/8 (width 8 is composed from two guarded 32-bit
 * accesses until address_space gains a 64-bit accessor). Traps carry pc. */
uint64_t d2r_load(d2r_memory *mem, uint32_t addr, uint32_t size, uint32_t pc);
void     d2r_store(d2r_memory *mem, uint32_t addr, uint32_t size, uint64_t v,
                   uint32_t pc);
/* Widths 9..16 (x87 tbyte, XMM) as a d2r_u128 value. */
d2r_u128 d2r_load128(d2r_memory *mem, uint32_t addr, uint32_t size, uint32_t pc);
void     d2r_store128(d2r_memory *mem, uint32_t addr, uint32_t size, d2r_u128 v,
                      uint32_t pc);
/* Any-width ram <-> host buffer (10-byte long doubles, 16-byte XMM saves). */
void d2r_loadbuf(d2r_memory *mem, uint32_t addr, void *out, uint32_t n,
                 uint32_t pc);
void d2r_storebuf(d2r_memory *mem, uint32_t addr, const void *in, uint32_t n,
                  uint32_t pc);

/* ---- integer helpers with P-code semantics ----------------------------- */
/* Sign-extend the low `size` bytes of v to 64 bits. */
static inline uint64_t d2r_sext(uint64_t v, uint32_t size) {
    if (size == 0 || size >= 8) return v;
    uint64_t sign = (uint64_t)1 << (8u * size - 1);
    return (v ^ sign) - sign; /* defined unsigned arithmetic: sign extends */
}
/* ... and to 128 bits (INT_SEXT into XMM-sized outputs). */
static inline d2r_u128 d2r_sext128(uint64_t v, uint32_t size) {
    uint64_t s = d2r_sext(v, size);
    return (d2r_u128)s | ((s >> 63) ? ((d2r_u128)~(uint64_t)0 << 64) : 0);
}

/* Division family. A zero divisor traps (matching the #DE the original code
 * would have taken); INT_MIN / -1 wraps to INT_MIN like common P-code
 * interpreters instead of raising C UB. Inputs must be width-exact; size is
 * 1..8 and selects the signedness/width of the operation. */
uint64_t d2r_div (uint64_t a, uint64_t b, uint32_t size, uint32_t pc);
uint64_t d2r_sdiv(uint64_t a, uint64_t b, uint32_t size, uint32_t pc);
uint64_t d2r_rem (uint64_t a, uint64_t b, uint32_t size, uint32_t pc);
uint64_t d2r_srem(uint64_t a, uint64_t b, uint32_t size, uint32_t pc);

/* POPCOUNT / LZCOUNT over the low `size` bytes (LZCOUNT(0) = size*8).
 * POPCOUNT runs for every parity flag, so it is a builtin, inline. */
static inline uint32_t d2r_popcount(uint64_t v, uint32_t size) {
    if (size < 8) v &= ((uint64_t)1 << (8u * size)) - 1;
    return (uint32_t)__builtin_popcountll(v);
}
uint32_t d2r_lzcount(uint64_t v, uint32_t size);
static inline uint32_t d2r_popcount128(d2r_u128 v, uint32_t size) {
    return size <= 8 ? d2r_popcount((uint64_t)v, size)
                     : d2r_popcount((uint64_t)v, 8) +
                       d2r_popcount((uint64_t)(v >> 64), size - 8);
}

/* ---- float bit plumbing (memcpy-based; no aliasing violations) --------- */
static inline float d2r_bits2f(uint32_t bits) {
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}
static inline uint32_t d2r_f2bits(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return bits;
}
static inline double d2r_bits2d(uint64_t bits) {
    double d;
    memcpy(&d, &bits, sizeof d);
    return d;
}
static inline uint64_t d2r_d2bits(double d) {
    uint64_t bits;
    memcpy(&bits, &d, sizeof bits);
    return bits;
}

/* FPUStatusWord as fnstsw sees it: stored bits with TOP (11..13) spliced in. */
static inline uint64_t d2r_x87_sw(const d2r_cpu *c) {
    uint32_t sw = (uint32_t)d2r_le_get(&c->reg[D2R_REG_FPUSW], 2);
    return (sw & ~0x3800u) | ((uint32_t)(c->reg[D2R_REG_X87_TOP] & 7u) << 11);
}
/* Opt-in fp80 status: private exceptions survive Ghidra C-bit rewrites. */
static inline uint64_t d2r_x87_sw_exact(const d2r_cpu *c) {
    uint32_t sw = (uint32_t)d2r_x87_sw(c);
    uint32_t exc = (sw | c->reg[D2R_REG_X87_EXC]) & 0x3fu;
    uint32_t cw = (uint32_t)d2r_le_get(&c->reg[D2R_REG_FPUCW], 2);
    sw = (sw & ~0x47bfu) | exc;
    sw |= (uint32_t)(c->reg[0x1090] & 1u) << 8;
    sw |= (uint32_t)(c->reg[0x1091] & 1u) << 9;
    sw |= (uint32_t)(c->reg[0x1092] & 1u) << 10;
    sw |= (uint32_t)(c->reg[0x1093] & 1u) << 14;
    if (exc & ~cw) sw |= 0x80u;
    return sw;
}
static inline void d2r_x87_restore_status(d2r_cpu *c) {
    uint32_t sw = (uint32_t)d2r_le_get(&c->reg[D2R_REG_FPUSW], 2);
    c->reg[D2R_REG_X87_EXC] = (uint8_t)(sw & 0x3fu);
    c->reg[0x1090] = (uint8_t)((sw >> 8) & 1u);
    c->reg[0x1091] = (uint8_t)((sw >> 9) & 1u);
    c->reg[0x1092] = (uint8_t)((sw >> 10) & 1u);
    c->reg[0x1093] = (uint8_t)((sw >> 14) & 1u);
}
static inline void d2r_x87_top_add(d2r_cpu *c, int delta) {
    c->reg[D2R_REG_X87_TOP] = (uint8_t)((c->reg[D2R_REG_X87_TOP] + delta) & 7);
}
static inline void d2r_x87_top_set(d2r_cpu *c, uint64_t sw) {
    c->reg[D2R_REG_X87_TOP] = (uint8_t)((sw >> 11) & 7u);
}

/* x86 NaN rules for arithmetic results (DT-011): a NaN result takes the
 * first NaN operand, quieted; a NaN created from non-NaN operands is the
 * x86 "real indefinite" (sign set: float 0xFFC00000, double
 * 0xFFF8000000000000). arm64 hosts produce a positive default NaN instead. */
static inline uint32_t d2r_nanfix32(uint32_t r, uint32_t a, uint32_t b) {
    if ((r & 0x7FFFFFFFu) <= 0x7F800000u) return r;
    if ((a & 0x7FFFFFFFu) > 0x7F800000u) return a | 0x00400000u;
    if ((b & 0x7FFFFFFFu) > 0x7F800000u) return b | 0x00400000u;
    return 0xFFC00000u;
}
static inline uint64_t d2r_nanfix64(uint64_t r, uint64_t a, uint64_t b) {
    const uint64_t inf = 0x7FF0000000000000ull, abs = 0x7FFFFFFFFFFFFFFFull;
    if ((r & abs) <= inf) return r;
    if ((a & abs) > inf) return a | 0x0008000000000000ull;
    if ((b & abs) > inf) return b | 0x0008000000000000ull;
    return 0xFFF8000000000000ull;
}
/* op: 0 add, 1 sub, 2 mul, 3 div, 4 sqrt (b ignored) */
static inline uint32_t d2r_farith32(int op, uint32_t a, uint32_t b) {
    float x = d2r_bits2f(a), y = d2r_bits2f(b), r;
    switch (op) {
    case 0: r = x + y; break;
    case 1: r = x - y; break;
    case 2: r = x * y; break;
    case 3: r = x / y; break;
    default: r = __builtin_sqrtf(x); b = a; break;
    }
    return d2r_nanfix32(d2r_f2bits(r), a, b);
}
static inline uint64_t d2r_farith64(int op, uint64_t a, uint64_t b) {
    double x = d2r_bits2d(a), y = d2r_bits2d(b), r;
    switch (op) {
    case 0: r = x + y; break;
    case 1: r = x - y; break;
    case 2: r = x * y; break;
    case 3: r = x / y; break;
    default: r = __builtin_sqrt(x); b = a; break;
    }
    return d2r_nanfix64(d2r_d2bits(r), a, b);
}

/* x87 80-bit extended <-> double. Conversion to double rounds to nearest
 * even (the 53-bit precision-control mode Windows runs in); NaN payloads
 * keep their top bits, infinities and signed zeros survive both ways. */
double   d2r_f80_to_d(d2r_u128 bits);
d2r_u128 d2r_d_to_f80(double d);

/* Round to integral per the x87 control word's RC field (FRNDINT, and the
 * ROUND step of FIST/FISTP) or per MXCSR.RC (SSE ROUND*, CVT*2SI). */
double d2r_x87_round(const d2r_cpu *c, double v);
double d2r_sse_round(const d2r_cpu *c, double v);
/* mode: 0 nearest-even, 1 down, 2 up, 3 toward zero (x87/SSE RC encoding) */
double d2r_round_mode(double v, uint32_t mode);

/* TRUNC (float -> signed int) with C UB made deterministic: values outside
 * int64 saturate at INT64_MIN/INT64_MAX and NaN maps to 0 (Ghidra leaves
 * out-of-range TRUNC undefined; D2 stays in range). */
int64_t d2r_trunc_f(float f);
int64_t d2r_trunc_d(double d);

/* FSCALE: v * 2^trunc(s) without libm. */
double d2r_fscale(double v, double s);

/* ---- CALLOTHER semantics --------------------------------------------------- */
/* LOCK / UNLOCK prefix bracket: one process-wide spinlock, so locked
 * read-modify-write instructions are atomic with respect to each other.
 * Owner-aware per thread: re-entering while owning is a no-op, ending
 * without owning is a no-op, and d2r_trap() releases it — a trap that
 * unwinds out of a bracket cannot deadlock later LOCKed instructions. */
void d2r_lock_begin(void);
void d2r_lock_end(void);

/* CPUID: returns the linear address of a 16-byte {EAX,EBX,EDX,ECX} block in
 * the arena (Ghidra's cpuid_* userops return a pointer the lifted code then
 * LOADs from). The block lives in the page at D2R_CPUID_PAGE, mapped R/W on
 * first use. Reported CPU: "GenuineIntel", family 6, FPU+TSC+CX8+CMOV only —
 * no MMX/SSE, so feature-detecting code takes the scalar paths. */
#define D2R_CPUID_PAGE 0x7FFE1000u
uint32_t d2r_cpuid(d2r_cpu *c, uint32_t leaf, uint32_t pc);

/* RDTSC: a monotonic nanosecond counter. */
uint64_t d2r_rdtsc(void);

/* ---- control flow ------------------------------------------------------- */
typedef void (*d2r_fn)(d2r_cpu *c);
#define D2R_COOPERATIVE_ABI 1u
typedef struct d2r_guest_certificate {
    d2r_fn fn;
    uint32_t abi;
} d2r_guest_certificate;
/* Certificates emitted alongside new bodies, or explicitly authored after a
 * native callback/cleanup audit. Never certify old objects by address alone.
 * Create copies the immutable allowlist. Bind/unbind/destroy only quiescently;
 * all CPUs of a session must bind it. No reset: allocate a new session only
 * after every CPU/callback/worker has retired. This API does not join workers. */
d2r_guest_session *d2r_guest_session_create(
    const d2r_guest_certificate *const *certificates, uint32_t count);
void d2r_guest_session_destroy(d2r_guest_session *session);
void d2r_cpu_bind_session(d2r_cpu *c, d2r_guest_session *session);
int d2r_guest_stopped(const d2r_cpu *c);
int d2r_guest_request_stop(d2r_cpu *c, uint32_t code);
int d2r_guest_exit_code(const d2r_guest_session *session, uint32_t *code);
/* Reject an uncertified function before executing it; fail-stop diagnostic.
 * Returning diagnostic hooks are unsupported for capability violations. */
int d2r_guest_admit(d2r_cpu *c, d2r_fn fn);
/* ---- host hooks on lifted functions ----------------------------------------
 * `build_game.py --guest-hook ENTRY` emits the lifted body of ENTRY as
 * f_ENTRY__lifted and puts a wrapper at the public symbol:
 *     if (d2r_guest_hook_run(ENTRY, c)) return;   // the host handled the call
 *     f_ENTRY__lifted(c);
 * so every direct and indirect call of that function is first offered to the
 * host. A hook that returns 1 must have produced the function's whole effect
 * on `c`, including popping the return address (and any callee-cleaned
 * arguments); returning 0 runs the lifted body untouched. Hooks run on guest
 * threads and may run concurrently, so they must only read state that is
 * safe there. Set and clear at any time (fn NULL clears); returns 0, or -1
 * when all D2R_GUEST_HOOK_MAX entries are in use. */
typedef int (*d2r_guest_hook_fn)(d2r_cpu *c, void *user);
#define D2R_GUEST_HOOK_MAX 8u
int d2r_guest_hook_set(uint32_t entry, d2r_guest_hook_fn fn, void *user);
/* Called by the generated wrappers only. */
int d2r_guest_hook_run(uint32_t entry, d2r_cpu *c);
/* Wrapper calls seen for `entry` so far, hooked or not: a host uses it to
 * tell a library built with the wrapper from one without (always 0). */
uint64_t d2r_guest_hook_calls(uint32_t entry);
/* Forget every hook and counter (tests, process teardown). */
void d2r_guest_hook_reset(void);

typedef struct d2r_target {
    uint32_t addr;   /* original linear address of the function entry */
    d2r_fn   fn;     /* lifted function: void f_XXXXXXXX(d2r_cpu *)   */
} d2r_target;

/* Install the lifted-function table (sorted by addr, from targets.c).
 * Pass NULL/0 to clear. The table is referenced, not copied. */
void d2r_set_targets(const d2r_target *sorted, uint32_t count);
const d2r_target *d2r_find_target(uint32_t addr);
/* Entry with the greatest addr <= `addr` (NULL if none): trap diagnostics. */
const d2r_target *d2r_nearest_target(uint32_t addr);

/* Indirect call/jump through the table (CALLIND / BRANCHIND / out-of-function
 * BRANCH). A table miss goes to the unresolved hook (dispatch.c installs one
 * that knows IAT thunks and shims); without a hook it traps loudly naming
 * pc and target. */
void d2r_dispatch(d2r_cpu *c, uint32_t target, uint32_t pc);

/* Direct CALL to an address the lifter did not lift (imports, skipped
 * thunks). Table first, then the unresolved hook, then a loud trap. */
void d2r_call_extern(d2r_cpu *c, uint32_t target, uint32_t pc);

/* A nonlocal unresolved-hook escape has the same explicit recovery-boundary
 * obligation as a CPU trap; neither dispatch entry point retires owners. */
typedef void (*d2r_unresolved_fn)(d2r_cpu *c, uint32_t target, uint32_t pc);
void d2r_set_unresolved_hook(d2r_unresolved_fn fn);
/* Explicit resolver audit, cleared by the legacy setter. */
int d2r_set_cooperative_unresolved_hook(d2r_unresolved_fn fn, uint32_t abi);

#ifdef __cplusplus
}
#endif
#endif /* D2R_CPU_H */
