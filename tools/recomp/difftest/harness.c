/* harness.c — lifted side of the d2-recomp differential tester.
 *
 * Linked with: one pcodelift.py TU for the function under test (with the
 * difftest step hooks inserted by lifted.py), runtime/src/address_space.c,
 * and runtime/src/cpu.c compiled with
 *     -Dd2r_call_extern=d2r_call_extern__dt_orig
 *     -Dd2r_dispatch=d2r_dispatch__dt_orig
 *     -Dd2r_store=d2r_store__dt_orig
 * so the definitions below take over those three entry points (stub calls
 * and write tracing) without touching the runtime sources.
 *
 * Usage: harness IMAGE.bin STUBS.bin CASES.bin   (results on stdout)
 *
 * Per seed: map the PE image (once, restored after every seed), map + fill
 * the pages the oracle discovered, seed registers/flags, call the lifted
 * entry, then print final GPRs/flags, the stub-call log, every byte that
 * differs from the initial memory state and, in trace mode, the pre-state
 * of every instruction and every store. Traps (runtime or memory), the
 * step budget, SIGSEGV/SIGFPE and a wall-clock alarm all longjmp back to
 * the seed loop and are reported as a STATUS line. See DIFFTEST.md.
 */
#define _POSIX_C_SOURCE 200809L
#include "d2r/cpu.h"

#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DT_PAGE 4096u
#define DT_MAX_SEG 64u
#define DT_ESP_OFF 0x10u
#define DT_EIP_OFF 0x284u
#define DT_FS_OFFSET_OFF 0x110u
#define DT_TEB_BASE 0x7FFDE000u

/* provided by the generated lifted TU */
extern void (*const dt_entry_fn)(d2r_cpu *c);
extern const uint32_t dt_entry_addr;
/* every other lifted C entry of the TU (alt entries of a body other bodies
 * enter mid-way, chain members): indirect transfers run them lifted, as the
 * production dispatcher (g_d2r_targets) would */
extern const uint32_t dt_extra_n;
extern const uint32_t dt_extra_addr[];
extern void (*const dt_extra_fn[])(d2r_cpu *c);

/* the renamed originals from cpu.c */
void d2r_store__dt_orig(d2r_memory *mem, uint32_t addr, uint32_t size,
                        uint64_t v, uint32_t pc);

#define DT_SEG_OFF 0x100u
static const uint16_t k_segs[6] = {0x10, 0x00, 0x10, 0x10, 0x18, 0x00};
static const uint32_t k_flag_off[7] = {0x200, 0x202, 0x204, 0x206,
                                       0x207, 0x20A, 0x20B};

typedef struct {
    uint32_t va, size;
    uint8_t *init; /* pristine bytes */
} dt_seg;

static dt_seg   g_seg[DT_MAX_SEG];
static uint32_t g_nseg;
static uint32_t *g_stub_addr, *g_stub_n, g_nstub;
static uint32_t *g_pin_addr, *g_pin_val, g_npin;
struct callee_contract { uint32_t addr, cleanup, push, value; };
static struct callee_contract *g_contract;
static uint32_t g_ncontract;
static uint32_t *g_pcs, g_npcs;
static uint32_t *g_noret, g_nnoret; /* return addrs of noreturn calls */
static uint32_t g_insn_limit;
static d2r_cpu  g_cpu;

static uint32_t *g_vals, g_nvals, g_k;
static uint64_t g_steps;
static int      g_trace;
static sigjmp_buf g_jb;
static volatile sig_atomic_t g_in_run;
static char     g_status[256];

/* ---- small IO helpers ---------------------------------------------------- */

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) {
        fprintf(stderr, "harness: out of memory\n");
        exit(3);
    }
    return p;
}

static uint32_t rd32(FILE *f) {
    uint8_t b[4];
    if (fread(b, 1, 4, f) != 4) {
        fprintf(stderr, "harness: truncated input\n");
        exit(3);
    }
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 |
           (uint32_t)b[3] << 24;
}

static void rdbuf(FILE *f, void *p, size_t n) {
    if (fread(p, 1, n, f) != n) {
        fprintf(stderr, "harness: truncated input\n");
        exit(3);
    }
}

static FILE *open_magic(const char *path, const char *magic) {
    FILE *f = fopen(path, "rb");
    char m[4];
    if (!f || fread(m, 1, 4, f) != 4 || memcmp(m, magic, 4) != 0) {
        fprintf(stderr, "harness: bad file %s\n", path);
        exit(3);
    }
    return f;
}

/* ---- abort paths ------------------------------------------------------------ */

static void bail(void) {
    if (g_in_run) siglongjmp(g_jb, 1);
    fprintf(stderr, "harness: trap outside run: %s\n", g_status);
    exit(4);
}

static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    snprintf(g_status, sizeof g_status, "trap %08x %s", pc, what);
    bail();
}

static void mem_trap(const d2r_trap_info *ti, void *user) {
    (void)user;
    snprintf(g_status, sizeof g_status, "memtrap %08x %08x %u %s",
             ti->pc, ti->addr, ti->width, ti->is_write ? "w" : "r");
    bail();
}

static void on_signal(int sig) {
    if (!g_in_run) _exit(5);
    snprintf(g_status, sizeof g_status,
             sig == SIGALRM ? "timeout 00000000" : "crash 00000000 sig%d", sig);
    siglongjmp(g_jb, 1);
}

/* ---- hooks called by the lifted code --------------------------------------- */

void dt_step(d2r_cpu *c, uint32_t pc);
void dt_step(d2r_cpu *c, uint32_t pc) {
    if (++g_steps > g_insn_limit) {
        snprintf(g_status, sizeof g_status, "limit %08x", pc);
        bail();
    }
    if (g_trace) {
        printf("T %08x", pc);
        for (uint32_t r = 0; r < 8; r++)
            printf(" %08x", (uint32_t)d2r_reg_get(c, 4u * r, 4u));
        for (uint32_t i = 0; i < 7; i++)
            printf(" %u", (unsigned)d2r_reg_get(c, k_flag_off[i], 1u));
        printf("\n");
    }
}

void d2r_store(d2r_memory *mem, uint32_t addr, uint32_t size, uint64_t v,
               uint32_t pc) {
    if (g_trace && g_in_run)
        printf("W %08x %08x %u %llx\n", pc, addr, size,
               (unsigned long long)(size >= 8 ? v
                                    : v & ((1ull << (8u * size)) - 1u)));
    d2r_store__dt_orig(mem, addr, size, v, pc);
}

static int in_sorted(const uint32_t *v, uint32_t n, uint32_t a) {
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (v[mid] < a) lo = mid + 1;
        else if (v[mid] > a) hi = mid;
        else return 1;
    }
    return 0;
}

static int in_function(uint32_t a) { return in_sorted(g_pcs, g_npcs, a); }

static uint32_t stub_ret_n(uint32_t a) {
    uint32_t lo = 0, hi = g_nstub;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (g_stub_addr[mid] < a) lo = mid + 1;
        else if (g_stub_addr[mid] > a) hi = mid;
        else return g_stub_n[mid];
    }
    return 0;
}

/* Return 1 and set *out to pinned EAX when `a` is pinned; otherwise 0. */
static int pin_val(uint32_t a, uint32_t *out) {
    uint32_t lo = 0, hi = g_npin;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (g_pin_addr[mid] < a) lo = mid + 1;
        else if (g_pin_addr[mid] > a) hi = mid;
        else { *out = g_pin_val[mid]; return 1; }
    }
    return 0;
}

/* Exact int32 -> extended representation, independent of host FP format.
 * Like the lifter, rotate logical registers and maintain private TOP. */
static void contract_push(d2r_cpu *c, uint32_t bits) {
    int64_t value = bits <= INT32_MAX ? (int64_t)bits : (int64_t)bits - 0x100000000LL;
    uint64_t mag = value < 0 ? (uint64_t)-value : (uint64_t)value;
    uint64_t sig = mag;
    unsigned exp = 0;
    for (uint64_t v = mag; v > 1; v >>= 1) exp++;
    if (mag) sig <<= 63u - exp;
    uint16_t se = (uint16_t)((mag ? 16383u + exp : 0u) | (value < 0 ? 0x8000u : 0u));
    for (unsigned i = 7; i > 0; i--)
        memcpy(&c->reg[0x1100u + 16u*i], &c->reg[0x1100u + 16u*(i-1)], 10);
    d2r_le_put(&c->reg[0x1100u], 8, sig);
    d2r_le_put(&c->reg[0x1108u], 2, se);
    uint32_t top = ((uint32_t)d2r_reg_get(c, D2R_REG_X87_TOP, 1) - 1u) & 7u;
    d2r_reg_put(c, D2R_REG_X87_TOP, 1, top);
    /* FPUTagWord is only partially modeled by existing lifted p-code. */
    uint32_t tags = (uint32_t)d2r_reg_get(c, 0x10a4u, 2);
    d2r_reg_put(c, 0x10a4u, 2, (tags & ~(3u << (2u*top))) |
                               ((mag ? 0u : 1u) << (2u*top)));
}

/* the return sentinel the harness pushes at activation entry
 * (state.py RET_SENTINEL): emu.py's on_outside ends the oracle run
 * CLEANLY on any code fetch at this address — a control transfer
 * here (BRANCHIND/CALL to it, e.g. a stack-switched resume) is a
 * clean activation end, never a stub transfer. */
#define DT_RET_SENTINEL 0xFEFE0000u

static void dt_stub(d2r_cpu *c, uint32_t target, uint32_t pc) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, DT_ESP_OFF, 4u);
    uint32_t ret = (uint32_t)d2r_load(c->mem, esp, 4u, pc);
    printf("CALL %08x %08x %08x\n", target, esp, ret);
    if (in_sorted(g_noret, g_nnoret, ret)) {
        /* presumed-noreturn callee (see emu.py): the run ends here, at
         * any recursion depth — it never comes back */
        d2r_reg_put(c, DT_EIP_OFF, 4u, target);
        snprintf(g_status, sizeof g_status, "noreturn %08x", target);
        bail();
    }
    uint32_t n = stub_ret_n(target);
    for (uint32_t i = 0; i < g_ncontract; i++) {
        if (g_contract[i].addr != target) continue;
        n = g_contract[i].cleanup;
        if (g_contract[i].push) contract_push(c, g_contract[i].value);
        break;
    }
    uint32_t pv;
    d2r_reg_put(c, DT_ESP_OFF, 4u, esp + 4u + n);
    if (pin_val(target, &pv)) {
        /* address-keyed stub: EAX = pinned value, ECX = EDX = 0, exactly
         * like emu.py; the pinned call consumes no stub-triple index */
        d2r_reg_put(c, 0x0u, 4u, pv);
        d2r_reg_put(c, 0x4u, 4u, 0);
        d2r_reg_put(c, 0x8u, 4u, 0);
    } else {
        uint32_t *v = &g_vals[3u * (g_k++ % g_nvals)];
        d2r_reg_put(c, 0x0u, 4u, v[0]);
        d2r_reg_put(c, 0x4u, 4u, v[1]);
        d2r_reg_put(c, 0x8u, 4u, v[2]);
    }
    d2r_reg_put(c, DT_EIP_OFF, 4u, ret);
}

void d2r_dispatch(d2r_cpu *c, uint32_t target, uint32_t pc) {
    if (target == DT_RET_SENTINEL) {
        /* control transfer to the return sentinel: clean activation
         * end, exactly like emu.py's on_outside — the body's C must
         * STOP (a bare EIP store would fall through into the next
         * instruction's code, observed looping on d2cmp 0x6fe20070),
         * so longjmp to the seed epilogue with g_status still "ok" */
        d2r_reg_put(c, DT_EIP_OFF, 4u, target);
        bail();
        return;
    }
    if (target == dt_entry_addr) {   /* indirect recursion: run it lifted */
        dt_entry_fn(c);
        return;
    }
    for (uint32_t i = 0; i < dt_extra_n; i++) {
        if (dt_extra_addr[i] == target) {
            dt_extra_fn[i](c);
            return;
        }
    }
    if (in_function(target)) {
        char buf[96];
        snprintf(buf, sizeof buf,
                 "dispatch into own body 0x%08x (BRANCHIND without table)",
                 target);
        d2r_trap(buf, pc);
        return;
    }
    dt_stub(c, target, pc);
}

void d2r_call_extern(d2r_cpu *c, uint32_t target, uint32_t pc) {
    if (target == DT_RET_SENTINEL) {
        /* parity: a CALL to the sentinel is the same clean end
         * (emu.py's on_outside is fetch-address-based) */
        d2r_reg_put(c, DT_EIP_OFF, 4u, target);
        bail();
        return;
    }
    dt_stub(c, target, pc);
}

/* ---- deterministic host-dependent hooks (= state.CPUID / TSC0) ---------- */

static uint64_t g_tsc;

#ifdef DT_HAVE_CPUID
uint32_t d2r_cpuid__dt_orig(d2r_cpu *c, uint32_t leaf, uint32_t pc);
uint32_t d2r_cpuid(d2r_cpu *c, uint32_t leaf, uint32_t pc) {
    /* keep the runtime's block protocol, replace the values:
     * block = {EAX, EBX, EDX, ECX} */
    uint32_t addr = d2r_cpuid__dt_orig(c, leaf, pc);
    uint32_t v[4] = {0, 0, 0, 0};
    if (leaf == 0) {
        v[0] = 1; v[1] = 0x756E6547u; v[2] = 0x49656E69u; v[3] = 0x6C65746Eu;
    } else if (leaf == 1) {
        v[0] = 0x633u; v[2] = (1u << 0) | (1u << 4) | (1u << 8) | (1u << 15);
    }
    uint8_t *p = d2r_mem_host_ptr(c->mem, addr, 16u);
    if (p) memcpy(p, v, sizeof v); /* host LE == guest LE on all targets */
    return addr;
}
#endif

#ifdef DT_HAVE_RDTSC
uint64_t d2r_rdtsc(void) {
    return 0x0000000100000000ull + 0x10000ull * g_tsc++;
}
#endif

/* ---- dirty-byte report ------------------------------------------------------ */

static void report_dirty(uint32_t va, const uint8_t *init, const uint8_t *now,
                         uint32_t n) {
    uint32_t i = 0;
    while (i < n) {
        if (init[i] == now[i]) {
            i++;
            continue;
        }
        uint32_t j = i;
        while (j < n && init[j] != now[j]) j++;
        printf("DIRTY %08x ", va + i);
        for (uint32_t k = i; k < j; k++) printf("%02x", now[k]);
        printf("\n");
        i = j;
    }
}

/* ---- main ------------------------------------------------------------------------ */

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: %s IMAGE.bin STUBS.bin CASES.bin\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, NULL, _IOFBF, 1 << 16);

    d2r_memory *mem = d2r_mem_reserve();
    if (!mem) {
        fprintf(stderr, "harness: no 4 GiB arena\n");
        return 3;
    }
    g_cpu.mem = mem;

    FILE *f = open_magic(argv[1], "D2DI");
    g_nseg = rd32(f);
    if (g_nseg > DT_MAX_SEG) return 3;
    for (uint32_t i = 0; i < g_nseg; i++) {
        g_seg[i].va = rd32(f);
        g_seg[i].size = rd32(f);
        g_seg[i].init = xmalloc(g_seg[i].size);
        rdbuf(f, g_seg[i].init, g_seg[i].size);
        if (d2r_mem_map(mem, g_seg[i].va, g_seg[i].size,
                        D2R_PROT_READ | D2R_PROT_WRITE) != 0) {
            fprintf(stderr, "harness: map seg %08x failed\n", g_seg[i].va);
            return 3;
        }
        memcpy(d2r_mem_host_ptr(mem, g_seg[i].va, g_seg[i].size),
               g_seg[i].init, g_seg[i].size);
    }
    fclose(f);

    f = open_magic(argv[2], "D2DS");
    g_nstub = rd32(f);
    g_stub_addr = xmalloc(4u * g_nstub);
    g_stub_n = xmalloc(4u * g_nstub);
    for (uint32_t i = 0; i < g_nstub; i++) {
        g_stub_addr[i] = rd32(f);
        g_stub_n[i] = rd32(f);
    }
    /* Old D2DS files end here; new files always carry a D2DP trailer,
     * with count 0 when run.py had no --stub. Reject partial trailers. */
    {
        char m[4];
        size_t nm = fread(m, 1, 4, f);
        if (nm == 0 && feof(f)) {
            g_npin = 0;
        } else if (nm != 4 || memcmp(m, "D2DP", 4) != 0) {
            fprintf(stderr, "harness: invalid D2DP trailer\n");
            return 3;
        } else {
            g_npin = rd32(f);
        }
    }
    g_pin_addr = xmalloc(4u * g_npin);
    g_pin_val = xmalloc(4u * g_npin);
    for (uint32_t i = 0; i < g_npin; i++) {
        g_pin_addr[i] = rd32(f);
        g_pin_val[i] = rd32(f);
        if (i && g_pin_addr[i] <= g_pin_addr[i - 1]) {
            fprintf(stderr, "harness: pins must have unique sorted addresses\n");
            return 3;
        }
    }
    {
        char m[4];
        size_t nm = fread(m, 1, 4, f);
        if (nm != 0 || !feof(f)) {
            if (nm != 4 || memcmp(m, "D2DX", 4) != 0) {
                fprintf(stderr, "harness: invalid D2DX trailer\n");
                return 3;
            }
            g_ncontract = rd32(f);
            g_contract = xmalloc((size_t)g_ncontract * sizeof *g_contract);
            for (uint32_t i = 0; i < g_ncontract; i++) {
                struct callee_contract *v = &g_contract[i];
                v->addr = rd32(f); v->cleanup = rd32(f);
                v->push = rd32(f); v->value = rd32(f);
                if (v->cleanup > 65535u || v->push > 1u ||
                    (!v->push && v->value) ||
                    (i && v->addr <= g_contract[i-1].addr)) {
                    fprintf(stderr, "harness: invalid callee contract\n");
                    return 3;
                }
            }
            if (fgetc(f) != EOF) {
                fprintf(stderr, "harness: trailing contract data\n");
                return 3;
            }
        }
    }
    fclose(f);

    f = open_magic(argv[3], "D2DC");
    if (rd32(f) != 2) {
        fprintf(stderr, "harness: case file version != 2\n");
        return 3;
    }
    uint32_t entry = rd32(f);
    if (entry != dt_entry_addr) {
        fprintf(stderr, "harness: case entry %08x != lifted %08x\n", entry,
                dt_entry_addr);
        return 3;
    }
    g_npcs = rd32(f);
    g_pcs = xmalloc(4u * g_npcs);
    for (uint32_t i = 0; i < g_npcs; i++) g_pcs[i] = rd32(f);
    g_nnoret = rd32(f);
    g_noret = xmalloc(4u * g_nnoret);
    for (uint32_t i = 0; i < g_nnoret; i++) g_noret[i] = rd32(f);
    g_insn_limit = rd32(f);
    uint32_t nseeds = rd32(f);

    d2r_cpu_set_trap(cpu_trap, NULL);
    d2r_mem_set_trap(mem, mem_trap, NULL);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGALRM, &sa, NULL);
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);

    uint8_t *page_buf = NULL;
    uint32_t page_cap = 0;
    for (uint32_t s = 0; s < nseeds; s++) {
        uint32_t seed = rd32(f);
        g_trace = (int)rd32(f);
        uint32_t regs[8], flags[7];
        for (int i = 0; i < 8; i++) regs[i] = rd32(f);
        for (int i = 0; i < 7; i++) flags[i] = rd32(f);
        g_nvals = rd32(f);
        g_vals = xmalloc(12u * (g_nvals ? g_nvals : 1));
        for (uint32_t i = 0; i < 3u * g_nvals; i++) g_vals[i] = rd32(f);
        if (!g_nvals) {
            g_nvals = 1;
            g_vals[0] = g_vals[1] = g_vals[2] = 0;
        }
        uint32_t npages = rd32(f);
        if (npages > page_cap) {
            free(page_buf);
            page_cap = npages;
            page_buf = xmalloc((size_t)page_cap * (DT_PAGE + 4u));
        }
        for (uint32_t i = 0; i < npages; i++) {
            uint8_t *p = page_buf + (size_t)i * (DT_PAGE + 4u);
            uint32_t va = rd32(f);
            memcpy(p, &va, 4);
            rdbuf(f, p + 4, DT_PAGE);
            if (d2r_mem_map(mem, va, DT_PAGE,
                            D2R_PROT_READ | D2R_PROT_WRITE) != 0) {
                fprintf(stderr, "harness: map page %08x failed\n", va);
                return 3;
            }
            memcpy(d2r_mem_host_ptr(mem, va, DT_PAGE), p + 4, DT_PAGE);
        }

        memset(g_cpu.reg, 0, sizeof g_cpu.reg);
        for (uint32_t i = 0; i < 8; i++) d2r_reg_put(&g_cpu, 4u * i, 4u, regs[i]);
        for (uint32_t i = 0; i < 7; i++)
            d2r_reg_put(&g_cpu, k_flag_off[i], 1u, flags[i]);
        d2r_reg_put(&g_cpu, DT_FS_OFFSET_OFF, 4u, DT_TEB_BASE);
        for (uint32_t i = 0; i < g_ncontract; i++) {
            if (g_contract[i].push) {
                d2r_reg_put(&g_cpu, 0x10a4u, 2, 0xffffu);
                break;
            }
        }
        /* state.FPUCW / MXCSR: Win32 thread start (= d2r_cpu_init) */
        d2r_reg_put(&g_cpu, 0x10A0u, 2u, 0x027Fu);
        d2r_reg_put(&g_cpu, 0x1094u, 4u, 0x1F80u);
        /* state.EFLAGS_FIXED: packed image under pushfd + IF */
        d2r_reg_put(&g_cpu, 0x280u, 4u, 0x202u);
        d2r_reg_put(&g_cpu, 0x209u, 1u, 1u);
        for (uint32_t i = 0; i < 6; i++) /* ES CS SS DS FS GS = state.SEGS */
            d2r_reg_put(&g_cpu, DT_SEG_OFF + 2u * i, 2u, k_segs[i]);
        d2r_reg_put(&g_cpu, DT_EIP_OFF, 4u, entry);
        g_k = 0;
        g_tsc = 0;
        g_steps = 0;
        strcpy(g_status, "ok 00000000");

        printf("SEED %u\n", seed);
        if (sigsetjmp(g_jb, 1) == 0) {
            g_in_run = 1;
            alarm(10);
            dt_entry_fn(&g_cpu);
        }
        alarm(0);
        g_in_run = 0;

        printf("STATUS %s\n", g_status);
        printf("REGS");
        for (uint32_t r = 0; r < 8; r++)
            printf(" %08x", (uint32_t)d2r_reg_get(&g_cpu, 4u * r, 4u));
        printf(" %08x\n", (uint32_t)d2r_reg_get(&g_cpu, DT_EIP_OFF, 4u));
        printf("FLAGS");
        for (uint32_t i = 0; i < 7; i++)
            printf(" %u", (unsigned)d2r_reg_get(&g_cpu, k_flag_off[i], 1u));
        printf("\nSTEPS %llu\n", (unsigned long long)g_steps);

        for (uint32_t i = 0; i < g_nseg; i++) {
            uint8_t *now = d2r_mem_host_ptr(mem, g_seg[i].va, g_seg[i].size);
            if (memcmp(now, g_seg[i].init, g_seg[i].size) != 0) {
                report_dirty(g_seg[i].va, g_seg[i].init, now, g_seg[i].size);
                memcpy(now, g_seg[i].init, g_seg[i].size);
            }
        }
        for (uint32_t i = 0; i < npages; i++) {
            uint8_t *p = page_buf + (size_t)i * (DT_PAGE + 4u);
            uint32_t va;
            memcpy(&va, p, 4);
            report_dirty(va, p + 4, d2r_mem_host_ptr(mem, va, DT_PAGE),
                         DT_PAGE);
            d2r_mem_unmap(mem, va, DT_PAGE);
        }
        printf("END\n");
        fflush(stdout);
        free(g_vals);
        g_vals = NULL;
    }
    fclose(f);
    free(page_buf);
    d2r_mem_destroy(mem);
    return 0;
}
