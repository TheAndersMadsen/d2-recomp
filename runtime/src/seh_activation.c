#include "d2r/seh_activation.h"

static int bounds(uint32_t low, uint64_t high)
{
    return (uint64_t)low < high && high <= (UINT64_C(1) << 32);
}

static d2r_seh_activation_result check(
    const d2r_seh_activation_registry *r, const void *cpu)
{
    if (!r || r->self != r || !cpu || !r->cpu ||
        r->depth > D2R_SEH_ACTIVATION_LIMIT ||
        r->recovery_depth > D2R_SEH_RECOVERY_LIMIT ||
        !bounds(r->stack_low, r->stack_high))
        return D2R_SEH_ACTIVATION_INVALID;
    if (cpu != r->cpu)
        return D2R_SEH_ACTIVATION_FOREIGN_CPU;
    return D2R_SEH_ACTIVATION_OK;
}

static d2r_seh_activation_result locate(
    const d2r_seh_activation_registry *r, const void *cpu,
    d2r_seh_activation_token owner, size_t *index)
{
    d2r_seh_activation_result result = check(r, cpu);
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    if (owner.registry != r)
        return D2R_SEH_ACTIVATION_FOREIGN_REGISTRY;
    if (owner.generation == 0)
        return D2R_SEH_ACTIVATION_STALE;
    for (size_t i = 0; i < r->depth; ++i) {
        if (r->entries[i].generation == owner.generation) {
            *index = i;
            return D2R_SEH_ACTIVATION_OK;
        }
    }
    return D2R_SEH_ACTIVATION_STALE;
}

d2r_seh_activation_result d2r_seh_activation_init(
    d2r_seh_activation_registry *r, const void *cpu,
    uint32_t low, uint64_t high)
{
    if (!r || r->self || !cpu || !bounds(low, high))
        return D2R_SEH_ACTIVATION_INVALID;
    *r = (d2r_seh_activation_registry){0};
    r->self = r;
    r->cpu = cpu;
    r->stack_low = low;
    r->stack_high = high;
    return D2R_SEH_ACTIVATION_OK;
}

d2r_seh_activation_result d2r_seh_activation_enter(
    d2r_seh_activation_registry *r, const void *cpu,
    const d2r_seh_activation_token *parent, uint32_t low, uint64_t high,
    d2r_seh_activation_token *out)
{
    d2r_seh_activation_result result = check(r, cpu);
    size_t index = 0;
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    if (!out)
        return D2R_SEH_ACTIVATION_INVALID;
    if (!bounds(low, high) || low < r->stack_low || high > r->stack_high)
        return D2R_SEH_ACTIVATION_BOUNDS;
    if (parent) {
        result = locate(r, cpu, *parent, &index);
        if (result != D2R_SEH_ACTIVATION_OK)
            return result;
        if (index + 1 != r->depth)
            return D2R_SEH_ACTIVATION_ORDER;
    } else if (r->depth != 0) {
        return D2R_SEH_ACTIVATION_ORDER;
    }
    if (r->depth == D2R_SEH_ACTIVATION_LIMIT || r->last_generation == UINT64_MAX)
        return D2R_SEH_ACTIVATION_EXHAUSTED;
    r->entries[r->depth++] = (d2r_seh_activation_entry){
        ++r->last_generation, low, high
    };
    *out = (d2r_seh_activation_token){r, r->last_generation};
    return D2R_SEH_ACTIVATION_OK;
}

d2r_seh_activation_result d2r_seh_activation_validate(
    const d2r_seh_activation_registry *r, const void *cpu,
    d2r_seh_activation_token owner, uint32_t esp)
{
    size_t index = 0;
    d2r_seh_activation_result result = locate(r, cpu, owner, &index);
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    if (esp < r->entries[index].low || (uint64_t)esp >= r->entries[index].high)
        return D2R_SEH_ACTIVATION_BOUNDS;
    return D2R_SEH_ACTIVATION_OK;
}

/* Depths are nondecreasing among live marks. Removing a preserved owner
 * stales its boundary and every nested boundary before slots can be reused. */
static void retire_owners(d2r_seh_activation_registry *r, size_t depth)
{
    while (r->depth > depth)
        r->entries[--r->depth] = (d2r_seh_activation_entry){0};
    while (r->recovery_depth &&
           r->recovery[r->recovery_depth - 1].owner_depth > depth)
        r->recovery[--r->recovery_depth] = (d2r_seh_recovery_entry){0};
}

d2r_seh_activation_result d2r_seh_activation_leave(
    d2r_seh_activation_registry *r, const void *cpu,
    d2r_seh_activation_token owner)
{
    size_t index = 0;
    d2r_seh_activation_result result = locate(r, cpu, owner, &index);
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    if (index + 1 != r->depth)
        return D2R_SEH_ACTIVATION_ORDER;
    retire_owners(r, index);
    return D2R_SEH_ACTIVATION_OK;
}

d2r_seh_activation_result d2r_seh_activation_invalidate(
    d2r_seh_activation_registry *r, const void *cpu,
    d2r_seh_activation_token owner)
{
    size_t index = 0;
    d2r_seh_activation_result result = locate(r, cpu, owner, &index);
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    while (r->depth > index)
        retire_owners(r, index);
    return D2R_SEH_ACTIVATION_OK;
}

static d2r_seh_activation_result locate_mark(
    const d2r_seh_activation_registry *r, const void *cpu,
    d2r_seh_recovery_mark mark, size_t *index)
{
    d2r_seh_activation_result result = check(r, cpu);
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    if (mark.registry != r)
        return D2R_SEH_ACTIVATION_FOREIGN_REGISTRY;
    if (mark.generation == 0)
        return D2R_SEH_ACTIVATION_STALE;
    for (size_t i = 0; i < r->recovery_depth; ++i) {
        if (r->recovery[i].generation == mark.generation) {
            *index = i;
            return D2R_SEH_ACTIVATION_OK;
        }
    }
    return D2R_SEH_ACTIVATION_STALE;
}

d2r_seh_activation_result d2r_seh_recovery_mark_current(
    d2r_seh_activation_registry *r, const void *cpu,
    d2r_seh_recovery_mark *out)
{
    d2r_seh_activation_result result = check(r, cpu);
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    if (!out)
        return D2R_SEH_ACTIVATION_INVALID;
    if (r->recovery_depth == D2R_SEH_RECOVERY_LIMIT ||
        r->last_recovery_generation == UINT64_MAX)
        return D2R_SEH_ACTIVATION_EXHAUSTED;
    r->recovery[r->recovery_depth++] = (d2r_seh_recovery_entry){
        ++r->last_recovery_generation, r->depth
    };
    *out = (d2r_seh_recovery_mark){r, r->last_recovery_generation};
    return D2R_SEH_ACTIVATION_OK;
}

d2r_seh_activation_result d2r_seh_recovery_close(
    d2r_seh_activation_registry *r, const void *cpu,
    d2r_seh_recovery_mark mark)
{
    size_t index = 0;
    d2r_seh_activation_result result = locate_mark(r, cpu, mark, &index);
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    if (index + 1 != r->recovery_depth ||
        r->depth != r->recovery[index].owner_depth)
        return D2R_SEH_ACTIVATION_ORDER;
    r->recovery[--r->recovery_depth] = (d2r_seh_recovery_entry){0};
    return D2R_SEH_ACTIVATION_OK;
}

d2r_seh_activation_result d2r_seh_recovery_retire(
    d2r_seh_activation_registry *r, const void *cpu,
    d2r_seh_recovery_mark mark)
{
    size_t index = 0;
    d2r_seh_activation_result result = locate_mark(r, cpu, mark, &index);
    if (result != D2R_SEH_ACTIVATION_OK)
        return result;
    retire_owners(r, r->recovery[index].owner_depth);
    while (r->recovery_depth > index)
        r->recovery[--r->recovery_depth] = (d2r_seh_recovery_entry){0};
    return D2R_SEH_ACTIVATION_OK;
}
