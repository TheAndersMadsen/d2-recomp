/* d2r/dispatch.c — unresolved-target resolver, IAT thunk -> shim marshaling,
 * guest entry and thread entry. See include/d2r/dispatch.h. */
#include "d2r/dispatch.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "d2r/teb.h"
#include "d2r/winshim.h"

/* ---- shim registry -------------------------------------------------------- */

#define REG_CAP 1024u
#define MAX_IMAGES 8u
#define THUNK_SLOTS ((D2R_PE_THUNK_END - D2R_PE_THUNK_BASE) / D2R_PE_THUNK_STRIDE)

typedef struct shim_entry {
    char        dll[32];
    char        name[64];      /* "" for ordinal registrations */
    uint32_t    ordinal;
    d2r_shim_fn fn;
    uint32_t    nargs;
    d2r_conv    conv;
    uint32_t cooperative_abi;
    d2r_shim_level level;      /* declared body grade (HLE_AUDIT P3#6);
                                * non-full dispatches log UN_IMPL */
    char        lane[32];      /* owning lane; "" when not stated (HLE_AUDIT
                                * rule 1: every HLE takeover states a reason) */
    char        reason[160];   /* why the takeover exists / its bring-up
                                * contract; "" when not stated */
} shim_entry;

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static shim_entry      g_reg[REG_CAP];
static uint32_t        g_nreg;
static const d2r_pe_image *g_images[MAX_IMAGES];
static uint32_t        g_nimages;
/* Images loaded while the guest runs (translated_module.h). Guarded by g_mu
 * like the list above; read only on the locked binding path, so entries may
 * come and go at any time. */
#define MAX_LIVE_IMAGES 8u
static const d2r_pe_image *g_live[MAX_LIVE_IMAGES];
static uint32_t        g_nlive;
static d2r_memory     *g_mem;

/* thunk index -> bound registry entry (lazy cache; NULL = not bound yet);
 * g_pop[idx] (callee-pop bytes) is written before the binding is published */
static _Atomic(const shim_entry *) g_bind[THUNK_SLOTS];
static uint16_t g_pop[THUNK_SLOTS];

static const d2r_import_contract *g_contracts;
static uint32_t g_ncontracts;

static _Atomic uint64_t g_shim_calls;
static _Atomic uint64_t g_dispatch_unresolved;
static _Atomic(d2r_dynamic_dispatch_fn) g_dynamic_dispatch;

static _Thread_local d2r_cpu *t_cur;

static void resolver(d2r_cpu *c, uint32_t target, uint32_t pc);

static void bind_reset(void) {
    for (uint32_t i = 0; i < THUNK_SLOTS; i++) atomic_store(&g_bind[i], NULL);
}

static int reg_add(const char *dll, const char *name, uint32_t ordinal,
                   d2r_shim_fn fn, uint32_t nargs, d2r_conv conv, uint32_t abi,
                   const char *lane, const char *reason,
                   d2r_shim_level level) {
    if (!dll || !fn || nargs > D2R_SHIM_MAX_ARGS ||
        strlen(dll) >= sizeof g_reg[0].dll ||
        (name && strlen(name) >= sizeof g_reg[0].name) ||
        (lane && strlen(lane) >= sizeof g_reg[0].lane) ||
        (reason && strlen(reason) >= sizeof g_reg[0].reason) ||
        (level != D2R_SHIM_FULL && level != D2R_SHIM_DIAG &&
         level != D2R_SHIM_STUB))
        return -1;
    pthread_mutex_lock(&g_mu);
    shim_entry *e = NULL;
    for (uint32_t i = 0; i < g_nreg; i++) {
        shim_entry *r = &g_reg[i];
        if (strcasecmp(r->dll, dll) == 0 &&
            (name ? strcmp(r->name, name) == 0
                  : (r->name[0] == 0 && r->ordinal == ordinal))) {
            e = r;
            break;
        }
    }
    if (!e) {
        if (g_nreg == REG_CAP) {
            pthread_mutex_unlock(&g_mu);
            return -1;
        }
        e = &g_reg[g_nreg++];
    }
    memset(e, 0, sizeof *e);
    snprintf(e->dll, sizeof e->dll, "%s", dll);
    if (name) snprintf(e->name, sizeof e->name, "%s", name);
    e->ordinal = ordinal;
    e->fn = fn;
    e->nargs = nargs;
    e->conv = conv;
    e->cooperative_abi = abi;
    e->level = level;
    if (lane) snprintf(e->lane, sizeof e->lane, "%s", lane);
    if (reason) snprintf(e->reason, sizeof e->reason, "%s", reason);
    bind_reset();            /* a replacement must win over cached bindings */
    pthread_mutex_unlock(&g_mu);
    return 0;
}

int d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                      uint32_t nargs, d2r_conv conv) {
    if (!name || !name[0]) return -1;
    return reg_add(dll, name, 0, fn, nargs, conv, 0, NULL, NULL,
                   D2R_SHIM_FULL);
}

int d2r_register_shim_ex(const char *dll, const char *name, d2r_shim_fn fn,
                         uint32_t nargs, d2r_conv conv,
                         const char *lane, const char *reason,
                         d2r_shim_level level) {
    if (!name || !name[0]) return -1;
    return reg_add(dll, name, 0, fn, nargs, conv, 0, lane, reason, level);
}

int d2r_register_shim_ordinal(const char *dll, uint32_t ordinal,
                              d2r_shim_fn fn, uint32_t nargs, d2r_conv conv) {
    return reg_add(dll, NULL, ordinal, fn, nargs, conv, 0, NULL, NULL,
                   D2R_SHIM_FULL);
}

int d2r_register_shim_ordinal_ex(const char *dll, uint32_t ordinal,
                                 d2r_shim_fn fn, uint32_t nargs, d2r_conv conv,
                                 const char *lane, const char *reason,
                                 d2r_shim_level level) {
    return reg_add(dll, NULL, ordinal, fn, nargs, conv, 0, lane, reason,
                   level);
}

int d2r_register_cooperative_shim(const char *dll, const char *name,
        d2r_shim_fn fn, uint32_t nargs, d2r_conv conv, uint32_t abi) {
    if (!name || !name[0] || abi != D2R_COOPERATIVE_ABI) return -1;
    return reg_add(dll, name, 0, fn, nargs, conv, abi, NULL, NULL,
                   D2R_SHIM_FULL);
}

int d2r_register_cooperative_shim_ex(const char *dll, const char *name,
        d2r_shim_fn fn, uint32_t nargs, d2r_conv conv, uint32_t abi,
        const char *lane, const char *reason, d2r_shim_level level) {
    if (!name || !name[0] || abi != D2R_COOPERATIVE_ABI) return -1;
    return reg_add(dll, name, 0, fn, nargs, conv, abi, lane, reason, level);
}

void d2r_shim_reset(void) {
    pthread_mutex_lock(&g_mu);
    g_nreg = 0;
    memset(g_reg, 0, sizeof g_reg);
    bind_reset();
    pthread_mutex_unlock(&g_mu);
}

/* ---- images / thunks ------------------------------------------------------- */

void d2r_dispatch_init(d2r_memory *mem, const d2r_target *targets,
                       uint32_t count) {
    g_mem = mem;
    d2r_set_targets(targets, count);
    (void)d2r_set_cooperative_unresolved_hook(resolver, D2R_COOPERATIVE_ABI);
}

d2r_memory *d2r_dispatch_memory(void) {
    return g_mem;
}

void d2r_dispatch_shutdown(void) {
    /* External quiescence is mandatory: g_mu alone cannot serialize the
     * lock-free dispatch path, callbacks, or callers retaining arena pointers. */
    pthread_mutex_lock(&g_mu);
    bind_reset();
    memset(g_pop, 0, sizeof g_pop);
    memset(g_images, 0, sizeof g_images);
    g_nimages = 0;
    memset(g_live, 0, sizeof g_live);
    g_nlive = 0;
    memset(g_reg, 0, sizeof g_reg);
    g_nreg = 0;
    g_contracts = NULL;
    g_ncontracts = 0;
    g_mem = NULL;
    d2r_set_targets(NULL, 0);
    d2r_set_unresolved_hook(NULL);
    atomic_store_explicit(&g_dynamic_dispatch, NULL, memory_order_release);
    d2r_cpu_set_trap(NULL, NULL);
    atomic_store(&g_shim_calls, 0);
    atomic_store(&g_dispatch_unresolved, 0);
    t_cur = NULL;
    pthread_mutex_unlock(&g_mu);
}

int d2r_dispatch_remove_image(const d2r_pe_image *img) {
    if (!img) return -1;
    pthread_mutex_lock(&g_mu);
    uint32_t kept = 0;
    int rc = -1;
    for (uint32_t i = 0; i < g_nimages; i++) {
        if (g_images[i] == img) rc = 0;
        else g_images[kept++] = g_images[i];
    }
    for (uint32_t i = kept; i < g_nimages; i++) g_images[i] = NULL;
    g_nimages = kept;
    bind_reset();
    memset(g_pop, 0, sizeof g_pop);
    pthread_mutex_unlock(&g_mu);
    return rc;
}

int d2r_dispatch_add_image(const d2r_pe_image *img) {
    if (!img) return -1;
    pthread_mutex_lock(&g_mu);
    int rc = -1;
    if (g_nimages < MAX_IMAGES) {
        g_images[g_nimages++] = img;
        rc = 0;
    }
    pthread_mutex_unlock(&g_mu);
    return rc;
}

static int image_listed(const d2r_pe_image *img) {       /* g_mu held */
    for (uint32_t i = 0; i < g_nimages; i++)
        if (g_images[i] == img) return 1;
    for (uint32_t i = 0; i < g_nlive; i++)
        if (g_live[i] == img) return 1;
    return 0;
}

int d2r_dispatch_add_live_image(const d2r_pe_image *img) {
    if (!img) return -1;
    pthread_mutex_lock(&g_mu);
    int rc = -1;
    if (g_nlive < MAX_LIVE_IMAGES && !image_listed(img)) {
        g_live[g_nlive++] = img;
        rc = 0;
    }
    pthread_mutex_unlock(&g_mu);
    return rc;
}

int d2r_dispatch_remove_live_image(const d2r_pe_image *img) {
    if (!img) return -1;
    pthread_mutex_lock(&g_mu);
    int rc = -1;
    for (uint32_t i = 0; i < g_nlive; i++) {
        if (g_live[i] != img) continue;
        g_live[i] = g_live[--g_nlive];
        g_live[g_nlive] = NULL;
        rc = 0;
    }
    pthread_mutex_unlock(&g_mu);
    return rc;
}

static const d2r_pe_thunk *thunk_of(uint32_t addr) {
    for (uint32_t i = 0; i < g_nimages; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_lookup(g_images[i], addr);
        if (t) return t;
    }
    return NULL;
}

/* The live list is read here only: called from bind_thunk under g_mu. */
static const d2r_pe_thunk *live_thunk_of(uint32_t addr) {
    for (uint32_t i = 0; i < g_nlive; i++) {
        const d2r_pe_thunk *t = d2r_pe_thunk_lookup(g_live[i], addr);
        if (t) return t;
    }
    return NULL;
}

static const shim_entry *find_shim(const d2r_pe_thunk *t) {
    for (uint32_t i = 0; i < g_nreg; i++) {
        const shim_entry *r = &g_reg[i];
        if (strcasecmp(r->dll, t->dll) != 0) continue;
        if (t->by_ordinal ? (r->name[0] == 0 && r->ordinal == t->ordinal)
                          : strcmp(r->name, t->name) == 0)
            return r;
    }
    return NULL;
}

void d2r_dispatch_set_contracts(const d2r_import_contract *table,
                                uint32_t count) {
    pthread_mutex_lock(&g_mu);
    g_contracts = table;
    g_ncontracts = table ? count : 0;
    bind_reset();
    pthread_mutex_unlock(&g_mu);
}

static const d2r_import_contract *find_contract(const d2r_pe_thunk *t) {
    for (uint32_t i = 0; i < g_ncontracts; i++) {
        const d2r_import_contract *k = &g_contracts[i];
        if (strcasecmp(k->dll, t->dll) != 0) continue;
        if (t->by_ordinal ? (!k->name && k->ordinal == t->ordinal)
                          : (k->name && strcmp(k->name, t->name) == 0))
            return k;
    }
    return NULL;
}

/* Validate a shim against the contract; returns callee-pop bytes, or -1
 * with `why` filled. */
static int contract_pop(const d2r_pe_thunk *t, const shim_entry *e,
                        char *why, size_t n) {
    if (!g_ncontracts)
        return e->conv == D2R_CONV_STDCALL ? (int)(4u * e->nargs) : 0;
    const d2r_import_contract *k = find_contract(t);
    if (!k) {
        snprintf(why, n, "has no ABI contract in the catalogue");
        return -1;
    }
    if (k->conv == D2R_CONTRACT_UNKNOWN) {
        snprintf(why, n, "has an unverified calling convention (contract "
                 "unknown)");
        return -1;
    }
    if (k->conv != D2R_CONTRACT_STDCALL && k->conv != D2R_CONTRACT_CDECL) {
        snprintf(why, n, "has an invalid calling convention (contract %u)",
                 (unsigned)k->conv);
        return -1;
    }
    if (k->conv == D2R_CONTRACT_CDECL) {
        if (e->conv != D2R_CONV_CDECL) {
            snprintf(why, n, "is cdecl per contract but the shim is stdcall");
            return -1;
        }
        return 0;
    }
    if (e->conv != D2R_CONV_STDCALL || k->stack_bytes < 0 ||
        (uint32_t)k->stack_bytes != 4u * e->nargs) {
        snprintf(why, n, "contract is stdcall/%d bytes but the shim is "
                 "registered %s/%u dwords", k->stack_bytes,
                 e->conv == D2R_CONV_STDCALL ? "stdcall" : "cdecl", e->nargs);
        return -1;
    }
    return k->stack_bytes;
}

static const shim_entry *bind_thunk(uint32_t addr, const d2r_pe_thunk **tout,
                                    uint32_t *pop, char *why, size_t n) {
    *tout = NULL;
    if (why && n) why[0] = 0;
    if (addr < D2R_PE_THUNK_BASE || addr >= D2R_PE_THUNK_END ||
        (addr - D2R_PE_THUNK_BASE) % D2R_PE_THUNK_STRIDE)
        return NULL;
    uint32_t idx = (addr - D2R_PE_THUNK_BASE) / D2R_PE_THUNK_STRIDE;
    const shim_entry *e = atomic_load(&g_bind[idx]);
    if (e) {
        *pop = g_pop[idx];
        return e;
    }
    pthread_mutex_lock(&g_mu);
    /* Another cold-cache caller may have published while we waited. Keep
     * its payload immutable for lock-free readers until quiescent reset. */
    e = atomic_load(&g_bind[idx]);
    if (e) {
        *pop = g_pop[idx];
        pthread_mutex_unlock(&g_mu);
        return e;
    }
    const d2r_pe_thunk *t = thunk_of(addr);
    /* An import of an image loaded while the guest runs. The list is empty
     * unless a translated module is loaded, so the game's own cold binds
     * stop at the test. */
    if (!t && g_nlive) t = live_thunk_of(addr);
    *tout = t;
    if (t) {
        e = find_shim(t);
        if (e) {
            char tmp[160];
            int p = contract_pop(t, e, why ? why : tmp, why ? n : sizeof tmp);
            if (p < 0) {
                e = NULL;
            } else {
                g_pop[idx] = (uint16_t)p;
                *pop = (uint32_t)p;
                atomic_store(&g_bind[idx], e);
            }
        }
    }
    pthread_mutex_unlock(&g_mu);
    return e;
}

/* ---- diagnostics -------------------------------------------------------------- */

static void import_name(const d2r_pe_thunk *t, char *buf, size_t n) {
    if (t->by_ordinal)
        snprintf(buf, n, "%s!#%u", t->dll, (unsigned)t->ordinal);
    else
        snprintf(buf, n, "%s!%s", t->dll, t->name);
}

/* The uniform unimplemented-takeover tag (HLE_AUDIT P2#4), declared in
 * winshim.h so deliberately-unimplemented bodies can use the same helper:
 * one "UN_IMPL <DLL>!<name>" line per import, first fire only, so runs are
 * diffable on WHICH takeovers fired. The resolver fires it for every
 * non-full-level entry; the seen-set is capped and beyond it the line
 * prints every time (evidence is never dropped, only less condensed). */
void d2r_stub_notice(const char *dll, const char *name) {
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    static struct seen { char dll[32]; char name[64]; } seen[128];
    static size_t n_seen;
    if (!dll || !dll[0]) return;
    pthread_mutex_lock(&mu);
    int known = 0;
    if (name && name[0]) {
        for (size_t i = 0; i < n_seen; i++) {
            if (!strcasecmp(seen[i].dll, dll) && !strcmp(seen[i].name, name)) {
                known = 1;
                break;
            }
        }
        if (!known && n_seen < sizeof seen / sizeof seen[0]) {
            snprintf(seen[n_seen].dll, sizeof seen[n_seen].dll, "%s", dll);
            snprintf(seen[n_seen].name, sizeof seen[n_seen].name, "%s", name);
            n_seen++;
        }
    }
    if (!known)
        fprintf(stderr, "UN_IMPL %s!%s\n", dll,
                (name && name[0]) ? name : "(by ordinal)");
    pthread_mutex_unlock(&mu);
}

void d2r_dispatch_describe(uint32_t addr, char *buf, size_t n) {
    if (!buf || !n) return;
    if (addr >= D2R_PE_THUNK_BASE && addr < D2R_PE_THUNK_END) {
        const d2r_pe_thunk *t;
        uint32_t pop;
        const shim_entry *e = bind_thunk(addr, &t, &pop, NULL, 0);
        char imp[100] = "";
        int found = 0;
        if (t) {
            import_name(t, imp, sizeof imp);
            found = 1;
        } else {
            pthread_mutex_lock(&g_mu);
            t = thunk_of(addr);
            if (!t && g_nlive) t = live_thunk_of(addr);
            if (t) {
                import_name(t, imp, sizeof imp);
                found = 1;
            }
            pthread_mutex_unlock(&g_mu);
        }
        if (found) {
            snprintf(buf, n, "thunk 0x%08x = %s [%s]", addr, imp,
                     e ? "shim" : "NO SHIM");
        } else {
            snprintf(buf, n, "0x%08x (thunk region, no import)", addr);
        }
        return;
    }
    const d2r_target *near = d2r_nearest_target(addr);
    if (near && near->addr == addr)
        snprintf(buf, n, "f_%08x", addr);
    else if (near)
        snprintf(buf, n, "0x%08x (f_%08x+0x%x, not an entry)", addr,
                 near->addr, addr - near->addr);
    else
        snprintf(buf, n, "0x%08x (below every lifted function)", addr);
}

d2r_dispatch_stats d2r_dispatch_get_stats(void) {
    d2r_dispatch_stats s = {atomic_load(&g_shim_calls),
                            atomic_load(&g_dispatch_unresolved)};
    return s;
}

uint32_t d2r_dispatch_shim_count(void) {
    pthread_mutex_lock(&g_mu);
    uint32_t n = g_nreg;
    pthread_mutex_unlock(&g_mu);
    return n;
}

int d2r_dispatch_shim_view(uint32_t index, d2r_shim_view *out) {
    if (!out) return -1;
    pthread_mutex_lock(&g_mu);
    int rc = -1;
    if (index < g_nreg) {
        const shim_entry *e = &g_reg[index];
        memcpy(out->dll, e->dll, sizeof out->dll);
        memcpy(out->name, e->name, sizeof out->name);
        out->ordinal = e->ordinal;
        out->nargs = e->nargs;
        out->conv = e->conv;
        out->level = e->level;
        memcpy(out->lane, e->lane, sizeof out->lane);
        memcpy(out->reason, e->reason, sizeof out->reason);
        rc = 0;
    }
    pthread_mutex_unlock(&g_mu);
    return rc;
}

/* ---- the resolver: everything d2r_dispatch / d2r_call_extern missed ------ */

uint32_t d2r_shim_arg(d2r_cpu *c, uint32_t i) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    return d2r_load32(c->mem, esp + 4u + 4u * i, 0xFFFFFFFCu);
}

static void resolver(d2r_cpu *c, uint32_t target, uint32_t pc) {
    if (d2r_guest_stopped(c)) return;
    const d2r_pe_thunk *t;
    uint32_t pop = 0;
    char why[160];
    const shim_entry *e = bind_thunk(target, &t, &pop, why, sizeof why);
    if (e) {
        if (c->session && e->cooperative_abi != D2R_COOPERATIVE_ABI) {
            d2r_trap("cooperative shim lacks audited capability", pc);
            return;
        }
        /* HLE_AUDIT P2#4: every dispatch of a non-full-level entry logs one
         * UN_IMPL line (deduped per import), so a run can be diffed on
         * which unimplemented takeovers fired — without touching the
         * fail-fast resolver's unresolved side. */
        if (e->level != D2R_SHIM_FULL) {
            char nm[64];
            if (e->name[0])
                d2r_stub_notice(e->dll, e->name);
            else {
                snprintf(nm, sizeof nm, "#%u", (unsigned)e->ordinal);
                d2r_stub_notice(e->dll, nm);
            }
        }
        /* the guest already pushed the return address (CALLIND) or jumped
         * here with its caller's return address on top (jmp [IAT]) */
        uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
        uint32_t args[D2R_SHIM_MAX_ARGS];
        for (uint32_t i = 0; i < e->nargs; i++)
            args[i] = d2r_load32(c->mem, esp + 4u + 4u * i, pc);
        d2r_cpu *saved = t_cur;
        t_cur = c;
        uint32_t ret = e->fn(c, args);
        t_cur = saved;
        atomic_fetch_add(&g_shim_calls, 1);
        if (d2r_guest_stopped(c)) return;
        /* the shim may have moved ESP only if it is ESP-aware; we pop
         * relative to the value at entry, like `ret imm16` would */
        d2r_reg_put(c, D2R_REG_EAX, 4, ret);
        d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, pc));
        d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + pop);   /* ret imm16 */
        return;
    }
    d2r_dynamic_dispatch_fn dyn =
        atomic_load_explicit(&g_dynamic_dispatch, memory_order_acquire);
    if (dyn && dyn(c, target, pc)) return;
    atomic_fetch_add(&g_dispatch_unresolved, 1);
    char where[160], from[160], msg[640];
    d2r_dispatch_describe(target, where, sizeof where);
    d2r_dispatch_describe(pc, from, sizeof from);
    if (!t && target >= D2R_PE_THUNK_BASE && target < D2R_PE_THUNK_END)
        t = thunk_of(target);
    if (t) {
        char imp[100];
        import_name(t, imp, sizeof imp);
        if (why[0])
            snprintf(msg, sizeof msg, "import %s (thunk 0x%08x) %s; called "
                     "from %s", imp, target, why, from);
        else
            snprintf(msg, sizeof msg,
                     "import %s (thunk 0x%08x) has no registered shim; called "
                     "from %s", imp, target, from);
    } else {
        snprintf(msg, sizeof msg,
                 "unresolved control transfer to %s from %s", where, from);
    }
    d2r_trap(msg, pc);
}

/* ---- entering guest code ---------------------------------------------------- */

d2r_cpu *d2r_current_cpu(void) {
    return t_cur;
}

void d2r_dispatch_set_dynamic_hook(d2r_dynamic_dispatch_fn fn) {
    atomic_store_explicit(&g_dynamic_dispatch, fn, memory_order_release);
}

typedef struct guest_cleanup {
    d2r_cpu *cpu;
    d2r_cpu *saved;
    uint32_t esp;
} guest_cleanup;
static void restore_guest_boundary(void *arg) {
    guest_cleanup *state = arg;
    t_cur = state->saved;
    d2r_reg_put(state->cpu, D2R_REG_ESP, 4, state->esp);
}

d2r_guest_outcome d2r_call_guest_ex(d2r_cpu *c, uint32_t target,
        const uint32_t *args, uint32_t nargs, uint32_t *eax) {
    if (d2r_guest_stopped(c)) return D2R_GUEST_STOPPED;
    uint32_t esp0 = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    uint32_t esp = esp0;
    for (uint32_t i = nargs; i-- > 0;) {
        esp -= 4u;
        d2r_store32(c->mem, esp, args[i], 0xFFFFFFFCu);
    }
    esp -= 4u;
    d2r_store32(c->mem, esp, D2R_GUEST_RET_SENTINEL, 0xFFFFFFFCu);
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_reg_put(c, D2R_REG_EIP, 4, target);
    guest_cleanup cleanup = {c, t_cur, esp0};
    /* ExitThread unwinds nested guest calls through pthread_exit. Restore
     * their context before the thread-entry handler frees the owned CPU. */
    pthread_cleanup_push(restore_guest_boundary, &cleanup);
    t_cur = c;
    d2r_dispatch(c, target, D2R_GUEST_RET_SENTINEL);
    pthread_cleanup_pop(1);
    if (d2r_guest_stopped(c)) return D2R_GUEST_STOPPED;
    uint32_t eip = (uint32_t)d2r_reg_get(c, D2R_REG_EIP, 4);
    if (eip != D2R_GUEST_RET_SENTINEL) {
        char msg[256], where[160];
        d2r_dispatch_describe(target, where, sizeof where);
        snprintf(msg, sizeof msg,
                 "guest call to %s returned with EIP 0x%08x (stack imbalance)",
                 where, eip);
        d2r_trap(msg, target);
    }
    if (eax) *eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
    return D2R_GUEST_RETURNED;
}

uint32_t d2r_call_guest(d2r_cpu *c, uint32_t target, const uint32_t *args,
                        uint32_t nargs) {
    if (c->session) {
        d2r_trap("cooperative guest boundary requires explicit outcome", target);
        return 0;
    }
    uint32_t eax = 0;
    (void)d2r_call_guest_ex(c, target, args, nargs, &eax);
    return eax;
}

/* ---- threads ---------------------------------------------------------------------- */

int d2r_thread_setup_main(d2r_cpu *c, d2r_memory *mem) {
    const int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    if (d2r_mem_map(mem, D2R_MAIN_STACK_LIMIT,
                    D2R_MAIN_STACK_BASE - D2R_MAIN_STACK_LIMIT, rw) != 0 ||
        d2r_mem_map(mem, D2R_MAIN_TEB, 0x1000u, rw) != 0 ||
        d2r_mem_map(mem, D2R_PEB, 0x1000u, rw) != 0)
        return -1;
    d2r_teb *teb = d2r_mem_host_ptr(mem, D2R_MAIN_TEB, sizeof *teb);
    if (!teb) return -1;
    memset(teb, 0, sizeof *teb);
    teb->exception_list = 0xFFFFFFFFu;
    teb->stack_base = D2R_MAIN_STACK_BASE;
    teb->stack_limit = D2R_MAIN_STACK_LIMIT;
    teb->self = D2R_MAIN_TEB;
    teb->process_environment_block = D2R_PEB;
    d2r_teb_install(teb);
    d2r_cpu_init(c, mem);
    d2r_reg_put(c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    d2r_reg_put(c, D2R_REG_FS_OFFSET, 4, D2R_MAIN_TEB);
    return 0;
}

static int worker_stopped(void *session, uint32_t *code) {
    return d2r_guest_exit_code(session, code);
}

static void worker_cpu_free(void *arg) {
    d2r_cpu *c = arg;
    d2r_cpu_bind_session(c, NULL);
    free(c);
}

static int worker_entry(void *session, d2r_memory *mem, uint32_t start,
        uint32_t parameter, uint32_t *eax) {
    if (!session || !mem || mem != g_mem) {
        d2r_trap("cooperative thread entry without matching dispatch arena", start);
        return -1; /* A returning diagnostic hook cannot admit guest code. */
    }
    d2r_teb *teb = d2r_teb_current();
    if (!teb || !teb->self || teb->stack_base <= teb->stack_limit ||
        teb->stack_base - teb->stack_limit < 0x20u ||
        d2r_mem_host_ptr(mem, teb->self, sizeof *teb) != teb) {
        d2r_trap("cooperative thread entry without an arena TEB/stack", start);
        return -1;
    }
    d2r_cpu *c = malloc(sizeof *c);
    if (!c) {
        d2r_trap("cooperative thread entry: out of memory", start);
        return -1;
    }
    d2r_cpu_init(c, mem);
    d2r_cpu_bind_session(c, session);
    d2r_reg_put(c, D2R_REG_ESP, 4, (teb->stack_base - 0x10u) & ~0xFu);
    d2r_reg_put(c, D2R_REG_FS_OFFSET, 4, teb->self);
    d2r_guest_outcome outcome;
    /* Boundary cleanup restores ESP/current CPU before this CPU is released.
     * STOPPED follows the same ordinary return path as RETURNED. */
    pthread_cleanup_push(worker_cpu_free, c);
    outcome = d2r_call_guest_ex(c, start, &parameter, 1, eax);
    pthread_cleanup_pop(1);
    return outcome == D2R_GUEST_STOPPED ? D2R_THREAD_ENTRY_STOPPED :
                                        D2R_THREAD_ENTRY_RETURNED;
}

int d2r_dispatch_worker_binding(d2r_guest_session *session,
        struct d2r_thread_stop_binding *binding) {
    if (!session || !binding) return -1;
    *binding = (d2r_thread_stop_binding){
        D2R_THREAD_STOP_ABI, session, worker_stopped, worker_entry
    };
    return 0;
}

uint32_t d2r_thread_entry_hook(uint32_t start_address, uint32_t parameter) {
    if (!g_mem) {
        d2r_trap("thread entry before d2r_dispatch_init", start_address);
        return 0;
    }
    d2r_teb *teb = d2r_teb_current();
    if (!teb || !teb->self || teb->stack_base <= teb->stack_limit) {
        d2r_trap("thread entry without an arena TEB/stack", start_address);
        return 0;
    }
    d2r_cpu *c = malloc(sizeof *c);
    if (!c) {
        d2r_trap("thread entry: out of memory", start_address);
        return 0;
    }
    d2r_cpu_init(c, g_mem);
    /* leave a little headroom under the top like the Windows loader does */
    d2r_reg_put(c, D2R_REG_ESP, 4, (teb->stack_base - 0x10u) & ~0xFu);
    d2r_reg_put(c, D2R_REG_FS_OFFSET, 4, teb->self);
    uint32_t code;
    /* Guest ExitThread does not return from d2r_call_guest. The cleanup
     * runs on that path as well as a normal ThreadProc return. */
    pthread_cleanup_push(free, c);
    code = d2r_call_guest(c, start_address, &parameter, 1);
    pthread_cleanup_pop(1);
    return code;
}
