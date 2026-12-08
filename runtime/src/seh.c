#include "d2r/seh.h"

/* Decode explicitly: the scope table is guest data, never a host struct. */
static uint32_t word(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int valid_level(const d2r_seh_scope *s, uint32_t level) {
    return level == s->end || level < s->count;
}

d2r_seh_result d2r_seh_local_unwind(d2r_memory *mem,
    const d2r_seh_scope *s, uint32_t target,
    d2r_seh_finally_fn run_finally, void *user) {
    if (!mem || !s || s->count > D2R_SEH_MAX_SCOPES ||
        (s->end != D2R_SEH_END3 && s->end != D2R_SEH_END4) ||
        !valid_level(s, target)) return D2R_SEH_INVALID;
    uint64_t table_end = (uint64_t)s->entries + (uint64_t)s->count * 12;
    uint64_t level_end = (uint64_t)s->level + 4;
    if (table_end > UINT64_C(0x100000000) ||
        level_end > UINT64_C(0x100000000) ||
        (s->count && s->level < table_end && level_end > s->entries))
        return D2R_SEH_INVALID;
    const unsigned char *level_ptr = d2r_mem_host_ptr(mem, s->level, 4);
    if (!level_ptr) return D2R_SEH_MEMORY;
    uint32_t current = word(level_ptr);
    if (!valid_level(s, current)) return D2R_SEH_INVALID;
    if (current == target) return D2R_SEH_OK;
    const unsigned char *table = s->count ?
        d2r_mem_host_ptr(mem, s->entries, s->count * 12) : NULL;
    if (s->count && !table) return D2R_SEH_MEMORY;

    /* A simple path visits at most count entries, even when indices are not
     * numerically ordered. Validate the whole path before retiring a scope. */
    uint32_t scan = current;
    for (uint32_t visited = 0; scan != target; ++visited) {
        if (visited == s->count || scan >= s->count)
            return D2R_SEH_INVALID;
        const unsigned char *entry = table + scan * 12;
        if (!word(entry + 4) && (!word(entry + 8) || !run_finally))
            return D2R_SEH_INVALID;
        scan = word(entry);
    }
    while (current != target) {
        const unsigned char *entry = table + current * 12;
        uint32_t parent = word(entry);
        uint32_t filter = word(entry + 4), handler = word(entry + 8);
        d2r_store32(mem, s->level, parent, 0);
        if (d2r_load32(mem, s->level, 0) != parent) return D2R_SEH_MEMORY;
        if (!filter) {
            if (run_finally(user, handler, s->frame, s->ebp))
                return D2R_SEH_CALLBACK_FAILED;
            if (d2r_load32(mem, s->level, 0) != parent)
                return D2R_SEH_STATE_CHANGED;
        }
        current = parent;
    }
    return D2R_SEH_OK;
}

/* Snapshot only registration metadata, never guest code or exception context. */
typedef struct seh_frame {
    uint32_t address, previous, handler;
} seh_frame;

d2r_seh_result d2r_seh_dispatch(d2r_memory *mem, const d2r_seh_chain *chain,
    d2r_seh_handler_fn handler, d2r_seh_resume_fn resume, void *user) {
    if (!mem || !chain || !handler || !resume ||
        !chain->max_frames || chain->max_frames > D2R_SEH_MAX_FRAMES ||
        chain->stack_low >= chain->stack_high ||
        chain->stack_high > UINT64_C(0x100000000) ||
        (uint64_t)chain->head + 4 > UINT64_C(0x100000000))
        return D2R_SEH_INVALID;
    if (chain->flags & ~D2R_SEH_FLAG_NONCONTINUABLE)
        return D2R_SEH_UNSUPPORTED;
    const d2r_seh_chain saved = *chain;
    const unsigned char *head = d2r_mem_host_ptr(mem, chain->head, 4);
    if (!head) return D2R_SEH_MEMORY;
    uint32_t first = word(head), current = first, count = 0;
    seh_frame frames[D2R_SEH_MAX_FRAMES];
    while (current != D2R_SEH_CHAIN_END) {
        uint64_t end = (uint64_t)current + 8;
        if (count == chain->max_frames || (current & 3) ||
            current < chain->stack_low || end > chain->stack_high ||
            (current < (uint64_t)chain->head + 4 && chain->head < end))
            return D2R_SEH_INVALID;
        for (uint32_t i = 0; i < count; ++i)
            if (current < (uint64_t)frames[i].address + 8 &&
                frames[i].address < end) return D2R_SEH_INVALID;
        const unsigned char *record = d2r_mem_host_ptr(mem, current, 8);
        if (!record) return D2R_SEH_MEMORY;
        uint32_t previous = word(record), target = word(record + 4);
        if (!target) return D2R_SEH_INVALID;
        frames[count++] = (seh_frame){current, previous, target};
        current = previous;
    }
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t disposition = UINT32_MAX;
        if (handler(user, frames[i].handler, frames[i].address, &disposition))
            return D2R_SEH_CALLBACK_FAILED;
        /* Do not reuse callback-modified policy or addresses. Compare fields,
         * not padding, and leave the caller's edits intact for diagnosis. */
        if (chain->head != saved.head || chain->stack_low != saved.stack_low ||
            chain->stack_high != saved.stack_high ||
            chain->max_frames != saved.max_frames || chain->flags != saved.flags)
            return D2R_SEH_STATE_CHANGED;
        /* A handler may recurse, but cannot silently redirect this search. */
        head = d2r_mem_host_ptr(mem, chain->head, 4);
        if (!head) return D2R_SEH_MEMORY;
        if (word(head) != first) return D2R_SEH_STATE_CHANGED;
        for (uint32_t j = 0; j < count; ++j) {
            const unsigned char *record =
                d2r_mem_host_ptr(mem, frames[j].address, 8);
            if (!record) return D2R_SEH_MEMORY;
            if (word(record) != frames[j].previous ||
                word(record + 4) != frames[j].handler)
                return D2R_SEH_STATE_CHANGED;
        }
        switch (disposition) {
        case D2R_SEH_CONTINUE_SEARCH:
            break;
        case D2R_SEH_CONTINUE_EXECUTION:
            if (chain->flags & D2R_SEH_FLAG_NONCONTINUABLE)
                return D2R_SEH_NONCONTINUABLE;
            resume(user, frames[i].address);
            return D2R_SEH_RESUME_RETURNED;
        case D2R_SEH_NESTED_EXCEPTION:
        case D2R_SEH_COLLIDED_UNWIND:
            return D2R_SEH_UNSUPPORTED;
        default:
            return D2R_SEH_BAD_DISPOSITION;
        }
    }
    return D2R_SEH_UNHANDLED;
}
