/* acceptance_harness.c — private adapter-lane acceptance harness.
 *
 * Driven by tools/recomp/test_adapter_contracts.py; never part of `make
 * runtime`. Links the REAL dispatcher (dispatch.c, cpu.c, address_space.c,
 * pe_image.c, winshim.c) plus whatever adapter sources define the
 * d2r_register_<lane>() functions, with
 *     -Wl,--wrap=d2r_register_shim -Wl,--wrap=d2r_register_shim_ordinal
 * so every call an adapter makes is recorded before it is forwarded.
 *
 * Modes (argv[1]; argv[2] is the work directory written by the Python side):
 *   record      call every present lane twice (fresh registry each pass) and
 *               print the registrations that actually happened.
 *   probe       replace each shim body by a side-effect-free probe, load the
 *               synthetic PE, install the catalogue contracts and drive every
 *               registered import through the real dispatcher with canary
 *               stack arguments; then repeat cold from 4 native threads.
 *   outcases    forward the real shim bodies and run guest-pointer layout
 *               cases (guard pages / canaries around every guest buffer).
 *   inventory   print what each lane DECLARES it registers (inventory.c).
 *   isolation   adapter-independent mock: a callback-calling import driven
 *               from several native threads, nested, through the dispatcher.
 *
 * Output: tab separated lines on stdout. Nothing here claims success; the
 * Python side decides. C11, -Wall -Wextra clean, d2r_ prefix not used for
 * harness-private symbols (acc_).
 */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"

#include "lanes.h" /* generated: lane declarations, run_<lane>(), ACC_LANE_ROWS */

/* generated inventory.c (declared tables); absent when no lane exposes one */
extern void acc_inventory(void) __attribute__((weak));
/* optional setup hooks, present only when the adapter build links them */
extern void d2r_user32_set_memory(d2r_memory *mem) __attribute__((weak));

/* ---- registration capture -------------------------------------------------- */

#define MAX_RECS 4096u
typedef struct acc_rec {
    char        lane[32];
    char        dll[48];
    char        name[80];     /* "" for ordinal registrations */
    uint32_t    ordinal;
    int         by_ordinal;
    d2r_shim_fn fn;
    uint32_t    nargs;
    int         conv;
    int         late;
    int         rc;
    int         pass;
} acc_rec;

static acc_rec          g_recs[MAX_RECS];
static unsigned         g_nrecs;
static const char      *g_lane = "";
static int              g_pass;
static int              g_probe_mode;
static int              g_frozen;
static pthread_t        g_main_thread;
static pthread_mutex_t  g_rec_mu = PTHREAD_MUTEX_INITIALIZER;

extern const d2r_shim_fn g_acc_probes[];
extern const unsigned    g_acc_probe_count;

int __real_d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                             uint32_t nargs, d2r_conv conv);
int __real_d2r_register_shim_ordinal(const char *dll, uint32_t ordinal,
                                     d2r_shim_fn fn, uint32_t nargs,
                                     d2r_conv conv);
int __real_d2r_register_shim_ex(const char *dll, const char *name,
                                d2r_shim_fn fn, uint32_t nargs, d2r_conv conv,
                                const char *lane, const char *reason,
                                d2r_shim_level level);
int __real_d2r_register_shim_ordinal_ex(const char *dll, uint32_t ordinal,
                                        d2r_shim_fn fn, uint32_t nargs,
                                        d2r_conv conv, const char *lane,
                                        const char *reason,
                                        d2r_shim_level level);

static int acc_register(int by_ordinal, int is_ex, const char *dll,
                        const char *name, uint32_t ordinal, d2r_shim_fn fn,
                        uint32_t nargs, d2r_conv conv, const char *lane,
                        const char *reason, d2r_shim_level level) {
    pthread_mutex_lock(&g_rec_mu);
    unsigned idx = g_nrecs;
    acc_rec *r = idx < MAX_RECS ? &g_recs[g_nrecs++] : NULL;
    int late = g_frozen || !pthread_equal(pthread_self(), g_main_thread);
    d2r_shim_fn use = fn;
    if (!r) { fprintf(stderr, "registration capture overflow\n"); exit(3); }
    if (r) {
        memset(r, 0, sizeof *r);
        snprintf(r->lane, sizeof r->lane, "%s", g_lane);
        snprintf(r->dll, sizeof r->dll, "%s", dll ? dll : "(null)");
        if (name) snprintf(r->name, sizeof r->name, "%s", name);
        r->ordinal = ordinal;
        r->by_ordinal = by_ordinal;
        r->fn = fn;
        r->nargs = nargs;
        r->conv = (int)conv;
        r->late = late;
        r->pass = g_pass;
        if (g_probe_mode && !late && idx < g_acc_probe_count)
            use = g_acc_probes[idx];
    }
    pthread_mutex_unlock(&g_rec_mu);
    int rc;
    if (is_ex) {
        rc = by_ordinal
            ? __real_d2r_register_shim_ordinal_ex(dll, ordinal, use, nargs,
                                                  conv, lane, reason, level)
            : __real_d2r_register_shim_ex(dll, name, use, nargs, conv, lane,
                                          reason, level);
    } else {
        rc = by_ordinal
            ? __real_d2r_register_shim_ordinal(dll, ordinal, use, nargs, conv)
            : __real_d2r_register_shim(dll, name, use, nargs, conv);
    }
    if (r) r->rc = rc;
    return rc;
}

int __wrap_d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                             uint32_t nargs, d2r_conv conv) {
    return acc_register(0, 0, dll, name, 0, fn, nargs, conv, NULL, NULL,
                        D2R_SHIM_FULL);
}
int __wrap_d2r_register_shim_ordinal(const char *dll, uint32_t ordinal,
                                     d2r_shim_fn fn, uint32_t nargs,
                                     d2r_conv conv) {
    return acc_register(1, 0, dll, NULL, ordinal, fn, nargs, conv, NULL, NULL,
                        D2R_SHIM_FULL);
}
int __wrap_d2r_register_shim_ex(const char *dll, const char *name,
                                d2r_shim_fn fn, uint32_t nargs, d2r_conv conv,
                                const char *lane, const char *reason,
                                d2r_shim_level level) {
    return acc_register(0, 1, dll, name, 0, fn, nargs, conv, lane, reason,
                        level);
}
int __wrap_d2r_register_shim_ordinal_ex(const char *dll, uint32_t ordinal,
                                        d2r_shim_fn fn, uint32_t nargs,
                                        d2r_conv conv, const char *lane,
                                        const char *reason,
                                        d2r_shim_level level) {
    return acc_register(1, 1, dll, NULL, ordinal, fn, nargs, conv, lane, reason,
                        level);
}

/* ---- trap capture ------------------------------------------------------------ */

static _Thread_local int  t_traps;
static _Thread_local char t_trapmsg[512];

static void trap_hook(const char *what, uint32_t pc, void *user) {
    (void)user;
    t_traps++;
    if (!t_trapmsg[0])
        snprintf(t_trapmsg, sizeof t_trapmsg, "%s (pc 0x%08x)", what, pc);
}
static void mem_trap_hook(const d2r_trap_info *i, void *user) {
    (void)user;
    t_traps++;
    if (!t_trapmsg[0])
        snprintf(t_trapmsg, sizeof t_trapmsg, "memory %s: %s at 0x%08x (pc 0x%08x)",
                 i->is_write ? "write" : "read", i->what, i->addr, i->pc);
}

/* ---- lanes ---------------------------------------------------------------------- */

typedef struct lane_def { const char *name; int (*run)(void); } lane_def;
/* lanes.h (generated) defines the run_<lane>() wrappers and ACC_LANE_ROWS */
static const lane_def g_lanes[] = {ACC_LANE_ROWS {NULL, NULL}};

static int count_threads(void) {
    DIR *d = opendir("/proc/self/task");
    int n = 0;
    if (!d) return -1;
    for (struct dirent *e; (e = readdir(d));)
        if (e->d_name[0] != '.') n++;
    closedir(d);
    return n;
}

static void run_lanes(int pass) {
    g_pass = pass;
    const char *only = getenv("ACC_ONLY_LANE"); /* run one lane's bodies in isolation */
    for (const lane_def *l = g_lanes; l->name; l++) {
        if (only && strcmp(only, l->name) != 0) continue;
        unsigned before = g_nrecs;
        int threads0 = count_threads();
        g_lane = l->name;
        int rc = l->run();
        g_lane = "";
        printf("LANE\t%d\t%s\t%d\t%u\t%d\t%d\n", pass, l->name, rc,
               g_nrecs - before, threads0, count_threads());
    }
}

static void print_regs(void) {
    for (unsigned i = 0; i < g_nrecs; i++) {
        const acc_rec *r = &g_recs[i];
        printf("REG\t%d\t%s\t%s\t%s\t%u\t%u\t%d\t%u\t%d\t%d\t%p\n", r->pass,
               r->lane, r->dll, r->by_ordinal ? "" : r->name, r->ordinal,
               r->by_ordinal, r->conv, r->nargs, r->late, r->rc,
               (void *)(uintptr_t)r->fn);
    }
}

/* ---- contracts (catalogue rows written by the Python side) ------------------- */

static d2r_import_contract *g_ct;
static uint32_t             g_nct;

static void load_contracts(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[512];
    uint32_t cap = 0;
    while (fgets(line, sizeof line, f)) {
        char *tok[5] = {0};
        int n = 0;
        char *p = line;
        for (; n < 5; n++) {
            tok[n] = p;
            char *tab = strchr(p, '\t');
            if (!tab) break;
            *tab = 0;
            p = tab + 1;
        }
        if (n < 4) continue;
        tok[4][strcspn(tok[4], "\r\n")] = 0;
        if (g_nct == cap) {
            cap = cap ? cap * 2 : 512;
            g_ct = realloc(g_ct, cap * sizeof *g_ct);
            if (!g_ct) exit(3);
        }
        d2r_import_contract *k = &g_ct[g_nct++];
        k->dll = strdup(tok[0]);
        k->name = tok[1][0] ? strdup(tok[1]) : NULL;
        k->ordinal = (uint16_t)atoi(tok[2]);
        k->conv = tok[3][0] == 's' ? D2R_CONTRACT_STDCALL
                : tok[3][0] == 'c' ? D2R_CONTRACT_CDECL : D2R_CONTRACT_UNKNOWN;
        k->stack_bytes = (int16_t)atoi(tok[4]);
    }
    fclose(f);
}

static const d2r_import_contract *find_ct(const d2r_pe_thunk *t) {
    for (uint32_t i = 0; i < g_nct; i++) {
        const d2r_import_contract *k = &g_ct[i];
        if (strcasecmp(k->dll, t->dll) != 0) continue;
        if (t->by_ordinal ? (!k->name && k->ordinal == t->ordinal)
                          : (k->name && strcmp(k->name, t->name) == 0))
            return k;
    }
    return NULL;
}

/* expected callee pop for a correct x86 callee, -1 when the contract cannot
 * say (no contract / unknown convention) */
static int expected_pop(const d2r_pe_thunk *t) {
    const d2r_import_contract *k = find_ct(t);
    if (!k || k->conv == D2R_CONTRACT_UNKNOWN) return -1;
    if (k->conv == D2R_CONTRACT_CDECL) return 0;
    return k->stack_bytes;
}

/* ---- guest stack helpers (same shape the lifter emits) -------------------- */

#define CALL_PC 0x00401234u
#define RET_ADDR 0x00402468u

static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push32(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store32(c->mem, esp, v, 0);
}

typedef struct call_result {
    uint32_t eax, esp_before, esp_after, eip_after;
    int      traps;
    char     trap[512];
} call_result;

static void invoke(d2r_cpu *c, uint32_t thunk, const uint32_t *args,
                   uint32_t n, call_result *r) {
    uint32_t esp0 = esp_of(c);
    for (uint32_t k = n; k-- > 0;) push32(c, args[k]);
    push32(c, RET_ADDR);
    r->esp_before = esp_of(c);
    int t0 = t_traps;
    t_trapmsg[0] = 0;
    d2r_dispatch(c, thunk, CALL_PC);
    r->eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
    r->esp_after = esp_of(c);
    r->eip_after = (uint32_t)d2r_reg_get(c, D2R_REG_EIP, 4);
    r->traps = t_traps - t0;
    snprintf(r->trap, sizeof r->trap, "%s", t_trapmsg);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp0);
}

/* ---- probes -------------------------------------------------------------------- */

typedef struct probe_seen {
    int      idx;
    int      cpu_ok;
    uint32_t args[D2R_SHIM_MAX_ARGS];
    uint32_t extra;
} probe_seen;
static _Thread_local probe_seen t_seen;
static _Atomic unsigned g_probe_hits[MAX_RECS];

uint32_t acc_probe_hit(unsigned idx, d2r_cpu *c, const uint32_t *a);
uint32_t acc_probe_hit(unsigned idx, d2r_cpu *c, const uint32_t *a) {
    const acc_rec *r = &g_recs[idx];
    atomic_fetch_add(&g_probe_hits[idx], 1u);
    t_seen.idx = (int)idx;
    t_seen.cpu_ok = d2r_current_cpu() == c;
    for (uint32_t i = 0; i < r->nargs && i < D2R_SHIM_MAX_ARGS; i++)
        t_seen.args[i] = a[i];
    t_seen.extra = d2r_shim_arg(c, r->nargs + 1u);
    return 0xC0DE0000u + idx;
}

static uint32_t canary(uint32_t seed, uint32_t k) {
    return (seed * 0x9E3779B1u) ^ ((k + 1u) * 0x01010101u) ^ 0x5A5A0000u;
}

/* 0 ok, 1 dispatcher trap, 2 mismatch (why filled) */
static int probe_call(d2r_cpu *c, const d2r_pe_thunk *t, unsigned ri,
                      uint32_t seed, char *why, size_t wn) {
    const acc_rec *r = &g_recs[ri];
    int pop = expected_pop(t);
    uint32_t pushed = r->nargs;
    if (pop > 0 && (uint32_t)pop / 4u > pushed) pushed = (uint32_t)pop / 4u;
    pushed += 2u; /* two extra caller dwords: vararg / over-read canaries */
    uint32_t args[D2R_SHIM_MAX_ARGS + 4];
    if (pushed > D2R_SHIM_MAX_ARGS + 4u) pushed = D2R_SHIM_MAX_ARGS + 4u;
    for (uint32_t k = 0; k < pushed; k++) args[k] = canary(seed, k);
    t_seen.idx = -1;
    call_result cr;
    invoke(c, t->thunk_addr, args, pushed, &cr);
    if (cr.traps) {
        snprintf(why, wn, "%s", cr.trap);
        return 1;
    }
    if (t_seen.idx != (int)ri) {
        snprintf(why, wn, "dispatcher ran probe %d, expected %u (replaced binding)",
                 t_seen.idx, ri);
        return 2;
    }
    if (!t_seen.cpu_ok) {
        snprintf(why, wn, "d2r_current_cpu() was not the calling cpu");
        return 2;
    }
    for (uint32_t k = 0; k < r->nargs; k++)
        if (t_seen.args[k] != args[k]) {
            snprintf(why, wn, "arg %u: shim saw 0x%08x, guest pushed 0x%08x", k,
                     t_seen.args[k], args[k]);
            return 2;
        }
    if (t_seen.extra != args[r->nargs + 1u]) {
        snprintf(why, wn, "d2r_shim_arg(%u) saw 0x%08x, guest pushed 0x%08x",
                 r->nargs + 1u, t_seen.extra, args[r->nargs + 1u]);
        return 2;
    }
    if (cr.eax != 0xC0DE0000u + ri) {
        snprintf(why, wn, "EAX 0x%08x, shim returned 0x%08x", cr.eax, 0xC0DE0000u + ri);
        return 2;
    }
    if (cr.eip_after != RET_ADDR) {
        snprintf(why, wn, "EIP after return 0x%08x, expected 0x%08x", cr.eip_after, RET_ADDR);
        return 2;
    }
    uint32_t want = cr.esp_before + 4u + (uint32_t)pop;
    if (cr.esp_after != want) {
        snprintf(why, wn, "ESP after return %+d bytes from entry, a correct %s callee "
                 "gives %+d", (int)(cr.esp_after - cr.esp_before),
                 pop ? "stdcall" : "cdecl", (int)(4 + pop));
        return 2;
    }
    return 0;
}

/* ---- common world ----------------------------------------------------------------- */

static d2r_memory *g_mem;
static d2r_pe_image *g_img;

static void *slurp(const char *path, uint32_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n <= 0 || (uint64_t)n > UINT32_MAX || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f);
    *len = (uint32_t)n;
    return b;
}

static int world_init(const char *dir, const char *pe_name, d2r_cpu *c) {
    d2r_cpu_set_trap(trap_hook, NULL);
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve();
    if (!g_mem) return -1;
    d2r_mem_set_trap(g_mem, mem_trap_hook, NULL);
    d2r_dispatch_init(g_mem, NULL, 0);
    if (d2r_user32_set_memory) d2r_user32_set_memory(g_mem);
    if (pe_name) {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, pe_name);
        uint32_t len = 0;
        void *buf = slurp(path, &len);
        if (!buf) { fprintf(stderr, "cannot read %s\n", path); return -1; }
        int rc = d2r_pe_load(g_mem, buf, len, 0, &g_img);
        free(buf);
        if (rc != 0) {
            fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
            return -1;
        }
        if (d2r_dispatch_add_image(g_img) != 0) return -1;
    }
    if (c && d2r_thread_setup_main(c, g_mem) != 0) return -1;
    return 0;
}

static int rec_for(const d2r_pe_thunk *t) {
    int found = -1;
    for (unsigned i = 0; i < g_nrecs; i++) {
        const acc_rec *r = &g_recs[i];
        if (r->rc != 0 || r->late || strcasecmp(r->dll, t->dll) != 0) continue;
        if (t->by_ordinal ? (r->by_ordinal && r->ordinal == t->ordinal)
                          : (!r->by_ordinal && strcmp(r->name, t->name) == 0))
            found = (int)i;
    }
    return found;
}

static void ident(const d2r_pe_thunk *t, char *b, size_t n) {
    if (t->by_ordinal) snprintf(b, n, "#%u", (unsigned)t->ordinal);
    else snprintf(b, n, "%s", t->name);
}

/* ---- probe + concurrent mode ------------------------------------------------------- */

typedef struct okpair { uint32_t thunk; unsigned ri; const d2r_pe_thunk *t; } okpair;
static okpair   g_ok[MAX_RECS];
static unsigned g_nok;

typedef struct cworker {
    int      tid;
    unsigned calls;
    int      fails;
    char     why[512];
} cworker;

static void *cworker_main(void *arg) {
    cworker *w = arg;
    d2r_cpu c;
    uint32_t base = 0x10000000u + (uint32_t)w->tid * 0x100000u;
    d2r_cpu_init(&c, g_mem);
    d2r_reg_put(&c, D2R_REG_ESP, 4, base + 0xF000u);
    for (unsigned rep = 0; rep < 25; rep++)
        for (unsigned i = 0; i < g_nok; i++) {
            unsigned j = (i + (unsigned)w->tid * 7u) % g_nok; /* decorrelate */
            char why[256];
            int rc = probe_call(&c, g_ok[j].t, g_ok[j].ri,
                                (uint32_t)(w->tid + 1) * 0x10000u + rep, why, sizeof why);
            w->calls++;
            if (rc && !w->fails++)
                snprintf(w->why, sizeof w->why, "%s!%s: %s", g_ok[j].t->dll,
                         g_ok[j].t->name, why);
        }
    return NULL;
}

static int mode_probe(const char *dir) {
    d2r_cpu c;
    char path[1024];
    snprintf(path, sizeof path, "%s/contracts.tsv", dir);
    load_contracts(path);
    g_probe_mode = 1;
    g_main_thread = pthread_self();
    if (world_init(dir, "synthetic.exe", &c) != 0) return 3;
    g_pass = 0;
    run_lanes(0);
    g_frozen = 1;
    d2r_dispatch_set_contracts(g_ct, g_nct);
    uint32_t n = d2r_pe_thunk_count(g_img);
    for (uint32_t i = 0; i < n; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_at(g_img, i);
        char id[96];
        ident(t, id, sizeof id);
        int ri = rec_for(t);
        if (ri < 0) {
            printf("PROBE\tNOREG\t%s\t%s\t\n", t->dll, id);
            continue;
        }
        char why[512] = "";
        int rc = probe_call(&c, t, (unsigned)ri, 0x100u + i, why, sizeof why);
        printf("PROBE\t%s\t%s\t%s\t%s\n", rc == 0 ? "OK" : rc == 1 ? "TRAP" : "FAIL",
               t->dll, id, why);
        if (rc == 0 && g_nok < MAX_RECS)
            g_ok[g_nok++] = (okpair){t->thunk_addr, (unsigned)ri, t};
    }
    /* cold concurrent pass: re-installing the contracts resets the bindings */
    d2r_dispatch_set_contracts(g_ct, g_nct);
    enum { NT = 4 };
    pthread_t th[NT];
    cworker w[NT];
    memset(w, 0, sizeof w);
    for (int i = 0; i < NT; i++) {
        w[i].tid = i + 1;
        uint32_t base = 0x10000000u + (uint32_t)w[i].tid * 0x100000u;
        /* Region mutations require external serialization. Prepare every
         * stack before any worker queries or accesses the arena. */
        if (d2r_mem_map(g_mem, base, 0x10000u, D2R_PROT_READ | D2R_PROT_WRITE) != 0)
            return 3;
    }
    for (int i = 0; i < NT; i++) {
        if (pthread_create(&th[i], NULL, cworker_main, &w[i]) != 0) {
            for (int j = 0; j < i; j++) pthread_join(th[j], NULL);
            return 3;
        }
    }
    unsigned calls = 0;
    int fails = 0;
    const char *first = "";
    for (int i = 0; i < NT; i++) {
        pthread_join(th[i], NULL);
        calls += w[i].calls;
        fails += w[i].fails;
        if (w[i].fails && !first[0]) first = w[i].why;
    }
    printf("CONCURRENT\t%s\t%d\t%u\t%d\t%s\n", fails ? "FAIL" : "OK", NT, calls,
           fails, first);
    /* a probe must never have been hit by anything but its own import */
    return 0;
}

/* ---- out-case mode ------------------------------------------------------------------ */

typedef struct case_arg {
    int      kind; /* 0 imm, 1 out, 2 cstr, 3 bytes */
    uint32_t imm, size;
    uint8_t  data[512];
    uint32_t addr;
} case_arg;
typedef struct case_chk {
    uint32_t arg, off, len;
    char     kind[200];
} case_chk;
typedef struct case_pre { uint32_t arg, off, len; uint8_t data[64]; } case_pre;
typedef struct acc_case {
    char     id[64], dll[48], name[80];
    int      by_ord;
    uint32_t ord;
    case_arg args[16];
    unsigned nargs;
    case_chk chk[32];
    unsigned nchk;
    case_pre pre[8];
    unsigned npre;
    char     ret[96];
} acc_case;

static int hexv(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
         : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}
static uint32_t hexbytes(const char *s, uint8_t *out, uint32_t cap) {
    uint32_t n = 0;
    while (hexv(s[0]) >= 0 && hexv(s[1]) >= 0 && n < cap) {
        out[n++] = (uint8_t)(hexv(s[0]) * 16 + hexv(s[1]));
        s += 2;
    }
    return n;
}

static int u_in(uint64_t v, const char *spec) { /* "lo:hi" decimal */
    unsigned long long lo = strtoull(spec, NULL, 0);
    const char *colon = strchr(spec, ':');
    unsigned long long hi = colon ? strtoull(colon + 1, NULL, 0) : lo;
    return v >= lo && v <= hi;
}

static int eval_ret(const char *spec, uint32_t ret, char *why, size_t n) {
    if (!strcmp(spec, "any")) return 1;
    if (!strcmp(spec, "nz")) { if (ret) return 1; }
    else if (!strcmp(spec, "z")) { if (!ret) return 1; }
    else if (!strncmp(spec, "in:", 3)) { if (u_in(ret, spec + 3)) return 1; }
    else {
        snprintf(why, n, "unknown ret spec '%s'", spec);
        return 0;
    }
    snprintf(why, n, "return value 0x%x fails '%s'", ret, spec);
    return 0;
}

static int eval_chk(const case_chk *k, const uint8_t *buf, uint32_t size,
                    uint8_t fill, uint32_t ret, char *why, size_t n) {
    if (k->off > size || k->len > size - k->off) {
        snprintf(why, n, "check range %u+%u outside %u-byte buffer", k->off, k->len, size);
        return 0;
    }
    const uint8_t *p = buf + k->off;
    const char *s = k->kind;
    if (!strcmp(s, "written")) {
        for (uint32_t i = 0; i < k->len; i++) if (p[i] != fill) return 1;
        snprintf(why, n, "bytes %u..%u were never written", k->off, k->off + k->len - 1);
        return 0;
    }
    if (!strcmp(s, "z")) {
        for (uint32_t i = 0; i < k->len; i++)
            if (p[i]) { snprintf(why, n, "byte %u is 0x%02x, expected zero", k->off + i, p[i]); return 0; }
        return 1;
    }
    if (!strncmp(s, "eq:", 3)) {
        uint8_t want[128];
        uint32_t wn = hexbytes(s + 3, want, sizeof want);
        if (wn != k->len || memcmp(p, want, wn)) {
            snprintf(why, n, "bytes at +%u differ from expected %s", k->off, s + 3);
            return 0;
        }
        return 1;
    }
    if (!strncmp(s, "u16in:", 6) || !strncmp(s, "u32in:", 6)) {
        uint32_t w = s[1] == '1' ? 2u : 4u;
        if (k->len != w) { snprintf(why, n, "check width mismatch"); return 0; }
        uint32_t v = p[0] | (uint32_t)p[1] << 8;
        if (w == 4) v |= (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
        if (!u_in(v, s + 6)) {
            snprintf(why, n, "field at +%u is 0x%x, expected within %s", k->off, v, s + 6);
            return 0;
        }
        return 1;
    }
    if (!strncmp(s, "cstr:", 5)) {
        size_t l = strlen(s + 5);
        if (k->len != l + 1 || memcmp(p, s + 5, l) || p[l]) {
            snprintf(why, n, "string at +%u is not \"%s\" NUL-terminated", k->off, s + 5);
            return 0;
        }
        return 1;
    }
    if (!strcmp(s, "cstrlen_ret")) {
        size_t l = 0;
        while (l < k->len && p[l]) l++;
        if (l == k->len || l != ret || !l) {
            snprintf(why, n, "string length %zu (terminated=%d) vs return %u", l, l < k->len, ret);
            return 0;
        }
        return 1;
    }
    snprintf(why, n, "unknown check '%s'", s);
    return 0;
}

static int parse_cases(const char *path, acc_case **out, unsigned *count) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[2048];
    unsigned cap = 0, n = 0;
    acc_case *cs = NULL, *cur = NULL;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *tok[8] = {0};
        int nt = 0;
        for (char *p = line; nt < 8;) {
            tok[nt++] = p;
            char *tab = strchr(p, '\t');
            if (!tab) break;
            *tab = 0;
            p = tab + 1;
        }
        if (!strcmp(tok[0], "CASE") && nt >= 4) {
            if (n == cap) {
                cap = cap ? cap * 2 : 64;
                cs = realloc(cs, cap * sizeof *cs);
                if (!cs) exit(3);
            }
            cur = &cs[n++];
            memset(cur, 0, sizeof *cur);
            snprintf(cur->id, sizeof cur->id, "%s", tok[1]);
            snprintf(cur->dll, sizeof cur->dll, "%s", tok[2]);
            if (tok[3][0] == '#') { cur->by_ord = 1; cur->ord = (uint32_t)atoi(tok[3] + 1); }
            else snprintf(cur->name, sizeof cur->name, "%s", tok[3]);
            snprintf(cur->ret, sizeof cur->ret, "any");
        } else if (cur && !strcmp(tok[0], "ARG") && nt >= 3 && cur->nargs < 16) {
            case_arg *a = &cur->args[cur->nargs++];
            if (!strcmp(tok[1], "imm")) { a->kind = 0; a->imm = (uint32_t)strtoull(tok[2], NULL, 0); }
            else if (!strcmp(tok[1], "out")) { a->kind = 1; a->size = (uint32_t)atoi(tok[2]); }
            else if (!strcmp(tok[1], "cstr")) {
                a->kind = 2;
                a->size = (uint32_t)strlen(tok[2]) + 1u;
                if (a->size > sizeof a->data) a->size = sizeof a->data;
                memcpy(a->data, tok[2], a->size - 1u);
            } else { a->kind = 3; a->size = hexbytes(tok[2], a->data, sizeof a->data); }
        } else if (cur && !strcmp(tok[0], "PRE") && nt >= 4 && cur->npre < 8) {
            case_pre *p = &cur->pre[cur->npre++];
            p->arg = (uint32_t)atoi(tok[1]);
            p->off = (uint32_t)atoi(tok[2]);
            p->len = hexbytes(tok[3], p->data, sizeof p->data);
        } else if (cur && !strcmp(tok[0], "CHK") && nt >= 5 && cur->nchk < 32) {
            case_chk *k = &cur->chk[cur->nchk++];
            k->arg = (uint32_t)atoi(tok[1]);
            k->off = (uint32_t)atoi(tok[2]);
            k->len = (uint32_t)atoi(tok[3]);
            snprintf(k->kind, sizeof k->kind, "%s", tok[4]);
        } else if (cur && !strcmp(tok[0], "RET") && nt >= 2) {
            snprintf(cur->ret, sizeof cur->ret, "%s", tok[1]);
        }
    }
    fclose(f);
    *out = cs;
    *count = n;
    return 0;
}

/* Guard layout per buffer: 0 = buffer ends exactly at the end of the mapped
 * pages (next page unmapped: overruns trap); 1 = buffer starts at the first
 * mapped byte (previous page unmapped: underruns trap). Mapped slack bytes
 * hold 0xCC canaries and must survive. */
static int run_case(d2r_cpu *c, const acc_case *cs, const d2r_pe_thunk *thunk,
                    int layout, char *why, size_t wn) {
    uint8_t fill = layout ? 0x11 : 0xEE;
    struct { uint32_t map_lo, map_hi, buf_lo; } win[16];
    for (unsigned k = 0; k < cs->nargs; k++) {
        const case_arg *a = &cs->args[k];
        if (a->kind == 0) continue;
        uint32_t base = 0x40000000u + k * 0x10000u;
        uint32_t lo = layout ? base + 0x1000u : base;
        uint32_t hi = layout ? base + 0x3000u : base + 0x2000u;
        if (d2r_mem_map(g_mem, lo, hi - lo, D2R_PROT_READ | D2R_PROT_WRITE) != 0) {
            snprintf(why, wn, "harness cannot map guard window");
            return 1;
        }
        uint32_t buf = layout ? base + 0x1000u : base + 0x2000u - a->size;
        win[k].map_lo = lo; win[k].map_hi = hi; win[k].buf_lo = buf;
        uint8_t *host = d2r_mem_host_ptr(g_mem, lo, hi - lo);
        memset(host, 0xCC, hi - lo);
        if (a->kind == 1) memset(host + (buf - lo), fill, a->size);
        else memcpy(host + (buf - lo), a->data, a->size);
    }
    for (unsigned p = 0; p < cs->npre; p++) {
        const case_pre *pr = &cs->pre[p];
        const case_arg *a = &cs->args[pr->arg];
        uint8_t *host = d2r_mem_host_ptr(g_mem, win[pr->arg].buf_lo, a->size);
        if (host && pr->off + pr->len <= a->size) memcpy(host + pr->off, pr->data, pr->len);
    }
    uint32_t vals[16];
    for (unsigned k = 0; k < cs->nargs; k++)
        vals[k] = cs->args[k].kind == 0 ? cs->args[k].imm : win[k].buf_lo;
    int pop = expected_pop(thunk);
    call_result cr;
    invoke(c, thunk->thunk_addr, vals, cs->nargs, &cr);
    int bad = 0;
    if (cr.traps) {
        snprintf(why, wn, "%s", cr.trap);
        bad = 1;
    } else if (cr.eip_after != RET_ADDR) {
        snprintf(why, wn, "EIP after return 0x%08x", cr.eip_after);
        bad = 1;
    } else if (pop >= 0 && cr.esp_after != cr.esp_before + 4u + (uint32_t)pop) {
        snprintf(why, wn, "ESP not popped like a correct callee (%+d)",
                 (int)(cr.esp_after - cr.esp_before));
        bad = 1;
    } else if (!eval_ret(cs->ret, cr.eax, why, wn)) {
        bad = 1;
    }
    for (unsigned k = 0; k < cs->nargs && !bad; k++) {
        const case_arg *a = &cs->args[k];
        if (a->kind == 0) continue;
        const uint8_t *host = d2r_mem_host_ptr(g_mem, win[k].map_lo,
                                               win[k].map_hi - win[k].map_lo);
        uint32_t boff = win[k].buf_lo - win[k].map_lo;
        for (uint32_t i = 0; i < win[k].map_hi - win[k].map_lo && !bad; i++) {
            if (i >= boff && i < boff + a->size) continue;
            if (host[i] != 0xCC) {
                snprintf(why, wn, "arg %u: wrote outside its %u-byte buffer "
                         "(%s by %u byte(s))", k, a->size,
                         i < boff ? "underrun" : "overrun",
                         i < boff ? boff - i : i - (boff + a->size) + 1u);
                bad = 1;
            }
        }
        if (a->kind != 1 && !bad && memcmp(host + boff, a->data, a->size)) {
            snprintf(why, wn, "arg %u: input buffer was modified", k);
            bad = 1;
        }
        for (unsigned q = 0; q < cs->nchk && !bad; q++)
            if (cs->chk[q].arg == k &&
                !eval_chk(&cs->chk[q], host + boff, a->size, fill, cr.eax, why, wn))
                bad = 1;
    }
    for (unsigned k = 0; k < cs->nargs; k++)
        if (cs->args[k].kind != 0)
            d2r_mem_unmap(g_mem, win[k].map_lo, win[k].map_hi - win[k].map_lo);
    return bad;
}

static int mode_outcases(const char *dir) {
    d2r_cpu c;
    char path[1024];
    snprintf(path, sizeof path, "%s/contracts.tsv", dir);
    load_contracts(path);
    g_main_thread = pthread_self();
    if (world_init(dir, "synthetic.exe", &c) != 0) return 3;
    run_lanes(0);
    g_frozen = 1;
    d2r_dispatch_set_contracts(g_ct, g_nct);
    snprintf(path, sizeof path, "%s/out_cases.txt", dir);
    acc_case *cases = NULL;
    unsigned ncases = 0;
    if (parse_cases(path, &cases, &ncases) != 0) { fprintf(stderr, "no out_cases.txt\n"); return 3; }
    for (unsigned i = 0; i < ncases; i++) {
        const acc_case *cs = &cases[i];
        const d2r_pe_thunk *t = NULL;
        for (uint32_t j = 0; j < d2r_pe_thunk_count(g_img) && !t; j++) {
            const d2r_pe_thunk *x = d2r_pe_thunk_at(g_img, j);
            if (strcasecmp(x->dll, cs->dll) == 0 &&
                (cs->by_ord ? (x->by_ordinal && x->ordinal == cs->ord)
                            : (!x->by_ordinal && !strcmp(x->name, cs->name))))
                t = x;
        }
        if (!t) { printf("CASE\t%s\tNOTHUNK\t\n", cs->id); continue; }
        char why[512] = "";
        int bad = 0;
        for (int layout = 0; layout < 2 && !bad; layout++) {
            bad = run_case(&c, cs, t, layout, why, sizeof why);
            if (bad) {
                char tmp[sizeof why];
                snprintf(tmp, sizeof tmp, "[%s guard] %.480s",
                         layout ? "start" : "end", why);
                memcpy(why, tmp, sizeof why);
            }
        }
        printf("CASE\t%s\t%s\t%s\n", cs->id, bad ? "FAIL" : "OK", why);
    }
    free(cases);
    print_regs();
    return 0;
}

/* ---- isolation mode -------------------------------------------------------------------- */

#define CB_ADDR 0x00401000u
static uint32_t g_enum_thunk;
static _Atomic unsigned g_iso_errors;
static char g_iso_first[256];
static _Thread_local uint32_t t_stack_lo, t_stack_hi;
static _Thread_local d2r_cpu *t_iso_cpu;

static void iso_fail(const char *what) {
    if (atomic_fetch_add(&g_iso_errors, 1u) == 0)
        snprintf(g_iso_first, sizeof g_iso_first, "%s", what);
}

/* EnumThing(cb, depth) stdcall 2 dwords: returns cb(depth) + 1 */
static uint32_t shim_enum(d2r_cpu *c, const uint32_t *a) {
    if (d2r_current_cpu() != c) iso_fail("shim: current cpu != calling cpu");
    if (c != t_iso_cpu) iso_fail("shim ran with another thread's cpu");
    uint32_t depth = a[1];
    uint32_t r = d2r_call_guest(c, a[0], &depth, 1);
    if (d2r_current_cpu() != c) iso_fail("callback return clobbered current cpu");
    return r + 1u;
}

/* lifted-shaped stdcall callback: depth>0 ? 1 + EnumThing(cb, depth-1) : 0 */
static void f_cb(d2r_cpu *c) {
    uint32_t esp = esp_of(c);
    uint32_t depth = d2r_load32(c->mem, esp + 4u, 0);
    if (d2r_current_cpu() != c || c != t_iso_cpu) iso_fail("callback on foreign cpu");
    if (esp < t_stack_lo || esp >= t_stack_hi) iso_fail("callback esp outside thread stack");
    uint32_t eax = 0;
    if (depth) {
        push32(c, depth - 1u);
        push32(c, CB_ADDR);
        push32(c, CB_ADDR + 0x20u);
        d2r_dispatch(c, g_enum_thunk, CB_ADDR + 0x10u);
        eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4) + 1u;
    }
    d2r_reg_put(c, D2R_REG_EAX, 4, eax);
    uint32_t e2 = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, e2, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, e2 + 4u + 4u); /* ret 4 */
}
static const d2r_target g_iso_targets[] = {{CB_ADDR, f_cb}};

static void *iso_worker(void *arg) {
    int tid = (int)(intptr_t)arg;
    d2r_cpu c;
    uint32_t base = 0x20000000u + (uint32_t)tid * 0x100000u;
    d2r_cpu_init(&c, g_mem);
    t_stack_lo = base;
    t_stack_hi = base + 0x10000u;
    t_iso_cpu = &c;
    d2r_reg_put(&c, D2R_REG_ESP, 4, base + 0xF000u);
    for (unsigned i = 0; i < 500; i++) {
        uint32_t depth = 3u + (uint32_t)tid % 3u, a[2] = {CB_ADDR, depth};
        uint32_t got = d2r_call_guest(&c, g_enum_thunk, a, 2);
        if (got != 2u * depth + 1u) iso_fail("iso: wrong nested callback result");
        if (esp_of(&c) != base + 0xF000u) iso_fail("iso: ESP not restored");
        if (d2r_current_cpu() != NULL) iso_fail("iso: current cpu leaked after return");
    }
    return NULL;
}

static int mode_isolation(const char *dir) {
    g_main_thread = pthread_self();
    if (world_init(dir, "isolation.exe", NULL) != 0) return 3;
    d2r_dispatch_init(g_mem, g_iso_targets, 1);
    static const d2r_import_contract k[] = {{"mock.dll", "EnumThing", 0, D2R_CONTRACT_STDCALL, 8}};
    d2r_dispatch_set_contracts(k, 1);
    if (d2r_register_shim("MOCK.dll", "EnumThing", shim_enum, 2, D2R_CONV_STDCALL) != 0) return 3;
    g_enum_thunk = d2r_pe_thunk_at(g_img, 0)->thunk_addr;
    enum { NT = 4 };
    pthread_t th[NT];
    d2r_dispatch_stats s0 = d2r_dispatch_get_stats();
    for (uint32_t i = 0; i < NT; i++) {
        uint32_t base = 0x20000000u + (i + 1u) * 0x100000u;
        if (d2r_mem_map(g_mem, base, 0x10000u, D2R_PROT_READ | D2R_PROT_WRITE) != 0)
            return 3;
    }
    for (intptr_t i = 0; i < NT; i++) {
        if (pthread_create(&th[i], NULL, iso_worker, (void *)(i + 1)) != 0) {
            for (intptr_t j = 0; j < i; j++) pthread_join(th[j], NULL);
            return 3;
        }
    }
    for (int i = 0; i < NT; i++) pthread_join(th[i], NULL);
    d2r_dispatch_stats s1 = d2r_dispatch_get_stats();
    uint64_t calls = s1.shim_calls - s0.shim_calls, want = 0;
    for (int t = 1; t <= NT; t++) want += 500u * (3u + (uint32_t)t % 3u + 1u);
    if (calls != want) iso_fail("iso: shim call count mismatch");
    printf("ISOLATION\t%s\t%d\t%llu\t%llu\t%u\t%s\n",
           atomic_load(&g_iso_errors) ? "FAIL" : "OK", NT,
           (unsigned long long)calls, (unsigned long long)want,
           atomic_load(&g_iso_errors), g_iso_first);
    return 0;
}

/* ---- main ---------------------------------------------------------------------------------- */

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: harness record|probe|outcases|isolation DIR\n"); return 2; }
    const char *mode = argv[1], *dir = argv[2];
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (!strcmp(mode, "record")) {
        d2r_cpu_set_trap(trap_hook, NULL);
        g_main_thread = pthread_self();
        g_mem = d2r_mem_reserve();
        if (!g_mem) return 3;
        d2r_mem_set_trap(g_mem, mem_trap_hook, NULL);
        d2r_dispatch_init(g_mem, NULL, 0);
        if (d2r_user32_set_memory) d2r_user32_set_memory(g_mem);
        run_lanes(0);
        d2r_shim_reset();
        run_lanes(1);
        print_regs();
        printf("DONE\trecord\t1\n");
        return 0;
    }
    if (!strcmp(mode, "inventory")) {
        if (acc_inventory) acc_inventory();
        printf("DONE\tinventory\t2\n");
        return 0;
    }
    if (!strcmp(mode, "probe")) {
        int rc = mode_probe(dir); print_regs();
        if (!rc) printf("DONE\tprobe\t1\n");
        return rc;
    }
    if (!strcmp(mode, "outcases")) {
        int rc = mode_outcases(dir);
        if (!rc) printf("DONE\toutcases\t1\n");
        return rc;
    }
    if (!strcmp(mode, "isolation")) {
        int rc = mode_isolation(dir);
        if (!rc) printf("DONE\tisolation\t1\n");
        return rc;
    }
    fprintf(stderr, "unknown mode %s\n", mode);
    return 2;
}
