/* Authored memory admission and explicit host catches; no guest continuation. */
#include "d2r/cpu.h"
#include "d2r/seh_activation.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

static d2r_cpu cpu;
static d2r_memory *mem;
static d2r_seh_activation_registry registry;
static d2r_seh_activation_token parent, children[2];
static d2r_seh_recovery_mark mark;
static d2r_mem_recovery_token token;
static jmp_buf destination;
static unsigned calls, replacements, after, escapes, retire_calls;
static int catch_live, fail_retire, mutate, recursive;
static d2r_trap_info last;
#define OK D2R_SEH_ACTIVATION_OK
#define STALE D2R_SEH_ACTIVATION_STALE

static void valid(d2r_seh_activation_token owner, int result) {
    assert((int)d2r_seh_activation_validate(&registry, &cpu, owner, 0x800) == result);
}
static int participate(void *user, d2r_mem_recovery_action action) {
    assert(user == &mark);
    if (!catch_live || cpu.mem != mem) return -1;
    if (action == D2R_MEM_RECOVERY_PROBE) return 0;
    if (action == D2R_MEM_RECOVERY_RETIRE && fail_retire) return -1;
    int rc = action == D2R_MEM_RECOVERY_CLOSE
        ? d2r_seh_recovery_close(&registry, &cpu, mark)
        : d2r_seh_recovery_retire(&registry, &cpu, mark);
    if (rc != OK) return -1;
    if (action == D2R_MEM_RECOVERY_RETIRE) ++retire_calls;
    catch_live = 0;
    return 0;
}
static void replacement(const d2r_trap_info *info, void *user) {
    (void)info; (void)user; ++replacements;
}
static void trap(const d2r_trap_info *info, void *user) {
    assert(user == &registry);
    last = *info;
    ++calls;
    if (mutate) d2r_mem_set_trap(mem, replacement, NULL);
    if (recursive) (void)d2r_load8(mem, 0x3000, 0);
    if (escapes) longjmp(destination, 1);
}
static void boundary(void) {
    assert(d2r_seh_recovery_mark_current(&registry, &cpu, &mark) == OK);
    catch_live = 1;
}
static void admit(void) {
    boundary();
    assert(d2r_mem_recovery_begin(mem, trap, &registry, participate, &mark, &token) == 0);
    assert(d2r_mem_recovery_ready(mem, token));
}
static void owners_enter(void) {
    assert(d2r_mem_recovery_ready(mem, token));
    assert(d2r_seh_activation_enter(&registry, &cpu, &parent, 0x100, 0x1000, &children[0]) == OK);
    assert(d2r_mem_recovery_ready(mem, token));
    assert(d2r_seh_activation_enter(&registry, &cpu, &children[0], 0x100, 0x1000, &children[1]) == OK);
}
static void escaped(int admitted) {
    if (admitted) admit(); else boundary();
    escapes = 1;
    if (setjmp(destination) == 0) {
        if (admitted) owners_enter();
        else {
            assert(d2r_seh_activation_enter(&registry, &cpu, &parent, 0x100, 0x1000, &children[0]) == OK);
            assert(d2r_seh_activation_enter(&registry, &cpu, &children[0], 0x100, 0x1000, &children[1]) == OK);
        }
        (void)d2r_load32(mem, 0x3000, 0x4567);
        ++after;
        assert(!"must escape");
    }
    escapes = 0;
    if (admitted) {
        /* No CPU/registry reuse before catch retirement. Missing catch cannot
         * admit another wrapper or silently close/free the pending scope. */
        assert(!d2r_mem_recovery_ready(mem, token));
        assert(d2r_mem_recovery_close(mem, token) == -1);
        assert(d2r_mem_destroy(mem) == -1);
        fail_retire = 1;
        assert(d2r_mem_recovery_recover(mem, token) == -1);
        assert(!d2r_mem_recovery_ready(mem, token));
        fail_retire = 0;
        assert(d2r_mem_recovery_recover(mem, token) == 0);
        assert(d2r_mem_recovery_recover(mem, token) == -1);
    } else {
        /* Deliberately unsupported legacy path retains the original objection. */
        valid(children[0], OK); valid(children[1], OK);
        assert(participate(&mark, D2R_MEM_RECOVERY_RETIRE) == 0);
    }
    valid(parent, OK); valid(children[0], STALE); valid(children[1], STALE);
    assert(after == 0 && registry.depth == 1);
}
static void admission(void) {
    d2r_mem_recovery_token untouched = {NULL, 123}, old;
    assert(!d2r_mem_recovery_ready(mem, untouched));
    boundary();
    assert(d2r_mem_recovery_begin(mem, replacement, &registry, participate, &mark, &untouched) == -1);
    assert(d2r_mem_recovery_begin(mem, trap, NULL, participate, &mark, &untouched) == -1);
    assert(d2r_mem_recovery_begin(mem, trap, &registry, NULL, &mark, &untouched) == -1);
    assert(d2r_mem_recovery_begin(mem, NULL, &registry, participate, &mark, &untouched) == -1);
    catch_live = 0;
    assert(d2r_mem_recovery_begin(mem, trap, &registry, participate, &mark, &untouched) == -1);
    assert(untouched.memory == NULL && untouched.generation == 123);
    catch_live = 1;
    assert(d2r_mem_recovery_begin(mem, trap, &registry, participate, &mark, &token) == 0);
    old = token;
    assert(d2r_mem_recovery_begin(mem, trap, &registry, participate, &mark, &untouched) == -1);
    assert(d2r_mem_recovery_close(mem, untouched) == -1);
    assert(d2r_mem_recovery_recover(NULL, token) == -1);
    d2r_memory *foreign = d2r_mem_create_flat(16);
    assert(foreign && !d2r_mem_recovery_ready(foreign, token));
    assert(d2r_mem_recovery_close(foreign, token) == -1);
    cpu.mem = foreign;
    assert(!d2r_mem_recovery_ready(mem, token));
    cpu.mem = mem;
    assert(d2r_mem_destroy(foreign) == 0);
    assert(d2r_mem_destroy(mem) == -1);
    assert(d2r_mem_try_set_trap(mem, replacement, NULL) == -1);
    assert(!d2r_mem_recovery_ready(mem, token));
    assert(d2r_mem_recovery_close(mem, token) == 0);
    assert(!d2r_mem_recovery_ready(mem, old));
    admit();
    assert(token.generation > old.generation);
    assert(d2r_mem_recovery_close(mem, old) == -1);
    /* The void legacy setter must not bypass the freeze. */
    d2r_mem_set_trap(mem, replacement, NULL);
    assert(!d2r_mem_recovery_ready(mem, token));
    assert(d2r_mem_recovery_close(mem, token) == 0);
    admit();
    owners_enter();
    assert(d2r_mem_recovery_close(mem, token) == -1);
    assert(d2r_mem_recovery_recover(mem, token) == 0);
    valid(parent, OK); valid(children[0], STALE); valid(children[1], STALE);
    assert(replacements == 0);
    puts("memory admission: PASS (exact pair, declared catch, binding, mutation rejection, destroy lock, stale/foreign tokens, retry)");
}
static void returning(void) {
    admit(); owners_enter();
    unsigned before = calls;
    assert(d2r_load32(mem, 0x3000, 0x4567) == 0);
    assert(calls == before + 1 && last.addr == 0x3000 && last.pc == 0x4567 && last.width == 4 && !last.is_write);
    assert(d2r_mem_recovery_ready(mem, token));
    valid(children[0], OK); valid(children[1], OK);
    assert(d2r_seh_activation_leave(&registry, &cpu, children[1]) == OK);
    assert(d2r_seh_activation_leave(&registry, &cpu, children[0]) == OK);
    assert(d2r_mem_recovery_close(mem, token) == 0);
    /* Mutation inside a returning callback rejects future owner admission. */
    admit(); mutate = 1;
    (void)d2r_load8(mem, 0x3000, 0);
    mutate = 0;
    assert(!d2r_mem_recovery_ready(mem, token));
    assert(d2r_mem_recovery_close(mem, token) == 0);
    puts("memory returns: PASS (owners remain live, normal epilogues, callback mutation latched)");
}
static void permissions(void) {
    assert(d2r_mem_is_arena(mem));
    assert(d2r_mem_map(mem, 0x1000, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store32(mem, 0x1000, 0xaabbccdd, 0);
    assert(d2r_mem_protect(mem, 0x1000, 0x1000, D2R_PROT_READ) == 0);
    admit();
    unsigned before = calls;
    d2r_store32(mem, 0x1000, 1, 5);
    assert(calls == before + 1 && last.is_write && last.pc == 5);
    assert(d2r_load32(mem, 0x1000, 0) == 0xaabbccdd);
    assert(d2r_load32(mem, 0x1ffe, 6) == 0); /* straddles guard */
    assert(calls == before + 2 && last.width == 4);
    assert(d2r_load32(mem, UINT32_MAX - 1, 7) == 0);
    assert(calls == before + 3);
    assert(!d2r_mem_can_access(mem, 0x1000, 4, D2R_PROT_WRITE));
    assert(!d2r_mem_host_ptr(mem, 0x1ffe, 4));
    assert(calls == before + 3); /* nontrapping queries */
    assert(d2r_mem_protect(mem, 0x1000, 0x1000, D2R_PROT_WRITE) == 0);
    assert(d2r_load8(mem, 0x1000, 8) == 0);
    assert(calls == before + 4);
    d2r_store8(mem, 0x1000, 0x5a, 0);
    assert(d2r_mem_protect(mem, 0x1000, 0x1000, D2R_PROT_READ) == 0);
    assert(d2r_load8(mem, 0x1000, 0) == 0x5a);
    assert(d2r_mem_unmap(mem, 0x1000, 0x1000) == 0);
    (void)d2r_load8(mem, 0x1000, 0);
    assert(calls == before + 5);
    assert(d2r_mem_recovery_close(mem, token) == 0);
    puts("memory permissions: PASS (guard, straddle, wrap, read-only, write-only, unmap, nontrapping queries)");
}
int main(int argc, char **argv) {
    mem = d2r_mem_create_flat(0x1000); assert(mem);
    d2r_cpu_init(&cpu, mem);
    assert(d2r_seh_activation_init(&registry, &cpu, 0x100, 0x1000) == OK);
    assert(d2r_seh_activation_enter(&registry, &cpu, NULL, 0x100, 0x1000, &parent) == OK);
    d2r_mem_set_trap(mem, trap, &registry);
    if (argc > 1) {
        admit();
        if (!strcmp(argv[1], "poison")) d2r_mem_set_trap(mem, replacement, NULL);
        else if (!strcmp(argv[1], "probe")) catch_live = 0;
        else if (!strcmp(argv[1], "recursive")) recursive = 1;
        else if (!strcmp(argv[1], "pending")) {
            escapes = 1;
            if (setjmp(destination) == 0) (void)d2r_load8(mem, 0x3000, 0);
            escapes = 0;
        } else return 2;
        (void)d2r_load8(mem, 0x3000, 0);
        return 3; /* Invalid scope must abort rather than call/reuse trap. */
    }
    admission(); returning(); escaped(0); escaped(1);
    puts("memory escape: PASS (legacy negative retains two owners; admitted catch retires two, preserves parent; no abandoned return)");
    assert(d2r_mem_destroy(mem) == 0);
    mem = d2r_mem_reserve(); assert(mem); cpu.mem = mem;
    d2r_mem_set_trap(mem, trap, &registry);
    permissions(); escaped(1);
    assert(d2r_mem_destroy(mem) == 0);
    assert(d2r_seh_activation_leave(&registry, &cpu, parent) == OK);
    assert(retire_calls == 4 && replacements == 0);
    puts("memory recovery: PASS (flat and arena; no guest resume)");
    return 0;
}
