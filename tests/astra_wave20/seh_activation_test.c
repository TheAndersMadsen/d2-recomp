#include "d2r/seh_activation.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define OK D2R_SEH_ACTIVATION_OK
#define STALE D2R_SEH_ACTIVATION_STALE
#define ORDER D2R_SEH_ACTIVATION_ORDER
#define BOUNDS D2R_SEH_ACTIVATION_BOUNDS
#define INVALID D2R_SEH_ACTIVATION_INVALID
#define FOREIGN D2R_SEH_ACTIVATION_FOREIGN_CPU
#define REGISTRY D2R_SEH_ACTIVATION_FOREIGN_REGISTRY
#define FULL D2R_SEH_ACTIVATION_EXHAUSTED

static void ownership(void)
{
    int cpu = 0, other_cpu = 0;
    d2r_seh_activation_registry r = {0}, other = {0};
    d2r_seh_activation_token root, child, recursive, next, other_root;
    assert(d2r_seh_activation_init(&r, &cpu, 0x1000, 0x8000) == OK);
    /* Same CPU, even identical bounds, still cannot substitute registries. */
    assert(d2r_seh_activation_init(&other, &cpu, 0x1000, 0x8000) == OK);
    assert(d2r_seh_activation_enter(&other, &cpu, NULL, 0x1000, 0x8000,
                                    &other_root) == OK);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x4000, 0x8000, &root) == OK);
    assert(d2r_seh_activation_enter(&r, &cpu, &root, 0x2000, 0x7000, &child) == OK);
    /* Identical intervals model recursive owners that bounds cannot resolve. */
    assert(d2r_seh_activation_enter(&r, &cpu, &child, 0x2000, 0x7000,
                                    &recursive) == OK);
    assert(root.generation != child.generation);
    assert(child.generation != recursive.generation);
    assert(d2r_seh_activation_validate(&r, &cpu, root, 0x5000) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, child, 0x5000) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, recursive, 0x5000) == OK);
    /* An outer selecting registration does not replace this saved child token.
     * No dispatch or CPU transfer is simulated by this authored context. */
    struct { uint32_t selecting_registration; d2r_seh_activation_token owner;
             uint32_t esp; } saved = {0x7800, child, 0x2000};
    assert(d2r_seh_activation_validate(&r, &cpu, saved.owner, saved.esp) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, root, saved.esp) == BOUNDS);
    saved.selecting_registration = 0x7900;
    assert(d2r_seh_activation_validate(&r, &cpu, saved.owner, saved.esp) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, child, 0x1fff) == BOUNDS);
    assert(d2r_seh_activation_validate(&r, &cpu, child, 0x6fff) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, child, 0x7000) == BOUNDS);

    /* Every rejected mutating operation must leave bookkeeping unchanged. */
    d2r_seh_activation_registry before;
    memcpy(&before, &r, sizeof r);
    d2r_seh_activation_token untouched = {NULL, 123};
    assert(d2r_seh_activation_validate(&r, &other_cpu, child, 0x5000) == FOREIGN);
    assert(d2r_seh_activation_enter(&r, &other_cpu, &recursive, 0x2000, 0x7000,
                                    &untouched) == FOREIGN);
    assert(d2r_seh_activation_leave(&r, &other_cpu, recursive) == FOREIGN);
    assert(d2r_seh_activation_invalidate(&r, &other_cpu, root) == FOREIGN);
    assert(d2r_seh_activation_validate(&r, &cpu, other_root, 0x5000) == REGISTRY);
    assert(d2r_seh_activation_enter(&r, &cpu, &other_root, 0x2000, 0x7000,
                                    &untouched) == REGISTRY);
    assert(d2r_seh_activation_leave(&r, &cpu, other_root) == REGISTRY);
    assert(d2r_seh_activation_invalidate(&r, &cpu, other_root) == REGISTRY);
    assert(d2r_seh_activation_enter(&r, &cpu, &recursive, 0x2000, 0x8001,
                                    &untouched) == BOUNDS);
    assert(d2r_seh_activation_leave(&r, &cpu, root) == ORDER);
    assert(d2r_seh_activation_enter(&r, &cpu, &root, 0x2000, 0x7000,
                                    &untouched) == ORDER);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x2000, 0x7000,
                                    &untouched) == ORDER);
    assert(d2r_seh_activation_init(&r, &cpu, 0x1000, 0x8000) == INVALID);
    assert(memcmp(&before, &r, sizeof r) == 0);
    assert(untouched.registry == NULL && untouched.generation == 123);

    assert(d2r_seh_activation_leave(&r, &cpu, recursive) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, recursive, 0x5000) == STALE);
    assert(d2r_seh_activation_enter(&r, &cpu, &child, 0x2000, 0x7000, &next) == OK);
    assert(next.generation > recursive.generation);
    assert(d2r_seh_activation_validate(&r, &cpu, recursive, 0x5000) == STALE);
    assert(d2r_seh_activation_validate(&r, &cpu, next, 0x5000) == OK);
    memcpy(&before, &r, sizeof r);
    assert(d2r_seh_activation_leave(&r, &cpu, recursive) == STALE);
    assert(d2r_seh_activation_invalidate(&r, &cpu, recursive) == STALE);
    assert(d2r_seh_activation_enter(&r, &cpu, &recursive, 0x2000, 0x7000,
                                    &untouched) == STALE);
    assert(memcmp(&before, &r, sizeof r) == 0);
    assert(d2r_seh_activation_invalidate(&r, &cpu, child) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, child, 0x5000) == STALE);
    assert(d2r_seh_activation_validate(&r, &cpu, next, 0x5000) == STALE);
    assert(d2r_seh_activation_validate(&r, &cpu, root, 0x5000) == OK);
    assert(d2r_seh_activation_leave(&r, &cpu, root) == OK);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x4000, 0x8000, &next) == OK);
    assert(next.generation > root.generation);
    assert(d2r_seh_activation_validate(&r, &cpu, root, 0x5000) == STALE);
    assert(d2r_seh_activation_invalidate(&r, &cpu, next) == OK);
    assert(d2r_seh_activation_invalidate(&r, &cpu, next) == STALE);
    assert(d2r_seh_activation_leave(&other, &cpu, other_root) == OK);
    assert(cpu == 0 && other_cpu == 0);
}

static void limits(void)
{
    int cpu = 0;
    d2r_seh_activation_registry r = {0};
    d2r_seh_activation_token token = {NULL, 123}, zero = {&r, 0};
    assert(d2r_seh_activation_init(NULL, &cpu, 0, 1) == INVALID);
    assert(d2r_seh_activation_init(&r, NULL, 0, 1) == INVALID);
    assert(d2r_seh_activation_init(&r, &cpu, 1, 1) == INVALID);
    assert(d2r_seh_activation_init(&r, &cpu, 2, 1) == INVALID);
    assert(d2r_seh_activation_init(&r, &cpu, 0, (UINT64_C(1)<<32)+1) == INVALID);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0, 1, &token) == INVALID);
    assert(d2r_seh_activation_validate(NULL, &cpu, zero, 0) == INVALID);
    assert(d2r_seh_activation_leave(&r, &cpu, zero) == INVALID);
    assert(d2r_seh_activation_invalidate(&r, &cpu, zero) == INVALID);
    assert(d2r_seh_activation_init(&r, &cpu, 0x1000, UINT64_C(1)<<32) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, zero, 0x1000) == STALE);
    d2r_seh_activation_registry before;
    memcpy(&before, &r, sizeof r);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0xfff, 0x2000, &token) == BOUNDS);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x1000, 0x1000, &token) == BOUNDS);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x2000, 0x1000, &token) == BOUNDS);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x1000,
                                    (UINT64_C(1)<<32)+1, &token) == BOUNDS);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x1000, 0x2000, NULL) == INVALID);
    assert(d2r_seh_activation_enter(&r, NULL, NULL, 0x1000, 0x2000, &token) == INVALID);
    assert(memcmp(&before, &r, sizeof r) == 0);
    assert(token.registry == NULL && token.generation == 123);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, UINT32_MAX,
                                    UINT64_C(1)<<32, &token) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, token, UINT32_MAX) == OK);
    assert(d2r_seh_activation_validate(&r, &cpu, token, UINT32_MAX-1) == BOUNDS);
    /* Copying initialized storage cannot create another valid registry. */
    memcpy(&before, &r, sizeof r);
    assert(d2r_seh_activation_validate(&before, &cpu, token, UINT32_MAX) == INVALID);
    assert(d2r_seh_activation_leave(&r, &cpu, token) == OK);

    d2r_seh_activation_token owners[D2R_SEH_ACTIVATION_LIMIT];
    for (size_t i = 0; i < D2R_SEH_ACTIVATION_LIMIT; ++i)
        assert(d2r_seh_activation_enter(&r, &cpu, i ? &owners[i-1] : NULL,
                                        0x1000, 0x2000, &owners[i]) == OK);
    memcpy(&before, &r, sizeof r);
    assert(d2r_seh_activation_enter(&r, &cpu, &owners[D2R_SEH_ACTIVATION_LIMIT-1],
                                    0x1000, 0x2000, &token) == FULL);
    assert(memcmp(&before, &r, sizeof r) == 0);
    assert(d2r_seh_activation_invalidate(&r, &cpu, owners[0]) == OK);
    for (size_t i = 0; i < D2R_SEH_ACTIVATION_LIMIT; ++i)
        assert(d2r_seh_activation_validate(&r, &cpu, owners[i], 0x1000) == STALE);
    /* White-box boundary setup; real clients never mutate private fields. */
    r.last_generation = UINT64_MAX-1;
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x1000, 0x2000, &token) == OK);
    assert(token.generation == UINT64_MAX);
    assert(d2r_seh_activation_leave(&r, &cpu, token) == OK);
    memcpy(&before, &r, sizeof r);
    assert(d2r_seh_activation_enter(&r, &cpu, NULL, 0x1000, 0x2000, &token) == FULL);
    assert(memcmp(&before, &r, sizeof r) == 0);
}

int main(void)
{
    ownership();
    limits();
    puts("seh activation: PASS (CPU/registry identity, nested/recursive generations, child context, bounds, leave/invalidate, exhaustion; no transfer)");
    return 0;
}
