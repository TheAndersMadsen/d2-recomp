#include "d2r/seh.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

typedef struct fixture {
    d2r_memory *mem;
    d2r_seh_scope scope;
    uint32_t calls[8], levels[8];
    unsigned count;
    int fail, nested;
} fixture;

static void entry(fixture *f, uint32_t i, uint32_t parent,
                  uint32_t filter, uint32_t handler) {
    uint32_t a = f->scope.entries + i * 12;
    d2r_store32(f->mem, a, parent, 0);
    d2r_store32(f->mem, a + 4, filter, 0);
    d2r_store32(f->mem, a + 8, handler, 0);
}
static int cleanup(void *user, uint32_t handler, uint32_t frame, uint32_t ebp) {
    fixture *f = user;
    assert(frame == 0x800 && ebp == 0x900);
    assert(f->count < 8);
    f->calls[f->count] = handler;
    f->levels[f->count++] = d2r_load32(f->mem, f->scope.level, 0);
    if (f->nested && handler == 0x303) {
        f->nested = 0;
        assert(d2r_seh_local_unwind(f->mem, &f->scope, f->scope.end,
                                   cleanup, f) == D2R_SEH_OK);
    }
    return f->fail;
}
static void reset(fixture *f, uint32_t end) {
    f->scope = (d2r_seh_scope){0x100, 3, 0x800, end, 0x800, 0x900};
    f->count = 0;
    f->fail = f->nested = 0;
    entry(f, 0, end, 0, 0x101);
    entry(f, 1, 0, 0x202, 0x212); /* except scope: never invoke on unwind */
    entry(f, 2, 1, 0, 0x303);
    d2r_store32(f->mem, f->scope.level, 2, 0);
}
static d2r_seh_result unwind(fixture *f, uint32_t target) {
    return d2r_seh_local_unwind(f->mem, &f->scope, target, cleanup, f);
}
static void invalid(fixture *f, uint32_t target) {
    uint32_t before = d2r_load32(f->mem, f->scope.level, 0);
    assert(unwind(f, target) == D2R_SEH_INVALID);
    assert(f->count == 0);
    assert(d2r_load32(f->mem, f->scope.level, 0) == before);
}
static void suite(fixture *f, uint32_t end) {
    reset(f, end);
    assert(unwind(f, end) == D2R_SEH_OK);
    assert(f->count == 2 && f->calls[0] == 0x303 && f->calls[1] == 0x101);
    assert(f->levels[0] == 1 && f->levels[1] == end);
    assert(unwind(f, end) == D2R_SEH_OK && f->count == 2);
    reset(f, end);
    assert(unwind(f, 1) == D2R_SEH_OK && f->count == 1);
    assert(d2r_load32(f->mem, f->scope.level, 0) == 1);
    assert(unwind(f, end) == D2R_SEH_OK && f->count == 2);
    reset(f, end);
    assert(unwind(f, 2) == D2R_SEH_OK && f->count == 0);
    reset(f, end);
    f->fail = 1;
    assert(unwind(f, end) == D2R_SEH_CALLBACK_FAILED);
    assert(f->count == 1 && d2r_load32(f->mem, f->scope.level, 0) == 1);
    f->fail = 0;
    assert(unwind(f, end) == D2R_SEH_OK && f->count == 2);
    reset(f, end);
    f->nested = 1;
    assert(unwind(f, end) == D2R_SEH_STATE_CHANGED);
    assert(f->count == 2 && f->calls[1] == 0x101);
    assert(d2r_load32(f->mem, f->scope.level, 0) == end);
    reset(f, end);
    entry(f, 0, 2, 0, 0x101); /* cycle below a valid inner cleanup */
    invalid(f, end);
    reset(f, end);
    entry(f, 1, end, 0x202, 0x212);
    invalid(f, 0); /* target exists but is not an ancestor */
    reset(f, end);
    entry(f, 0, 7, 0, 0x101);
    invalid(f, end);
    reset(f, end);
    entry(f, 0, end, 0, 0);
    invalid(f, end);
    reset(f, end);
    invalid(f, end == D2R_SEH_END3 ? D2R_SEH_END4 : D2R_SEH_END3);
    assert(d2r_seh_local_unwind(f->mem, &f->scope, end, NULL, NULL)
           == D2R_SEH_INVALID);
    assert(f->count == 0 && d2r_load32(f->mem, f->scope.level, 0) == 2);
    reset(f, end);
    /* The scope graph, not numeric index order, controls traversal. */
    entry(f, 0, 1, 0, 0x101);
    entry(f, 1, end, 0x202, 0x212);
    entry(f, 2, 0, 0, 0x303);
    assert(unwind(f, end) == D2R_SEH_OK && f->count == 2);
}
static void trap(const d2r_trap_info *info, void *user) {
    assert(info->is_write);
    ++*(int *)user;
}
typedef struct dispatch_fixture {
    d2r_memory *mem;
    d2r_seh_chain chain;
    uint32_t dispositions[3], frames[3], handlers[3];
    unsigned calls, resumes;
    uint32_t resumed_frame, mutation;
    int fail, escape, omit_disposition;
    unsigned descriptor_mutation;
} dispatch_fixture;
static jmp_buf resume_jump;
static void chain_reset(dispatch_fixture *f, d2r_memory *mem) {
    memset(f, 0, sizeof *f);
    f->mem = mem;
    f->chain = (d2r_seh_chain){0x40, 0x1000, 0x2000, 3, 0};
    d2r_store32(mem, 0x40, 0x1100, 0);
    for (uint32_t i = 0; i < 3; ++i) {
        d2r_store32(mem, 0x1100 + i * 16,
                    i == 2 ? D2R_SEH_CHAIN_END : 0x1110 + i * 16, 0);
        d2r_store32(mem, 0x1104 + i * 16, 0x5000 + i, 0);
        f->dispositions[i] = D2R_SEH_CONTINUE_SEARCH;
    }
}
static int chain_handler(void *user, uint32_t handler, uint32_t frame,
                          uint32_t *disposition) {
    dispatch_fixture *f = user;
    assert(f->calls < 3);
    f->frames[f->calls] = frame;
    f->handlers[f->calls] = handler;
    if (!f->omit_disposition) *disposition = f->dispositions[f->calls];
    ++f->calls;
    if (f->mutation) d2r_store32(f->mem, f->mutation, 0, 0);
    switch (f->descriptor_mutation) {
    case 1: f->chain.flags = 0; break;
    case 2: f->chain.head = 0x3000; break;
    case 3: f->chain.stack_low += 4; break;
    case 4: f->chain.stack_high -= 4; break;
    case 5: --f->chain.max_frames; break;
    default: break;
    }
    return f->fail;
}
static void chain_resume(void *user, uint32_t frame) {
    dispatch_fixture *f = user;
    ++f->resumes;
    f->resumed_frame = frame;
    if (f->escape) longjmp(resume_jump, 1);
}
static d2r_seh_result dispatch(dispatch_fixture *f) {
    return d2r_seh_dispatch(f->mem, &f->chain, chain_handler, chain_resume, f);
}
static void reject_chain(dispatch_fixture *f, d2r_seh_result result) {
    d2r_seh_result actual = dispatch(f);
    if (actual != result) fprintf(stderr, "chain head=%x bounds=%x/%llx limit=%u: actual=%d expected=%d\n", f->chain.head, f->chain.stack_low, (unsigned long long)f->chain.stack_high, f->chain.max_frames, actual, result);
    assert(actual == result);
    assert(!f->calls && !f->resumes);
}
/* f belongs to the caller; no modified automatic object in the activation
 * containing setjmp is read after longjmp. This only proves callback escape. */
static void escape_dispatch(dispatch_fixture *f) {
    if (setjmp(resume_jump) == 0) {
        (void)dispatch(f);
        assert(0 && "successful synthetic resume must abandon dispatch");
    }
}
static void chain_suite(d2r_memory *mem) {
    dispatch_fixture f;
    chain_reset(&f, mem);
    assert(dispatch(&f) == D2R_SEH_UNHANDLED && f.calls == 3 && !f.resumes);
    for (unsigned i = 0; i < 3; ++i) {
        assert(f.frames[i] == 0x1100 + i * 16 && f.handlers[i] == 0x5000 + i);
        assert(d2r_load32(mem, 0x1100 + i * 16, 0) ==
               (i == 2 ? D2R_SEH_CHAIN_END : 0x1110 + i * 16));
    }
    assert(d2r_load32(mem, 0x40, 0) == 0x1100);
    chain_reset(&f, mem);
    d2r_store32(mem, 0x40, D2R_SEH_CHAIN_END, 0);
    reject_chain(&f, D2R_SEH_UNHANDLED);
    chain_reset(&f, mem);
    f.dispositions[1] = D2R_SEH_CONTINUE_EXECUTION;
    assert(dispatch(&f) == D2R_SEH_RESUME_RETURNED);
    assert(f.calls == 2 && f.resumes == 1 && f.resumed_frame == 0x1110);
    chain_reset(&f, mem);
    f.dispositions[0] = D2R_SEH_CONTINUE_EXECUTION;
    f.escape = 1;
    escape_dispatch(&f);
    assert(f.calls == 1 && f.resumes == 1 && f.resumed_frame == 0x1100);
    chain_reset(&f, mem);
    f.chain.flags = D2R_SEH_FLAG_NONCONTINUABLE;
    f.dispositions[1] = D2R_SEH_CONTINUE_EXECUTION;
    assert(dispatch(&f) == D2R_SEH_NONCONTINUABLE && f.calls == 2 && !f.resumes);
    chain_reset(&f, mem);
    f.chain.flags = D2R_SEH_FLAG_NONCONTINUABLE;
    assert(dispatch(&f) == D2R_SEH_UNHANDLED && f.calls == 3);
    for (uint32_t disposition = 2; disposition <= 4; ++disposition) {
        chain_reset(&f, mem);
        f.dispositions[0] = disposition;
        assert(dispatch(&f) == (disposition < 4 ? D2R_SEH_UNSUPPORTED :
                                                 D2R_SEH_BAD_DISPOSITION));
        assert(f.calls == 1 && !f.resumes);
    }
    chain_reset(&f, mem);
    f.dispositions[0] = UINT32_MAX; /* filter -1 is not ContinueExecution */
    assert(dispatch(&f) == D2R_SEH_BAD_DISPOSITION && f.calls == 1);
    chain_reset(&f, mem);
    f.omit_disposition = 1;
    assert(dispatch(&f) == D2R_SEH_BAD_DISPOSITION && f.calls == 1);
    chain_reset(&f, mem);
    f.fail = 1;
    f.dispositions[0] = D2R_SEH_CONTINUE_EXECUTION;
    assert(dispatch(&f) == D2R_SEH_CALLBACK_FAILED && f.calls == 1 && !f.resumes);
    const uint32_t mutations[] = {0x40, 0x1100, 0x1124};
    for (unsigned i = 0; i < sizeof mutations / sizeof *mutations; ++i) {
        chain_reset(&f, mem);
        f.mutation = mutations[i];
        f.dispositions[0] = D2R_SEH_CONTINUE_EXECUTION;
        assert(dispatch(&f) == D2R_SEH_STATE_CHANGED && f.calls == 1 && !f.resumes);
        assert(d2r_load32(mem, mutations[i], 0) == 0); /* no rollback */
    }
    chain_reset(&f, mem);
    d2r_store32(mem, 0x1120, 0x1100, 0); /* cycle past two valid handlers */
    reject_chain(&f, D2R_SEH_INVALID);
    chain_reset(&f, mem);
    d2r_store32(mem, 0x1124, 0, 0); /* bad outer handler preflight */
    reject_chain(&f, D2R_SEH_INVALID);
    chain_reset(&f, mem);
    f.chain.max_frames = 2;
    reject_chain(&f, D2R_SEH_INVALID);
    f.chain.max_frames = 0;
    reject_chain(&f, D2R_SEH_INVALID);
    f.chain.max_frames = D2R_SEH_MAX_FRAMES + 1;
    reject_chain(&f, D2R_SEH_INVALID);
    const uint32_t bad_heads[] = {0, 0x1001, 0x1ffc, 0xfffffffc};
    for (unsigned i = 0; i < sizeof bad_heads / sizeof *bad_heads; ++i) {
        chain_reset(&f, mem);
        d2r_store32(mem, 0x40, bad_heads[i], 0);
        reject_chain(&f, D2R_SEH_INVALID);
    }
    chain_reset(&f, mem);
    d2r_store32(mem, 0x1100, 0x1104, 0); /* overlapping registrations */
    reject_chain(&f, D2R_SEH_INVALID);
    chain_reset(&f, mem);
    f.chain.head = 0x1100; /* head slot overlaps an outer registration */
    d2r_store32(mem, 0x1120, 0x1100, 0);
    reject_chain(&f, D2R_SEH_INVALID);
    chain_reset(&f, mem);
    f.chain.stack_high = UINT64_C(0x100000000);
    d2r_store32(mem, 0x40, 0xfffffffc, 0);
    reject_chain(&f, D2R_SEH_INVALID); /* record extent wraps guest space */
    chain_reset(&f, mem);
    f.chain.head = UINT32_MAX;
    reject_chain(&f, D2R_SEH_INVALID);
    f.chain.head = 0x3000;
    reject_chain(&f, D2R_SEH_MEMORY);
    chain_reset(&f, mem);
    f.chain.stack_high = 0x4000;
    f.chain.max_frames = 4;
    d2r_store32(mem, 0x1120, 0x3000, 0);
    reject_chain(&f, D2R_SEH_MEMORY);
    chain_reset(&f, mem);
    f.chain.stack_high = UINT64_C(0x100000001);
    reject_chain(&f, D2R_SEH_INVALID);
    f.chain.stack_high = f.chain.stack_low;
    reject_chain(&f, D2R_SEH_INVALID);
    /* Adapter descriptor edits must stop both search and resume, even when
     * the changed bounds still contain every registration. */
    for (unsigned mutation = 1; mutation <= 5; ++mutation) {
        for (unsigned decision = 0; decision <= 1; ++decision) {
            chain_reset(&f, mem);
            f.chain.flags = D2R_SEH_FLAG_NONCONTINUABLE;
            f.descriptor_mutation = mutation;
            f.dispositions[0] = decision;
            assert(dispatch(&f) == D2R_SEH_STATE_CHANGED);
            assert(f.calls == 1 && !f.resumes);
            assert(d2r_load32(mem, 0x40, 0) == 0x1100);
            if (mutation == 1) assert(f.chain.flags == 0); /* no rollback */
            if (mutation == 2) assert(f.chain.head == 0x3000);
        }
    }
    chain_reset(&f, mem);
    f.descriptor_mutation = 1;
    f.chain.flags = D2R_SEH_FLAG_NONCONTINUABLE;
    f.fail = 1;
    assert(dispatch(&f) == D2R_SEH_CALLBACK_FAILED);
    assert(f.calls == 1 && !f.resumes); /* callback failure retains priority */
    chain_reset(&f, mem);
    f.chain.flags = 2; /* unwind input is outside first-pass contract */
    reject_chain(&f, D2R_SEH_UNSUPPORTED);
    assert(d2r_seh_dispatch(NULL, &f.chain, chain_handler, chain_resume, &f)
           == D2R_SEH_INVALID);
    assert(d2r_seh_dispatch(mem, NULL, chain_handler, chain_resume, &f)
           == D2R_SEH_INVALID);
    assert(d2r_seh_dispatch(mem, &f.chain, NULL, chain_resume, &f)
           == D2R_SEH_INVALID);
    assert(d2r_seh_dispatch(mem, &f.chain, chain_handler, NULL, &f)
           == D2R_SEH_INVALID);
}

int main(void) {
    fixture f;
    memset(&f, 0, sizeof f);
    f.mem = d2r_mem_create_flat(0x2000);
    assert(f.mem);
    chain_suite(f.mem);
    suite(&f, D2R_SEH_END3);
    suite(&f, D2R_SEH_END4);
    reset(&f, D2R_SEH_END4);
    f.scope.entries = UINT32_MAX - 4;
    invalid(&f, f.scope.end);
    f.scope.entries = f.scope.level;
    invalid(&f, f.scope.end);
    f.scope.entries = 0x1ff0;
    assert(unwind(&f, f.scope.end) == D2R_SEH_MEMORY && !f.count);
    f.scope.level = UINT32_MAX;
    assert(unwind(&f, f.scope.end) == D2R_SEH_INVALID);
    reset(&f, D2R_SEH_END4);
    f.scope.count = D2R_SEH_MAX_SCOPES + 1;
    invalid(&f, f.scope.end);
    assert(d2r_mem_destroy(f.mem) == 0);
    f.mem = d2r_mem_reserve();
    assert(f.mem);
    assert(d2r_mem_map(f.mem, 0, 0x2000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    chain_suite(f.mem);
    suite(&f, D2R_SEH_END3);
    suite(&f, D2R_SEH_END4);
    reset(&f, D2R_SEH_END4);
    dispatch_fixture chain;
    chain_reset(&chain, f.mem);
    assert(d2r_mem_protect(f.mem, 0x1000, 0x1000, D2R_PROT_READ) == 0);
    int traps = 0;
    d2r_mem_set_trap(f.mem, trap, &traps);
    assert(d2r_mem_protect(f.mem, 0, 0x1000, D2R_PROT_READ) == 0);
    assert(dispatch(&chain) == D2R_SEH_UNHANDLED && chain.calls == 3);
    assert(!traps);
    assert(unwind(&f, f.scope.end) == D2R_SEH_MEMORY);
    assert(traps == 1 && !f.count && d2r_load32(f.mem, f.scope.level, 0) == 2);
    assert(d2r_mem_destroy(f.mem) == 0);
    puts("runtime seh: PASS (EH3/EH4 scope order, target exclusion, preadvance, reentry, invalid paths, memory; chain search, disposition/resume gates, malformed chain, mutation, descriptor stability; flat + arena)");
    return 0;
}
