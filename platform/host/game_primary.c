#include "game_primary.h"
#include "d2r/teb.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

struct d2r_game_primary {
    pthread_t owner;
    d2r_game_runtime *runtime;
    d2r_memory *mem;
    d2r_guest_session *guest;
    uint32_t entry, nargs, args[D2R_SHIM_MAX_ARGS], eax;
    atomic_int state; /* 0 unused, 1 running, 2 finished, 3 released */
    unsigned mapped;
    int owns_arena;
    d2r_game_primary_result result;
};
static const uint32_t addresses[] = {D2R_MAIN_STACK_LIMIT, D2R_MAIN_TEB, D2R_PEB};
static const uint32_t sizes[] = {D2R_MAIN_STACK_BASE - D2R_MAIN_STACK_LIMIT, 0x1000, 0x1000};
static int owner(d2r_game_primary *p) { return p && pthread_equal(p->owner, pthread_self()); }

d2r_game_primary *d2r_game_primary_create(d2r_game_runtime *r, d2r_memory *m) {
    d2r_game_runtime_ledger ledger;
    if (!r || !m || !d2r_mem_is_arena(m) || d2r_mem_failed(m) ||
        !d2r_game_runtime_inspect(r, &ledger) || ledger.phase != D2R_GAME_RUNTIME_PREPARED ||
        d2r_dispatch_memory() != m) return NULL;
    const d2r_game_launch_spec *spec = d2r_game_runtime_spec(r);
    d2r_guest_session *guest = d2r_game_runtime_guest_session(r);
    if (!spec || !guest || spec->argument_count > D2R_SHIM_MAX_ARGS ||
        (spec->argument_count && !spec->arguments)) return NULL;
    d2r_game_primary *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->owner = pthread_self(); p->runtime = r; p->mem = m; p->guest = guest;
    p->entry = spec->entry; p->nargs = spec->argument_count;
    if (p->nargs) memcpy(p->args, spec->arguments, p->nargs * sizeof *p->args);
    atomic_init(&p->state, 0);
    return p;
}
int d2r_game_primary_run(d2r_apple_session *session, void *user) {
    (void)session;
    d2r_game_primary *p = user;
    int unused = 0;
    if (!p || pthread_equal(p->owner, pthread_self()) ||
        !atomic_compare_exchange_strong(&p->state, &unused, 1)) return D2R_PRIMARY_SETUP_FAILED;
    p->result = D2R_PRIMARY_SETUP_FAILED;
    if (d2r_dispatch_memory() != p->mem || d2r_mem_failed(p->mem)) goto done;
    /* map is idempotent for equal protections: explicitly refuse foreign pages. */
    for (unsigned i = 0; i < 3; ++i)
        if (!d2r_mem_is_free(p->mem, addresses[i], sizes[i])) goto done;
    for (unsigned i = 0; i < 3; ++i) {
        if (d2r_mem_map(p->mem, addresses[i], sizes[i], D2R_PROT_READ | D2R_PROT_WRITE)) goto done;
        p->mapped |= 1u << i;
    }
    d2r_teb *teb = d2r_mem_host_ptr(p->mem, D2R_MAIN_TEB, sizeof *teb);
    if (!teb) goto done;
    memset(teb, 0, sizeof *teb);
    teb->exception_list = UINT32_MAX;
    teb->stack_base = D2R_MAIN_STACK_BASE; teb->stack_limit = D2R_MAIN_STACK_LIMIT;
    teb->self = D2R_MAIN_TEB; teb->process_environment_block = D2R_PEB;
    d2r_cpu cpu;
    d2r_cpu_init(&cpu, p->mem);
    d2r_reg_put(&cpu, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    d2r_reg_put(&cpu, D2R_REG_FS_OFFSET, 4, D2R_MAIN_TEB);
    d2r_cpu_bind_session(&cpu, p->guest);
    d2r_teb *saved = d2r_teb_install(teb);
    d2r_guest_outcome outcome = d2r_call_guest_ex(&cpu, p->entry, p->args, p->nargs, &p->eax);
    d2r_cpu_bind_session(&cpu, NULL);
    d2r_teb_install(saved);
    memset(&cpu, 0, sizeof cpu);
    p->result = outcome == D2R_GUEST_RETURNED ? D2R_PRIMARY_RETURNED : D2R_PRIMARY_STOPPED;
done:
    atomic_store(&p->state, 2);
    return p->result;
}
int d2r_game_primary_result_read(d2r_game_primary *p, d2r_game_primary_result *r, uint32_t *eax) {
    if (!owner(p) || atomic_load(&p->state) != 2) return 0;
    if (r) *r = p->result;
    if (eax && p->result == D2R_PRIMARY_RETURNED) *eax = p->eax;
    return 1;
}
int d2r_game_primary_take_arena(d2r_game_primary *p, d2r_memory **arena_owner) {
    if (!owner(p) || !arena_owner || !*arena_owner || p->owns_arena ||
        *arena_owner != p->mem) return 0;
    int state = atomic_load(&p->state);
    d2r_game_runtime_ledger ledger;
    if (state == 1 || state == 3 ||
        !d2r_game_runtime_inspect(p->runtime, &ledger) ||
        ledger.phase != D2R_GAME_RUNTIME_RETIRED || d2r_dispatch_memory()) return 0;
    p->owns_arena = 1;
    *arena_owner = NULL;
    return 1;
}
d2r_apple_completion_status d2r_game_primary_release(d2r_game_primary *p) {
    if (!owner(p)) return D2R_APPLE_COMPLETION_FAILED;
    int state = atomic_load(&p->state);
    if (state == 3) return D2R_APPLE_COMPLETION_READY;
    d2r_game_runtime_ledger ledger;
    if (state == 1 || !d2r_game_runtime_inspect(p->runtime, &ledger) ||
        ledger.phase != D2R_GAME_RUNTIME_RETIRED) return D2R_APPLE_COMPLETION_PENDING;
    if (d2r_mem_failed(p->mem) && !p->owns_arena) return D2R_APPLE_COMPLETION_FAILED;
    for (unsigned i = 0; !d2r_mem_failed(p->mem) && i < 3; ++i) {
        if (!(p->mapped & (1u << i))) continue;
        if (d2r_mem_unmap(p->mem, addresses[i], sizes[i])) return D2R_APPLE_COMPLETION_FAILED;
        p->mapped &= ~(1u << i);
    }
    /* A failed region operation returns above, even if it made the arena
     * terminal. The next owner retry takes this checked whole-arena path.
     * No region query, loader destructor or arena access follows success. */
    if (p->owns_arena && d2r_mem_destroy(p->mem)) return D2R_APPLE_COMPLETION_FAILED;
    p->owns_arena = 0; p->mapped = 0;
    p->mem = NULL; p->guest = NULL;
    atomic_store(&p->state, 3);
    return D2R_APPLE_COMPLETION_READY;
}
int d2r_game_primary_destroy(d2r_game_primary **p) {
    if (!p) return 0;
    if (!*p) return 1;
    if (!owner(*p) || atomic_load(&(*p)->state) != 3) return 0;
    free(*p); *p = NULL; return 1;
}
