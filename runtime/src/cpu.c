/* d2r/cpu.c — emulated x86 CPU context implementation.
 * See include/d2r/cpu.h for the contract. Compile with -DD2R_SELFTEST to
 * build the self-test main() (cpu_test.c is the standalone variant). */
#define _POSIX_C_SOURCE 200809L /* clock_gettime */
#include "d2r/cpu.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void d2r_cpu_init(d2r_cpu *c, d2r_memory *mem) {
    memset(c->reg, 0, sizeof c->reg);
    c->mem = mem;
    c->session = NULL;
    d2r_reg_put(c, D2R_REG_FPUCW, 2, 0x027Fu);
    d2r_reg_put(c, D2R_REG_MXCSR, 4, 0x1F80u);
}

/* An atomic packed word publishes first code and stop in one release CAS.
 * Code occupies low 32 bits; bit 32 distinguishes code zero from running. */
struct d2r_guest_session {
    _Atomic uint64_t exit_word;
    uint32_t count;
    d2r_fn functions[];
};

d2r_guest_session *d2r_guest_session_create(
        const d2r_guest_certificate *const *certificates, uint32_t count) {
    if (!certificates || !count) return NULL;
    for (uint32_t i = 0; i < count; i++)
        if (!certificates[i] || !certificates[i]->fn ||
            certificates[i]->abi != D2R_COOPERATIVE_ABI) return NULL;
    size_t bytes = (size_t)count * sizeof(d2r_fn);
    if (bytes / sizeof(d2r_fn) != count ||
        bytes > SIZE_MAX - sizeof(d2r_guest_session)) return NULL;
    d2r_guest_session *s = malloc(sizeof *s + bytes);
    if (!s) return NULL;
    atomic_init(&s->exit_word, 0);
    s->count = count;
    for (uint32_t i = 0; i < count; i++) s->functions[i] = certificates[i]->fn;
    return s;
}
void d2r_guest_session_destroy(d2r_guest_session *s) { free(s); }
void d2r_cpu_bind_session(d2r_cpu *c, d2r_guest_session *s) { c->session = s; }
int d2r_guest_exit_code(const d2r_guest_session *s, uint32_t *code) {
    uint64_t word = s ? atomic_load_explicit(&s->exit_word, memory_order_acquire) : 0;
    if (!word) return 0;
    if (code) *code = (uint32_t)word;
    return 1;
}
int d2r_guest_stopped(const d2r_cpu *c) {
    return c && d2r_guest_exit_code(c->session, NULL);
}
int d2r_guest_request_stop(d2r_cpu *c, uint32_t code) {
    if (!c || !c->session) return 0;
    uint64_t expected = 0;
    (void)atomic_compare_exchange_strong_explicit(&c->session->exit_word,
        &expected, (UINT64_C(1) << 32) | code,
        memory_order_release, memory_order_relaxed);
    return 1;
}
int d2r_guest_admit(d2r_cpu *c, d2r_fn fn) {
    if (!c->session) return 1;
    if (d2r_guest_stopped(c)) return 0;
    for (uint32_t i = 0; i < c->session->count; i++)
        if (c->session->functions[i] == fn) return 1;
    d2r_trap("cooperative target lacks audited capability", 0);
    return 0;
}

/* ---- host hooks on lifted functions --------------------------------------
 * A small fixed table: an entry claims a slot the first time it is set or
 * run and keeps it. `fn` is the publication point; `user` is written before
 * it and read after it, so a running hook never sees a half-installed pair
 * of a first installation. Replacing a live hook's user while it runs is the
 * caller's race to avoid (clear, then set). */
typedef struct guest_hook_slot {
    _Atomic uint32_t entry;                 /* 0 = free */
    _Atomic(d2r_guest_hook_fn) fn;
    _Atomic(void *) user;
    _Atomic uint64_t calls;
} guest_hook_slot;
static guest_hook_slot g_guest_hooks[D2R_GUEST_HOOK_MAX];

static guest_hook_slot *guest_hook_slot_of(uint32_t entry, int claim) {
    if (!entry) return NULL;
    for (uint32_t i = 0; i < D2R_GUEST_HOOK_MAX; i++) {
        uint32_t seen = atomic_load_explicit(&g_guest_hooks[i].entry, memory_order_acquire);
        if (seen == entry) return &g_guest_hooks[i];
        if (seen || !claim) continue;
        uint32_t expected = 0;
        if (atomic_compare_exchange_strong_explicit(&g_guest_hooks[i].entry, &expected, entry,
                memory_order_acq_rel, memory_order_acquire) || expected == entry)
            return &g_guest_hooks[i];
    }
    return NULL;
}
int d2r_guest_hook_set(uint32_t entry, d2r_guest_hook_fn fn, void *user) {
    guest_hook_slot *slot = guest_hook_slot_of(entry, fn != NULL);
    if (!slot) return fn ? -1 : 0;
    if (!fn) {
        atomic_store_explicit(&slot->fn, NULL, memory_order_release);
        return 0;
    }
    atomic_store_explicit(&slot->user, user, memory_order_release);
    atomic_store_explicit(&slot->fn, fn, memory_order_release);
    return 0;
}
int d2r_guest_hook_run(uint32_t entry, d2r_cpu *c) {
    guest_hook_slot *slot = guest_hook_slot_of(entry, 1);
    if (!slot) return 0;
    atomic_fetch_add_explicit(&slot->calls, 1, memory_order_relaxed);
    d2r_guest_hook_fn fn = atomic_load_explicit(&slot->fn, memory_order_acquire);
    if (!fn) return 0;
    return fn(c, atomic_load_explicit(&slot->user, memory_order_acquire)) != 0;
}
uint64_t d2r_guest_hook_calls(uint32_t entry) {
    guest_hook_slot *slot = guest_hook_slot_of(entry, 0);
    return slot ? atomic_load_explicit(&slot->calls, memory_order_relaxed) : 0;
}
void d2r_guest_hook_reset(void) {
    for (uint32_t i = 0; i < D2R_GUEST_HOOK_MAX; i++) {
        atomic_store_explicit(&g_guest_hooks[i].fn, NULL, memory_order_release);
        atomic_store_explicit(&g_guest_hooks[i].user, NULL, memory_order_release);
        atomic_store_explicit(&g_guest_hooks[i].calls, 0, memory_order_relaxed);
        atomic_store_explicit(&g_guest_hooks[i].entry, 0, memory_order_release);
    }
}

/* ---- trap plumbing ------------------------------------------------------ */

static void default_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    fprintf(stderr, "d2r: TRAP %s (at pc 0x%08x)\n", what, pc);
    abort();
}

static d2r_cpu_trap_fn g_trap = default_trap;
static void           *g_trap_user;

void d2r_cpu_set_trap(d2r_cpu_trap_fn fn, void *user) {
    g_trap = fn ? fn : default_trap;
    g_trap_user = user;
}

void d2r_trap(const char *what, uint32_t pc) {
    d2r_lock_end();      /* never report (or unwind) while holding LOCK */
    g_trap(what, pc, g_trap_user);
}

void d2r_callother(const char *name, uint32_t pc) {
    char buf[128];
    snprintf(buf, sizeof buf, "CALLOTHER %s", name);
    g_trap(buf, pc, g_trap_user);
}

void d2r_x87_todo(const char *op, uint32_t pc) {
    char buf[128];
    snprintf(buf, sizeof buf, "x87 80-bit %s not implemented (TODO)", op);
    g_trap(buf, pc, g_trap_user);
}

/* ---- guest exceptions raised by lifted instructions --------------------- */

static const char *exception_name(uint32_t code) {
    switch (code) {
    case D2R_EXC_BREAKPOINT:             return "EXCEPTION_BREAKPOINT";
    case D2R_EXC_SINGLE_STEP:            return "EXCEPTION_SINGLE_STEP";
    case D2R_EXC_ACCESS_VIOLATION:       return "EXCEPTION_ACCESS_VIOLATION";
    case D2R_EXC_INTEGER_OVERFLOW:       return "EXCEPTION_INT_OVERFLOW";
    case D2R_EXC_PRIVILEGED_INSTRUCTION: return "EXCEPTION_PRIV_INSTRUCTION";
    case D2R_EXC_STACK_BUFFER_OVERRUN:   return "STATUS_STACK_BUFFER_OVERRUN";
    case D2R_EXC_ASSERTION_FAILURE:      return "STATUS_ASSERTION_FAILURE";
    default:                             return "exception";
    }
}

/* The one exception policy for instruction-raised exceptions: no SEH
 * delivery, so report through the trap channel (same contract as the
 * RaiseException adapter). Returns only if the trap hook returned. */
static void raise_guest_exception(const char *origin, uint32_t pc,
                                  const d2r_guest_exception *e) {
    char msg[192];
    snprintf(msg, sizeof msg,
             "%s raises %s (code %08x) at %08x: this runtime has no SEH "
             "delivery", origin, exception_name(e->code), e->code,
             e->address);
    d2r_trap(msg, pc);      /* like every trap: the executing instruction */
}

void d2r_interrupt_classify(const d2r_cpu *c, uint32_t vector, uint32_t pc,
                            uint32_t next_pc, d2r_guest_exception *out) {
    d2r_guest_exception e = { 0, 0, pc, pc, 0, { 0, 0 } };
    vector &= 0xFFu;
    if (vector == 3u) {                     /* #BP: DPL-3 gate, a trap      */
        e.code = D2R_EXC_BREAKPOINT;
        e.address = e.resume = next_pc - 1u;
        e.nparams = 1;                      /* BREAKPOINT_BREAK              */
    } else if (vector == 4u) {              /* #OF: DPL-3 gate, a trap      */
        e.code = D2R_EXC_INTEGER_OVERFLOW;
        e.address = next_pc - 1u;
        e.resume = next_pc;
    } else if (vector == 1u && next_pc - pc == 1u) { /* F1 (ICEBP): #DB     */
        e.code = D2R_EXC_SINGLE_STEP;
        e.address = e.resume = next_pc;
    } else if (vector == 0x29u) {           /* __fastfail                   */
        e.code = D2R_EXC_STACK_BUFFER_OVERRUN;
        e.flags = D2R_EXC_NONCONTINUABLE;
        e.nparams = 1;
        e.params[0] = c ? (uint32_t)d2r_reg_get(c, D2R_REG_ECX, 4) : 0u;
    } else if (vector == 0x2Cu) {           /* KiRaiseAssertion             */
        e.code = D2R_EXC_ASSERTION_FAILURE;
    } else {                                /* gate DPL < 3: #GP            */
        e.code = D2R_EXC_ACCESS_VIOLATION;
        e.nparams = 2;
        e.params[0] = 0u;                   /* read                         */
        e.params[1] = 0xFFFFFFFFu;
    }
    *out = e;
}

void d2r_interrupt(d2r_cpu *c, uint32_t vector, uint32_t pc,
                   uint32_t next_pc) {
    d2r_guest_exception e;
    char origin[24];
    d2r_interrupt_classify(c, vector, pc, next_pc, &e);
    snprintf(origin, sizeof origin, "INT %02Xh", vector & 0xFFu);
    raise_guest_exception(origin, pc, &e);
}

void d2r_privileged(d2r_cpu *c, uint32_t pc, uint32_t next_pc) {
    d2r_guest_exception e = { D2R_EXC_PRIVILEGED_INSTRUCTION, 0, pc, pc, 0,
                              { 0, 0 } };
    (void)c;
    (void)next_pc;
    raise_guest_exception("privileged instruction", pc, &e);
}

/* ---- register file ------------------------------------------------------ */

void d2r_reg_getbuf(const d2r_cpu *c, uint32_t off, void *out, uint32_t n) {
    if (off > D2R_REG_FILE_SIZE || n > D2R_REG_FILE_SIZE - off) {
        d2r_trap("register read out of range", off);
        memset(out, 0, n);
        return;
    }
    memcpy(out, &c->reg[off], n);
}

void d2r_reg_putbuf(d2r_cpu *c, uint32_t off, const void *in, uint32_t n) {
    if (off > D2R_REG_FILE_SIZE || n > D2R_REG_FILE_SIZE - off) {
        d2r_trap("register write out of range", off);
        return;
    }
    memcpy(&c->reg[off], in, n);
}

/* ---- ram space ----------------------------------------------------------- */

/* A multi-part access must not wrap past 0xFFFFFFFF into low memory: the
 * whole [addr, addr+n) range is validated before any 32-bit offset is
 * added (an x86 access at 0xFFFFFFFC+8 faults; it never reads 0x0). */
static int span_wraps(d2r_memory *mem, uint32_t addr, uint32_t n,
                      uint32_t pc, int is_write) {
    if (n == 0 || addr <= 0xFFFFFFFFu - (n - 1u)) return 0;
    /* Report it as the memory fault it is: touch the last byte of the
     * space, which is the never-mapped top guard (LOADER.md §2), so the
     * arena's trap hook fires with the right read/write kind. */
    if (is_write) d2r_store8(mem, 0xFFFFFFFFu, 0, pc);
    else (void)d2r_load8(mem, 0xFFFFFFFFu, pc);
    d2r_trap(is_write ? "store wraps the 32-bit address space"
                      : "load wraps the 32-bit address space", pc);
    return 1;
}

uint64_t d2r_load(d2r_memory *mem, uint32_t addr, uint32_t size, uint32_t pc) {
    if (size == 8 && span_wraps(mem, addr, 8, pc, 0)) return 0;
    switch (size) {
    case 1: return d2r_load8(mem, addr, pc);
    case 2: return d2r_load16(mem, addr, pc);
    case 4: return d2r_load32(mem, addr, pc);
    case 8: /* LE: low word at addr, high word at addr+4 */
        return (uint64_t)d2r_load32(mem, addr + 4u, pc) << 32 |
               d2r_load32(mem, addr, pc);
    default:
        d2r_trap("unsupported load width", pc);
        return 0;
    }
}

void d2r_store(d2r_memory *mem, uint32_t addr, uint32_t size, uint64_t v,
               uint32_t pc) {
    if (size == 8 && span_wraps(mem, addr, 8, pc, 1)) return;
    switch (size) {
    case 1: d2r_store8(mem, addr, (uint8_t)v, pc); return;
    case 2: d2r_store16(mem, addr, (uint16_t)v, pc); return;
    case 4: d2r_store32(mem, addr, (uint32_t)v, pc); return;
    case 8:
        d2r_store32(mem, addr, (uint32_t)v, pc);
        d2r_store32(mem, addr + 4u, (uint32_t)(v >> 32), pc);
        return;
    default:
        d2r_trap("unsupported store width", pc);
        return;
    }
}

void d2r_loadbuf(d2r_memory *mem, uint32_t addr, void *out, uint32_t n,
                 uint32_t pc) {
    uint8_t *b = (uint8_t *)out;
    if (span_wraps(mem, addr, n, pc, 0)) {
        memset(out, 0, n);
        return;
    }
    for (uint32_t i = 0; i < n; i++) {
        b[i] = d2r_load8(mem, addr + i, pc);
    }
}

void d2r_storebuf(d2r_memory *mem, uint32_t addr, const void *in, uint32_t n,
                  uint32_t pc) {
    const uint8_t *b = (const uint8_t *)in;
    if (span_wraps(mem, addr, n, pc, 1)) return;
    for (uint32_t i = 0; i < n; i++) {
        d2r_store8(mem, addr + i, b[i], pc);
    }
}

d2r_u128 d2r_load128(d2r_memory *mem, uint32_t addr, uint32_t size,
                     uint32_t pc) {
    uint8_t b[16] = {0};
    if (size > 16) {
        d2r_trap("unsupported load width", pc);
        return 0;
    }
    d2r_loadbuf(mem, addr, b, size, pc);
    return d2r_le_get128(b, size);
}

void d2r_store128(d2r_memory *mem, uint32_t addr, uint32_t size, d2r_u128 v,
                  uint32_t pc) {
    uint8_t b[16];
    if (size > 16) {
        d2r_trap("unsupported store width", pc);
        return;
    }
    d2r_le_put128(b, size, v);
    d2r_storebuf(mem, addr, b, size, pc);
}

/* ---- integer helpers ------------------------------------------------------ */

static int64_t signed_at(uint64_t v, uint32_t size) {
    return (int64_t)d2r_sext(v, size); /* gcc/clang: two's-complement cast */
}

static uint64_t div_zero(const char *what, uint32_t pc) {
    d2r_trap(what, pc);
    return 0; /* unreachable with the default (aborting) trap hook */
}

uint64_t d2r_div(uint64_t a, uint64_t b, uint32_t size, uint32_t pc) {
    if (size < 8) {
        uint64_t m = size ? ((uint64_t)1 << (8u * size)) - 1 : 0;
        a &= m;
        b &= m;
    }
    if (b == 0) return div_zero("INT_DIV by zero", pc);
    return a / b;
}

uint64_t d2r_rem(uint64_t a, uint64_t b, uint32_t size, uint32_t pc) {
    if (size < 8) {
        uint64_t m = size ? ((uint64_t)1 << (8u * size)) - 1 : 0;
        a &= m;
        b &= m;
    }
    if (b == 0) return div_zero("INT_REM by zero", pc);
    return a % b;
}

uint64_t d2r_sdiv(uint64_t a, uint64_t b, uint32_t size, uint32_t pc) {
    if (b == 0 || (b == (uint64_t)0xFFFFFFFFFFFFFFFFull &&
                   a == (uint64_t)0x8000000000000000ull)) {
        if (b == 0) return div_zero("INT_SDIV by zero", pc);
        return a; /* Generic P-code wrap policy; lifted x86 IDIV traps first. */
    }
    return (uint64_t)(signed_at(a, size) / signed_at(b, size));
}

uint64_t d2r_srem(uint64_t a, uint64_t b, uint32_t size, uint32_t pc) {
    if (b == 0) return div_zero("INT_SREM by zero", pc);
    if (b == (uint64_t)0xFFFFFFFFFFFFFFFFull &&
        a == (uint64_t)0x8000000000000000ull) {
        return 0; /* INT64_MIN % -1 */
    }
    return (uint64_t)(signed_at(a, size) % signed_at(b, size));
}

uint32_t d2r_lzcount(uint64_t v, uint32_t size) {
    uint32_t width = (size && size <= 8) ? 8u * size : 64u;
    uint32_t n = 0;
    for (uint32_t i = 0; i < width; i++) {
        if ((v >> (width - 1u - i)) & 1u) break;
        n++;
    }
    return n;
}

/* ---- float helpers --------------------------------------------------------- */

int64_t d2r_trunc_f(float f) {
    if (f != f) return 0;                                /* NaN */
    if (f <= -9.2233720368547758e18f) return INT64_MIN;
    if (f >= 9.2233720368547758e18f) return INT64_MAX;
    return (int64_t)f;
}

int64_t d2r_trunc_d(double d) {
    if (d != d) return 0;                                /* NaN */
    if (d <= -9.2233720368547758e18) return INT64_MIN;
    if (d >= 9.2233720368547758e18) return INT64_MAX;
    return (int64_t)d;
}

/* x87 80-bit <-> double, pure integer arithmetic (no libm: cpu.c links
 * without -lm). Layout: bits 0..63 mantissa with explicit integer bit 63,
 * bits 64..78 exponent (bias 16383), bit 79 sign. */
static uint32_t clz64(uint64_t v) {
    uint32_t n = 0;
    if (!v) return 64;
    while (!(v & 0x8000000000000000ull)) {
        v <<= 1;
        n++;
    }
    return n;
}

d2r_u128 d2r_d_to_f80(double d) {
    uint64_t b = d2r_d2bits(d);
    uint64_t sign = b >> 63;
    uint32_t e11 = (uint32_t)(b >> 52) & 0x7FFu;
    uint64_t frac = b & 0x000FFFFFFFFFFFFFull;
    uint64_t mant;
    uint32_t e15;
    if (e11 == 0x7FFu) {                       /* inf / NaN */
        e15 = 0x7FFFu;
        mant = 0x8000000000000000ull | (frac << 11);
    } else if (e11 == 0) {
        if (frac == 0) {                       /* +-0 */
            e15 = 0;
            mant = 0;
        } else {                               /* double denormal: normalize */
            uint64_t m = frac << 11;
            uint32_t lz = clz64(m);
            mant = m << lz;
            e15 = 15361u - lz;
        }
    } else {
        e15 = e11 - 1023u + 16383u;
        mant = 0x8000000000000000ull | (frac << 11);
    }
    return (d2r_u128)mant |
           ((d2r_u128)((sign << 15) | e15) << 64);
}

double d2r_f80_to_d(d2r_u128 bits) {
    uint64_t mant = (uint64_t)bits;
    uint32_t se = (uint32_t)(bits >> 64) & 0xFFFFu;
    uint64_t sign = (uint64_t)(se >> 15) << 63;
    int32_t e = (int32_t)(se & 0x7FFFu);
    if (e == 0x7FFF) {
        if ((mant << 1) == 0) return d2r_bits2d(sign | 0x7FF0000000000000ull);
        uint64_t f = (mant << 1) >> 12;        /* top payload bits */
        return d2r_bits2d(sign | 0x7FF8000000000000ull | f);
    }
    if (mant == 0) return d2r_bits2d(sign);
    if (e == 0) e = 1;                         /* f80 denormal exponent */
    uint32_t lz = clz64(mant);                 /* unnormals/denormals */
    mant <<= lz;
    int32_t E = e - 16383 - (int32_t)lz;       /* value = mant * 2^(E-63) */
    if (E > 1023) return d2r_bits2d(sign | 0x7FF0000000000000ull);
    if (E >= -1022) {
        uint64_t m = mant >> 11, rem = mant & 0x7FFu;
        if (rem > 0x400u || (rem == 0x400u && (m & 1u))) m++;
        if (m == (1ull << 53)) {
            m >>= 1;
            E++;
            if (E > 1023) return d2r_bits2d(sign | 0x7FF0000000000000ull);
        }
        return d2r_bits2d(sign | ((uint64_t)(E + 1023) << 52) |
                          (m & 0x000FFFFFFFFFFFFFull));
    }
    uint32_t total = 11u + (uint32_t)(-1022 - E);   /* double denormal */
    if (total > 64u) return d2r_bits2d(sign);
    uint64_t m = total == 64u ? 0 : mant >> total;
    uint64_t rem = total == 64u ? mant : mant & ((1ull << total) - 1u);
    uint64_t half = 1ull << (total - 1u);
    if (rem > half || (rem == half && (m & 1u))) m++;
    return d2r_bits2d(sign | m);               /* m == 2^52 -> min normal */
}

double d2r_round_mode(double v, uint32_t mode) {
    if (v != v) return v;                                    /* NaN */
    if (v >= 4503599627370496.0 || v <= -4503599627370496.0) return v;
    double t = (double)(int64_t)v;                           /* toward 0 */
    double r = t;
    switch (mode & 3u) {
    case 0: {                                                /* nearest even */
        double diff = v - t;                                 /* exact */
        if (diff > 0.5 || diff < -0.5) {
            r = t + (diff > 0 ? 1.0 : -1.0);
        } else if (diff == 0.5 || diff == -0.5) {
            if ((int64_t)t & 1) r = t + (diff > 0 ? 1.0 : -1.0);
        }
        break;
    }
    case 1: if (t > v) r = t - 1.0; break;                   /* down */
    case 2: if (t < v) r = t + 1.0; break;                   /* up */
    default: break;                                          /* chop */
    }
    if (r == 0.0 && d2r_d2bits(v) >> 63) r = d2r_bits2d(1ull << 63); /* -0 */
    return r;
}

double d2r_x87_round(const d2r_cpu *c, double v) {
    return d2r_round_mode(v, (uint32_t)(d2r_reg_get(c, D2R_REG_FPUCW, 2) >> 10));
}

double d2r_sse_round(const d2r_cpu *c, double v) {
    return d2r_round_mode(v, (uint32_t)(d2r_reg_get(c, D2R_REG_MXCSR, 4) >> 13));
}

double d2r_fscale(double v, double s) {
    if (v != v || s != s) return v + s;
    if (s > 4096.0) s = 4096.0;
    if (s < -4096.0) s = -4096.0;
    int64_t n = (int64_t)s;                       /* trunc toward zero */
    /* multiply in steps that never overflow the exponent of the factor */
    while (n > 0) {
        int64_t k = n > 1000 ? 1000 : n;
        v *= d2r_bits2d((uint64_t)(1023 + k) << 52);
        n -= k;
    }
    while (n < 0) {
        int64_t k = n < -1000 ? -1000 : n;
        v *= d2r_bits2d((uint64_t)(1023 + k) << 52);
        n -= k;
    }
    return v;
}

/* ---- CALLOTHER semantics ------------------------------------------------------ */

static atomic_flag g_lock = ATOMIC_FLAG_INIT;
static _Thread_local int t_owns_lock;

/* Owner-aware: a LOCK bracket is never nested inside one instruction, so a
 * thread that still owns the lock (a trap unwound out of the bracket via a
 * longjmp-ing hook) simply keeps it instead of deadlocking on itself. */
void d2r_lock_begin(void) {
    if (t_owns_lock) return;
    while (atomic_flag_test_and_set_explicit(&g_lock, memory_order_acquire)) {
        /* spin: locked instructions are a handful of ops */
    }
    t_owns_lock = 1;
}

void d2r_lock_end(void) {
    if (!t_owns_lock) return;
    t_owns_lock = 0;
    atomic_flag_clear_explicit(&g_lock, memory_order_release);
}

uint32_t d2r_cpuid(d2r_cpu *c, uint32_t leaf, uint32_t pc) {
    /* {EAX, EBX, EDX, ECX} — the order Ghidra's CPUID p-code reads back */
    uint32_t v[4] = {0, 0, 0, 0};
    if (leaf == 0) {
        v[0] = 1;                 /* highest basic leaf */
        v[1] = 0x756E6547u;       /* "Genu" */
        v[2] = 0x49656E69u;       /* "ineI" */
        v[3] = 0x6C65746Eu;       /* "ntel" */
    } else if (leaf == 1) {
        v[0] = 0x00000633u;       /* family 6, model 3, stepping 3 */
        v[2] = (1u << 0) | (1u << 4) | (1u << 8) | (1u << 15); /* FPU TSC CX8 CMOV */
    }
    /* one 16-byte slot per leaf class so concurrent CPUIDs don't collide */
    uint32_t slot = (leaf & 7u) | ((leaf >> 31) << 3);
    uint32_t addr = D2R_CPUID_PAGE + 16u * slot;
    if (!d2r_mem_is_mapped(c->mem, D2R_CPUID_PAGE, 0x1000u) &&
        d2r_mem_map(c->mem, D2R_CPUID_PAGE, 0x1000u,
                    D2R_PROT_READ | D2R_PROT_WRITE) != 0) {
        d2r_trap("CPUID: cannot map the CPUID page", pc);
        return addr;
    }
    for (uint32_t i = 0; i < 4; i++) d2r_store32(c->mem, addr + 4u * i, v[i], pc);
    return addr;
}

uint64_t d2r_rdtsc(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

/* ---- control flow ----------------------------------------------------------- */

static const d2r_target *g_targets;
static uint32_t          g_target_count;
static d2r_unresolved_fn g_unresolved;
static uint32_t g_unresolved_abi;

void d2r_set_targets(const d2r_target *sorted, uint32_t count) {
    g_targets = sorted;
    g_target_count = count;
}

void d2r_set_unresolved_hook(d2r_unresolved_fn fn) {
    g_unresolved = fn;
    g_unresolved_abi = 0;
}
int d2r_set_cooperative_unresolved_hook(d2r_unresolved_fn fn, uint32_t abi) {
    if (!fn || abi != D2R_COOPERATIVE_ABI) return -1;
    g_unresolved = fn;
    g_unresolved_abi = abi;
    return 0;
}

const d2r_target *d2r_find_target(uint32_t addr) {
    uint32_t lo = 0, hi = g_target_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (g_targets[mid].addr < addr) {
            lo = mid + 1;
        } else if (g_targets[mid].addr > addr) {
            hi = mid;
        } else {
            return &g_targets[mid];
        }
    }
    return NULL;
}

const d2r_target *d2r_nearest_target(uint32_t addr) {
    uint32_t lo = 0, hi = g_target_count;     /* first entry > addr */
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (g_targets[mid].addr <= addr) lo = mid + 1;
        else hi = mid;
    }
    return lo ? &g_targets[lo - 1] : NULL;
}

void d2r_dispatch(d2r_cpu *c, uint32_t target, uint32_t pc) {
    if (d2r_guest_stopped(c)) return;
    const d2r_target *t = d2r_find_target(target);
    if (t) {
        if (d2r_guest_admit(c, t->fn)) t->fn(c);
        return;
    }
    if (g_unresolved) {
        if (c->session && g_unresolved_abi != D2R_COOPERATIVE_ABI) {
            d2r_trap("cooperative resolver lacks audited capability", pc);
            return;
        }
        g_unresolved(c, target, pc);
        return;
    }
    char buf[96];
    snprintf(buf, sizeof buf, "indirect target 0x%08x not lifted", target);
    d2r_trap(buf, pc);
}

void d2r_call_extern(d2r_cpu *c, uint32_t target, uint32_t pc) {
    if (d2r_guest_stopped(c)) return;
    const d2r_target *t = d2r_find_target(target);
    if (t) {
        if (d2r_guest_admit(c, t->fn)) t->fn(c);
        return;
    }
    if (g_unresolved) {
        if (c->session && g_unresolved_abi != D2R_COOPERATIVE_ABI) {
            d2r_trap("cooperative resolver lacks audited capability", pc);
            return;
        }
        g_unresolved(c, target, pc);
        return;
    }
    char buf[96];
    snprintf(buf, sizeof buf,
             "call to unlifted extern 0x%08x (ABI manifest missing)", target);
    d2r_trap(buf, pc);
}
