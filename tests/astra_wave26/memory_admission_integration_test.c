/* Authored host-call integration. No production wrappers or guest continuation.
 * Build with address_space.c, cpu.c and seh_activation.c; no private registry
 * fields are read. All state modified across longjmp has allocated storage. */
#include "d2r/cpu.h"
#include "d2r/seh_activation.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>

enum scenario { RETURNING, ESCAPING, LEGACY_ESCAPE, MUTATE_RETURN, MUTATE_ESCAPE };
struct fixture {
    d2r_cpu cpu;
    d2r_memory *memory;
    d2r_seh_activation_registry registry;
    d2r_seh_activation_token parent, children[2];
    d2r_seh_recovery_mark mark;
    d2r_mem_recovery_token token;
    jmp_buf catch_site;
    enum scenario scenario;
    int catch_live, fail_retire;
    unsigned calls, cpu_calls, replacement_calls, entered, child_returns;
    unsigned parent_returns, closes, retires;
};
static struct fixture *f;
#define OK D2R_SEH_ACTIVATION_OK
#define STALE D2R_SEH_ACTIVATION_STALE

static void validate(d2r_seh_activation_token owner,
                     d2r_seh_activation_result expected) {
    assert(d2r_seh_activation_validate(&f->registry, &f->cpu, owner, 0x800) == expected);
}
static int participant(void *context, d2r_mem_recovery_action action) {
    assert(context == f);
    if (!f->catch_live || f->cpu.mem != f->memory) return -1;
    if (action == D2R_MEM_RECOVERY_PROBE) return 0;
    if (action == D2R_MEM_RECOVERY_RETIRE && f->fail_retire) return -1;
    d2r_seh_activation_result rc;
    if (action == D2R_MEM_RECOVERY_CLOSE)
        rc = d2r_seh_recovery_close(&f->registry, &f->cpu, f->mark);
    else {
        assert(action == D2R_MEM_RECOVERY_RETIRE);
        rc = d2r_seh_recovery_retire(&f->registry, &f->cpu, f->mark);
    }
    if (rc != OK) return -1;
    if (action == D2R_MEM_RECOVERY_CLOSE) ++f->closes;
    else ++f->retires;
    f->catch_live = 0;
    return 0;
}
static void cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)what; (void)pc;
    assert(user == f);
    ++f->cpu_calls;
}
static void replacement(const d2r_trap_info *info, void *user) {
    (void)info; (void)user;
    ++f->replacement_calls;
}
static void memory_trap(const d2r_trap_info *info, void *user) {
    assert(user == f && info->addr == 0x3000 && info->width == 4);
    assert(info->pc == 0x1234 && !info->is_write);
    ++f->calls;
    if (f->scenario == MUTATE_RETURN || f->scenario == MUTATE_ESCAPE) {
        assert(d2r_mem_try_set_trap(f->memory, replacement, NULL) == -1);
        d2r_mem_set_trap(f->memory, replacement, NULL);
        assert(!d2r_mem_recovery_ready(f->memory, f->token));
    }
    if (f->scenario == ESCAPING || f->scenario == LEGACY_ESCAPE ||
        f->scenario == MUTATE_ESCAPE) longjmp(f->catch_site, 1);
}
static void enter_child(unsigned index) {
    if (f->scenario != LEGACY_ESCAPE)
        assert(d2r_mem_recovery_ready(f->memory, f->token));
    const d2r_seh_activation_token *parent = index ? &f->children[0] : &f->parent;
    assert(d2r_seh_activation_enter(&f->registry, &f->cpu, parent,
                                   0x100, 0x1000, &f->children[index]) == OK);
    ++f->entered;
}
static void leave_child(unsigned index) {
    validate(f->children[index], OK);
    assert(d2r_seh_activation_leave(&f->registry, &f->cpu, f->children[index]) == OK);
    ++f->child_returns;
}
static void inner_body(void) {
    enter_child(1);
    /* Same CPU load API used by lifted LOAD; independent memory callback. */
    assert(d2r_load(f->cpu.mem, 0x3000, 4, 0x1234) == 0);
    validate(f->children[0], OK);
    validate(f->children[1], OK);
    leave_child(1);
}
static void outer_body(void) {
    enter_child(0);
    inner_body();
    leave_child(0);
}
static void surviving_parent(void) {
    assert(d2r_seh_activation_enter(&f->registry, &f->cpu, NULL,
                                   0x100, 0x1000, &f->parent) == OK);
    /* The destination is already live before PROBE declares admission. */
    if (setjmp(f->catch_site) == 0) {
        assert(d2r_seh_recovery_mark_current(&f->registry, &f->cpu, &f->mark) == OK);
        f->catch_live = 1;
        if (f->scenario != LEGACY_ESCAPE)
            assert(d2r_mem_recovery_begin(f->memory, memory_trap, f,
                                         participant, f, &f->token) == 0);
        outer_body();
        assert(f->scenario == RETURNING || f->scenario == MUTATE_RETURN);
        assert(f->child_returns == 2 && f->entered == 2);
        assert(d2r_mem_recovery_ready(f->memory, f->token) ==
               (f->scenario == RETURNING));
        assert(d2r_mem_recovery_close(f->memory, f->token) == 0);
        assert(f->closes == 1 && f->retires == 0);
    } else {
        if (f->scenario == LEGACY_ESCAPE) {
            /* Deliberate negative control, prior to explicit teardown. */
            validate(f->children[0], OK);
            validate(f->children[1], OK);
            assert(participant(f, D2R_MEM_RECOVERY_RETIRE) == 0);
        } else {
            /* Memory gates only: no CPU/owner reuse before RETIRE succeeds. */
            assert(!d2r_mem_recovery_ready(f->memory, f->token));
            assert(d2r_mem_recovery_close(f->memory, f->token) == -1);
            assert(d2r_mem_destroy(f->memory) == -1);
            f->fail_retire = 1;
            assert(d2r_mem_recovery_recover(f->memory, f->token) == -1);
            assert(d2r_mem_destroy(f->memory) == -1);
            f->fail_retire = 0;
            assert(d2r_mem_recovery_recover(f->memory, f->token) == 0);
            assert(d2r_mem_recovery_recover(f->memory, f->token) == -1);
        }
        assert(f->child_returns == 0 && f->entered == 2);
        assert(f->retires == 1 && f->closes == 0);
    }
    validate(f->parent, OK);
    validate(f->children[0], STALE);
    validate(f->children[1], STALE);
    assert(!f->catch_live && f->calls == 1 && f->cpu_calls == 0);
    assert(f->replacement_calls == 0);
    if (f->scenario != LEGACY_ESCAPE) {
        assert(!d2r_mem_recovery_ready(f->memory, f->token));
        assert(d2r_mem_recovery_close(f->memory, f->token) == -1);
    }
    assert(d2r_seh_activation_leave(&f->registry, &f->cpu, f->parent) == OK);
    ++f->parent_returns;
}
static void mutation_before_entry(void) {
    if (setjmp(f->catch_site) != 0) {
        assert(!"unexpected escape during configuration-only checks");
        abort();
    }
    /* Reject even identical setters, then prove a new generation can admit. */
    for (unsigned which = 0; which < 4; ++which) {
        d2r_mem_recovery_token old = f->token;
        assert(d2r_seh_recovery_mark_current(&f->registry, &f->cpu, &f->mark) == OK);
        f->catch_live = 1;
        assert(d2r_mem_recovery_begin(f->memory, memory_trap, f,
                                     participant, f, &f->token) == 0);
        assert(f->token.generation > old.generation);
        assert(!d2r_mem_recovery_ready(f->memory, old));
        d2r_trap_fn next = which < 2 ? memory_trap : replacement;
        void *user = which < 2 ? f : NULL;
        if (which % 2) d2r_mem_set_trap(f->memory, next, user);
        else assert(d2r_mem_try_set_trap(f->memory, next, user) == -1);
        assert(!d2r_mem_recovery_ready(f->memory, f->token));
        /* Gate prevents entry: no attempted owner registration or body call. */
        assert(f->entered == 2 && f->calls == 1);
        assert(d2r_mem_recovery_close(f->memory, f->token) == 0);
    }
    /* Repeated exact-pair begin above proves neither setter changed the hook. */
}
static void run_case(int arena, enum scenario scenario) {
    f = calloc(1, sizeof *f); assert(f);
    f->scenario = scenario;
    f->memory = arena ? d2r_mem_reserve() : d2r_mem_create_flat(0x1000);
    assert(f->memory);
    if (arena) assert(d2r_mem_is_arena(f->memory));
    d2r_cpu_init(&f->cpu, f->memory);
    assert(d2r_seh_activation_init(&f->registry, &f->cpu, 0x100, 0x1000) == OK);
    d2r_cpu_set_trap(cpu_trap, f);
    d2r_mem_set_trap(f->memory, memory_trap, f);
    surviving_parent();
    assert(f->parent_returns == 1);
    if (scenario == RETURNING) mutation_before_entry();
    d2r_cpu_set_trap(NULL, NULL);
    f->cpu.mem = NULL;
    assert(d2r_mem_destroy(f->memory) == 0);
    free(f); f = NULL;
}
int main(void) {
    for (int arena = 0; arena < 2; ++arena) {
        for (int scenario = RETURNING; scenario <= MUTATE_ESCAPE; ++scenario)
            run_case(arena, (enum scenario)scenario);
        printf("memory admission integration: %s PASS (5 call scenarios; both setters reject same/changed pair)\n",
               arena ? "arena" : "flat");
    }
    puts("parent returned once; abandoned child epilogues skipped; retired children stale; CPU hooks bypassed");
    puts("legacy negative retains two owners until explicit teardown; no production tracking or guest resume");
    return 0;
}
