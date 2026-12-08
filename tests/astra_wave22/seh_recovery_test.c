/* Authored host recovery through real CPU callbacks; no guest resume. */
#include "d2r/cpu.h"
#include "d2r/seh_activation.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#define OK D2R_SEH_ACTIVATION_OK
#define STALE D2R_SEH_ACTIVATION_STALE
#define ORDER D2R_SEH_ACTIVATION_ORDER
#define INVALID D2R_SEH_ACTIVATION_INVALID
#define FOREIGN D2R_SEH_ACTIVATION_FOREIGN_CPU
#define REGISTRY D2R_SEH_ACTIVATION_FOREIGN_REGISTRY
#define FULL D2R_SEH_ACTIVATION_EXHAUSTED

/* Mutable state survives longjmp without modified automatic locals. */
static d2r_cpu cpu;
static d2r_seh_activation_registry r;
static d2r_seh_activation_token parent, owners[2];
static d2r_seh_recovery_mark boundary, nested;
static jmp_buf recovery;
static unsigned mode, escapes, after_callback, left, callbacks;
static int escape_enabled, retire_before;

static void valid(d2r_seh_activation_token owner, d2r_seh_activation_result result)
{
    assert(d2r_seh_activation_validate(&r, &cpu, owner, 0x800) == result);
}
static void callback(void)
{
    ++callbacks;
    valid(parent, OK);
    valid(owners[0], OK);
    if (mode < 3) valid(owners[1], OK);
    if (escape_enabled) {
        ++escapes;
        if (retire_before) {
            assert(d2r_seh_recovery_retire(&r, &cpu, boundary) == OK);
            valid(parent, OK);
            valid(owners[0], STALE);
        }
        longjmp(recovery, 1);
    }
}
static void trap(const char *what, uint32_t pc, void *user)
{
    assert(what && pc == 0x1234 && user == &r);
    callback();
}
static void unresolved(d2r_cpu *c, uint32_t target, uint32_t pc)
{
    assert(c == &cpu && target == 0x9000 && pc == 0x1234);
    callback();
}
static void child(d2r_cpu *c)
{
    assert(d2r_seh_activation_enter(&r, c, &owners[0], 0x100, 0x1000,
                                    &owners[1]) == OK);
    /* Also prove an abandoned nested mark is consumed by outer recovery. */
    assert(d2r_seh_recovery_mark_current(&r, c, &nested) == OK);
    if (mode == 0) d2r_trap("authored escape", 0x1234);
    else if (mode == 1) d2r_callother("authored escape", 0x1234);
    else d2r_x87_todo("authored escape", 0x1234);
    ++after_callback;
    assert(d2r_seh_recovery_close(&r, c, nested) == OK);
    assert(d2r_seh_activation_leave(&r, c, owners[1]) == OK);
    ++left;
}
static void outer(d2r_cpu *c)
{
    assert(d2r_seh_activation_enter(&r, c, &parent, 0x100, 0x1000,
                                    &owners[0]) == OK);
    if (mode < 3) d2r_dispatch(c, 0x2000, 0x1234);
    else if (mode == 3) d2r_dispatch(c, 0x9000, 0x1234);
    else d2r_call_extern(c, 0x9000, 0x1234);
    ++after_callback;
    assert(d2r_seh_activation_leave(&r, c, owners[0]) == OK);
    ++left;
}
static const d2r_target targets[] = {{0x1000, outer}, {0x2000, child}};

static void run_callback_case(void)
{
    callbacks = escapes = after_callback = left = 0;
    assert(d2r_seh_recovery_mark_current(&r, &cpu, &boundary) == OK);
    if (setjmp(recovery) == 0) {
        d2r_call_extern(&cpu, 0x1000, 0x1234);
        assert(!escape_enabled);
        assert(d2r_seh_recovery_close(&r, &cpu, boundary) == OK);
    } else {
        /* First registry operation after catch: retire before any reuse. */
        if (!retire_before)
            assert(d2r_seh_recovery_retire(&r, &cpu, boundary) == OK);
        assert(escapes == 1 && left == 0 && after_callback == 0);
    }
    assert(callbacks == 1);
    if (!escape_enabled) assert(left == (mode < 3 ? 2u : 1u) && left == after_callback);
    assert(r.depth == 1 && r.recovery_depth == 0);
    valid(parent, OK);
    valid(owners[0], STALE);
    if (mode < 3) {
        valid(owners[1], STALE);
        assert(d2r_seh_recovery_retire(&r, &cpu, nested) == STALE);
    }
    assert(d2r_seh_recovery_retire(&r, &cpu, boundary) == STALE);
    /* Identical range and reused slot never revive abandoned generations. */
    d2r_seh_activation_token replacement;
    assert(d2r_seh_activation_enter(&r, &cpu, &parent, 0x100, 0x1000,
                                    &replacement) == OK);
    assert(replacement.generation > owners[0].generation);
    valid(owners[0], STALE);
    assert(d2r_seh_activation_leave(&r, &cpu, replacement) == OK);
}
static void callback_cases(void)
{
    d2r_cpu_init(&cpu, NULL);
    assert(d2r_seh_activation_init(&r, &cpu, 0x100, 0x1000) == OK);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x100, 0x1000, &parent) == OK);
    d2r_cpu_set_trap(trap, &r);
    d2r_set_unresolved_hook(unresolved);
    d2r_set_targets(targets, 2);
    for (mode = 0; mode < 5; ++mode) {
        escape_enabled = retire_before = 0;
        run_callback_case();
        escape_enabled = 1;
        run_callback_case();
        retire_before = 1;
        run_callback_case();
    }
    assert(d2r_seh_activation_leave(&r, &cpu, parent) == OK);
    d2r_set_targets(NULL, 0);
    d2r_set_unresolved_hook(NULL);
    d2r_cpu_set_trap(NULL, NULL);
    puts("seh recovery callbacks: PASS (trap/CALLOTHER/x87 nested escapes, dispatch/extern unresolved escapes, returning hooks, surviving parent, no abandoned return, slot reuse)");
}
static void boundary_cases(void)
{
    int cpu_id = 0, foreign = 0;
    d2r_seh_activation_registry a = {0}, b = {0}, before;
    d2r_seh_activation_token owner, child_owner;
    d2r_seh_recovery_mark empty, inner, other, untouched = {NULL, 123};
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &untouched) == INVALID);
    assert(d2r_seh_activation_init(&a, &cpu_id, 0, 0x1000) == OK);
    assert(d2r_seh_activation_init(&b, &cpu_id, 0, 0x1000) == OK);
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &empty) == OK);
    assert(d2r_seh_recovery_mark_current(&b, &cpu_id, &other) == OK);
    memcpy(&before, &a, sizeof a);
    assert(d2r_seh_recovery_mark_current(&a, &foreign, &untouched) == FOREIGN);
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, NULL) == INVALID);
    assert(d2r_seh_recovery_mark_current(&a, NULL, &untouched) == INVALID);
    assert(d2r_seh_recovery_close(&a, &foreign, empty) == FOREIGN);
    assert(d2r_seh_recovery_retire(&a, &foreign, empty) == FOREIGN);
    assert(d2r_seh_recovery_close(&a, &cpu_id, other) == REGISTRY);
    assert(d2r_seh_recovery_retire(&a, &cpu_id, other) == REGISTRY);
    assert(d2r_seh_recovery_retire(NULL, &cpu_id, empty) == INVALID);
    assert(d2r_seh_recovery_retire(&before, &cpu_id, empty) == INVALID);
    assert(d2r_seh_recovery_close(&a, &cpu_id,
                                (d2r_seh_recovery_mark){&a, 0}) == STALE);
    assert(memcmp(&before, &a, sizeof a) == 0);
    assert(untouched.registry == NULL && untouched.generation == 123);
    /* Equal empty prefixes still have distinct, one-shot boundary identity. */
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &inner) == OK);
    memcpy(&before, &a, sizeof a);
    assert(d2r_seh_recovery_close(&a, &cpu_id, empty) == ORDER);
    assert(memcmp(&before, &a, sizeof a) == 0);
    assert(d2r_seh_recovery_retire(&a, &cpu_id, empty) == OK);
    assert(d2r_seh_recovery_retire(&a, &cpu_id, inner) == STALE);
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &inner) == OK);
    assert(d2r_seh_recovery_retire(&a, &cpu_id, empty) == STALE);
    assert(d2r_seh_recovery_close(&a, &cpu_id, inner) == OK);
    assert(d2r_seh_recovery_close(&a, &cpu_id, inner) == STALE);
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &empty) == OK);
    assert(d2r_seh_activation_enter(&a, &cpu_id, NULL, 0, 0x1000, &owner) == OK);
    memcpy(&before, &a, sizeof a);
    assert(d2r_seh_recovery_close(&a, &cpu_id, empty) == ORDER);
    assert(memcmp(&before, &a, sizeof a) == 0);
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &inner) == OK);
    assert(d2r_seh_activation_enter(&a, &cpu_id, &owner, 0, 0x1000, &child_owner) == OK);
    assert(d2r_seh_recovery_retire(&a, &cpu_id, inner) == OK);
    assert(d2r_seh_activation_validate(&a, &cpu_id, owner, 0) == OK);
    assert(d2r_seh_activation_validate(&a, &cpu_id, child_owner, 0) == STALE);
    assert(d2r_seh_recovery_retire(&a, &cpu_id, empty) == OK);
    assert(d2r_seh_activation_validate(&a, &cpu_id, owner, 0) == STALE);
    /* Removing a marked prefix invalidates its mark before a new owner reuses
     * that depth. It cannot later clear unrelated replacement children. */
    for (unsigned invalidate = 0; invalidate < 2; ++invalidate) {
        assert(d2r_seh_activation_enter(&a, &cpu_id, NULL, 0, 0x1000, &owner) == OK);
        assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &inner) == OK);
        if (invalidate) assert(d2r_seh_activation_invalidate(&a, &cpu_id, owner) == OK);
        else assert(d2r_seh_activation_leave(&a, &cpu_id, owner) == OK);
        assert(d2r_seh_activation_enter(&a, &cpu_id, NULL, 0, 0x1000, &owner) == OK);
        memcpy(&before, &a, sizeof a);
        assert(d2r_seh_recovery_retire(&a, &cpu_id, inner) == STALE);
        assert(memcmp(&before, &a, sizeof a) == 0);
        assert(d2r_seh_activation_leave(&a, &cpu_id, owner) == OK);
    }
    assert(d2r_seh_recovery_close(&b, &cpu_id, other) == OK);
    /* Separate boundary capacity and nonwrapping sequence; white-box setup
     * for UINT64_MAX only, as in the inherited activation test. */
    for (unsigned i = 0; i < D2R_SEH_RECOVERY_LIMIT; ++i) {
        assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &inner) == OK);
        if (i == 0) empty = inner;
    }
    memcpy(&before, &a, sizeof a);
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &untouched) == FULL);
    assert(memcmp(&before, &a, sizeof a) == 0);
    assert(untouched.registry == NULL && untouched.generation == 123);
    assert(d2r_seh_recovery_retire(&a, &cpu_id, empty) == OK);
    assert(a.recovery_depth == 0);
    a.last_recovery_generation = UINT64_MAX - 1;
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &inner) == OK);
    assert(inner.generation == UINT64_MAX);
    assert(d2r_seh_recovery_close(&a, &cpu_id, inner) == OK);
    memcpy(&before, &a, sizeof a);
    assert(d2r_seh_recovery_mark_current(&a, &cpu_id, &untouched) == FULL);
    assert(memcmp(&before, &a, sizeof a) == 0);
    assert(untouched.registry == NULL && untouched.generation == 123);
    puts("seh recovery boundaries: PASS (empty/nested/consumed marks, CPU/registry identity, close order, prefix retirement, stale anchors, capacity, exhaustion; no guest restoration)");
}
int main(void)
{
    callback_cases();
    boundary_cases();
    return 0;
}
