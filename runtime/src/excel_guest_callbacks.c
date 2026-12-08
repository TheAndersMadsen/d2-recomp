#include "d2r/excel_guest_callbacks.h"
#include "d2r/dispatch.h"

#include <stdlib.h>
#include <string.h>

struct d2r_excel_guest_callbacks {
    d2r_excel_guest_config config;
    d2r_memory *memory;
    d2r_guest_session *session;
    d2r_excel_callbacks callbacks;
    d2r_excel_guest_status status;
    int active, entered;
};

static int overlap(uint32_t a, uint32_t n, uint32_t b, uint32_t m) {
    return (uint64_t)a < (uint64_t)b + m &&
           (uint64_t)b < (uint64_t)a + n;
}

static int fail(d2r_excel_guest_callbacks *b, d2r_excel_guest_status status) {
    if (b->status == D2R_EXCEL_GUEST_OK) b->status = status;
    return -1;
}

static uint32_t packed(const char *cell) {
    uint32_t code = 0x20202020u;
    for (unsigned i = 0; i < 4 && cell[i]; ++i)
        code = (code & ~(0xffu << (8 * i))) |
               ((uint32_t)(unsigned char)cell[i] << (8 * i));
    return code;
}

static int invoke(d2r_excel_guest_callbacks *b, const d2r_excel_column *col,
                  const char *cell, uint32_t *value, int registration) {
    if (!b) return -1;
    if (b->active) return fail(b, D2R_EXCEL_GUEST_REENTRANT);
    if (b->status != D2R_EXCEL_GUEST_OK) return -1;
    const d2r_excel_guest_config *g = &b->config;
    d2r_cpu *cpu = g->cpu;
    if (cpu->mem != b->memory || cpu->session != b->session ||
        d2r_dispatch_memory() != b->memory ||
        (d2r_current_cpu() && d2r_current_cpu() != cpu))
        return fail(b, D2R_EXCEL_GUEST_BINDING);
    if (d2r_guest_stopped(cpu)) return fail(b, D2R_EXCEL_GUEST_STOPPED);
    if (!col || !cell || !value || col->auxiliary ||
        (registration ? (col->type != 10 && col->type != 17) : col->type != 13) ||
        col->offset != (registration ? 0u : 2u) ||
        col->link != (col->type == 17 ? g->string_slot : g->packed_slot))
        return fail(b, D2R_EXCEL_GUEST_ARGUMENT);

    uint32_t target = col->type == 10 ? g->register_packed :
                      col->type == 17 ? g->register_string : g->lookup_packed;
    const d2r_target *entry = d2r_find_target(target);
    if (!entry || !entry->fn) return fail(b, D2R_EXCEL_GUEST_BINDING);
    uint32_t code = col->type == 17 ? 0 : packed(cell);
    if (col->type == 10 && *value != code)
        return fail(b, D2R_EXCEL_GUEST_ARGUMENT);
    uint32_t n = 0;
    if (col->type == 17) {
        while (n < g->scratch_size && cell[n]) ++n;
        if (n == g->scratch_size) return fail(b, D2R_EXCEL_GUEST_RANGE);
        ++n; /* Copy full string and NUL; normalization belongs to guest. */
    }
    uint32_t nargs = col->type == 10 ? 2 : col->type == 17 ? 0 : 3;
    uint32_t esp = (uint32_t)d2r_reg_get(cpu, D2R_REG_ESP, 4);
    uint32_t frame = 4 * (nargs + 1);
    if (esp > g->stack_high || esp < g->stack_low ||
        esp - g->stack_low < frame ||
        !d2r_mem_can_access(b->memory, esp - frame, frame,
                            D2R_PROT_READ | D2R_PROT_WRITE) ||
        !d2r_mem_can_access(b->memory, col->link, 4, D2R_PROT_READ) ||
        (n && !d2r_mem_can_access(b->memory, g->scratch, g->scratch_size,
                                 D2R_PROT_READ | D2R_PROT_WRITE)))
        return fail(b, D2R_EXCEL_GUEST_RANGE);
    /* This is a live slot read on EVERY call, never a retained object. */
    uint32_t object = d2r_load32(b->memory, col->link, target);
    if (!object || !d2r_mem_can_access(b->memory, object, 16,
                                       D2R_PROT_READ | D2R_PROT_WRITE) ||
        overlap(object, 16, g->scratch, g->scratch_size) ||
        overlap(object, 16, g->stack_low, g->stack_high - g->stack_low) ||
        overlap(object, 16, g->packed_slot, 4) ||
        overlap(object, 16, g->string_slot, 4))
        return fail(b, D2R_EXCEL_GUEST_RANGE);

    uint8_t saved[D2R_REG_FILE_SIZE];
    memcpy(saved, cpu->reg, sizeof saved);
    b->active = 1;
    if (n) {
        d2r_storebuf(b->memory, g->scratch, cell, n, target);
        d2r_reg_put(cpu, D2R_REG_ECX, 4, object);
        d2r_reg_put(cpu, D2R_REG_EDX, 4, g->scratch);
    }
    uint32_t args[3] = {object, code, 1}, eax = 0;
    b->entered = 1;
    d2r_guest_outcome outcome = d2r_call_guest_ex(cpu, target, args, nargs, &eax);
    memcpy(cpu->reg, saved, sizeof saved);
    b->active = 0;
    /* Stop always dominates the diagnostic latch, including nested rejection. */
    if (outcome == D2R_GUEST_STOPPED) b->status = D2R_EXCEL_GUEST_STOPPED;
    if (b->status != D2R_EXCEL_GUEST_OK) return -1;
    if (col->type != 10) *value = eax;
    return 0;
}

static int register_link(void *ctx, const d2r_excel_column *col, uint32_t row,
                         const char *cell, uint32_t *value) {
    (void)row;
    return invoke(ctx, col, cell, value, 1);
}

static int resolve_link(void *ctx, const d2r_excel_column *col,
                        const char *cell, uint32_t *value) {
    return invoke(ctx, col, cell, value, 0);
}

d2r_excel_guest_callbacks *d2r_excel_guest_callbacks_create(
        const d2r_excel_guest_config *g) {
    if (!g || !g->cpu || !g->cpu->mem || !g->cpu->session ||
        g->cpu->mem != d2r_dispatch_memory() ||
        !g->packed_slot || !g->string_slot ||
        !g->register_packed || !g->register_string || !g->lookup_packed ||
        g->register_packed == g->register_string ||
        g->register_packed == g->lookup_packed ||
        g->register_string == g->lookup_packed ||
        !g->scratch || !g->scratch_size || g->scratch_size > 65536 ||
        g->stack_low >= g->stack_high ||
        overlap(g->packed_slot, 4, g->string_slot, 4) ||
        overlap(g->scratch, g->scratch_size, g->packed_slot, 4) ||
        overlap(g->scratch, g->scratch_size, g->string_slot, 4) ||
        overlap(g->scratch, g->scratch_size, g->stack_low, g->stack_high - g->stack_low) ||
        overlap(g->packed_slot, 4, g->stack_low, g->stack_high - g->stack_low) ||
        overlap(g->string_slot, 4, g->stack_low, g->stack_high - g->stack_low) ||
        !d2r_mem_can_access(g->cpu->mem, g->packed_slot, 4, D2R_PROT_READ) ||
        !d2r_mem_can_access(g->cpu->mem, g->string_slot, 4, D2R_PROT_READ) ||
        !d2r_mem_can_access(g->cpu->mem, g->scratch, g->scratch_size,
                            D2R_PROT_READ | D2R_PROT_WRITE)) return NULL;
    d2r_excel_guest_callbacks *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->config = *g;
    b->memory = g->cpu->mem;
    b->session = g->cpu->session;
    b->callbacks = (d2r_excel_callbacks){b, register_link, resolve_link, NULL, NULL};
    return b;
}

void d2r_excel_guest_callbacks_destroy(d2r_excel_guest_callbacks *b) { free(b); }

const d2r_excel_callbacks *d2r_excel_guest_callbacks_table(
        const d2r_excel_guest_callbacks *b) { return b ? &b->callbacks : NULL; }

d2r_excel_guest_status d2r_excel_guest_callbacks_status(
        const d2r_excel_guest_callbacks *b) {
    return b ? b->status : D2R_EXCEL_GUEST_ARGUMENT;
}

int d2r_excel_guest_callbacks_entered(const d2r_excel_guest_callbacks *b) {
    return b && b->entered;
}
