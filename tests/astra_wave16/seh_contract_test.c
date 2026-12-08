/* Independent helper-contract tests. The context/owner adapter below is a
 * deliberately authored fixture, NOT production CPU/landing-pad integration. */
#include "d2r/seh.h"
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HEAD = 0x40, INNER = 0x1200, OUTER = 0x1300,
       LEVEL = 0x80, TABLE = 0x200, TARGET = 0x5004 };
typedef struct context {
    unsigned cpu, stack, activation;
    uint32_t eip, esp, eax, flags;
    int live;
} context;
typedef struct fixture {
    d2r_memory *mem;
    d2r_seh_chain chain;
    context saved, observed;
    jmp_buf escape;
    unsigned calls, resumes, rejected, after_dispatch, cleanups;
    uint32_t selecting_frame, mutation, disposition;
    int fail_handler, omit_disposition, escape_resume, invalidate;
} fixture;

static void put(fixture *f, uint32_t addr, uint32_t value) {
    d2r_store32(f->mem, addr, value, 0);
}
static uint32_t get(fixture *f, uint32_t addr) {
    return d2r_load32(f->mem, addr, 0);
}
static void reset(fixture *f, d2r_memory *mem) {
    memset(f, 0, sizeof *f);
    f->mem = mem;
    f->chain = (d2r_seh_chain){HEAD, 0x1000, 0x2000, 2, 0};
    /* Activation 9 is the faulting child; OUTER selects continuation. */
    f->saved = (context){1, 2, 9, TARGET, 0x1100, 7, 0x202, 1};
    f->disposition = D2R_SEH_CONTINUE_EXECUTION;
    put(f, HEAD, INNER);
    put(f, INNER, OUTER); put(f, INNER + 4, 0x6000);
    put(f, OUTER, D2R_SEH_CHAIN_END); put(f, OUTER + 4, 0x6010);
    put(f, LEVEL, 1);
    put(f, 0x1100, 0x7777); /* authored guest return-stack canary */
}
static void invalidate_context(fixture *f) {
    switch (f->invalidate) {
    case 0: break;
    case 1: f->saved.cpu = 3; break;
    case 2: f->saved.stack = 3; break;
    case 3: f->saved.activation = 8; break; /* stale recursive instance */
    case 4: f->saved.live = 0; break;
    case 5: f->saved.eip = TARGET + 1; break; /* absent native target */
    case 6: f->saved.esp = 0x2000; break;
    default: assert(0);
    }
}
static int handler(void *user, uint32_t target, uint32_t frame,
                   uint32_t *disposition) {
    fixture *f = user;
    assert(f && f->calls < 2);
    assert(frame == (f->calls == 0 ? INNER : OUTER));
    assert(target == (f->calls == 0 ? 0x6000u : 0x6010u));
    ++f->calls;
    if (!f->omit_disposition)
        *disposition = f->calls == 1 ? D2R_SEH_CONTINUE_SEARCH : f->disposition;
    if (f->calls == 2) {
        f->saved.eax = 0x1234; /* handler-modified context survives the seam */
        invalidate_context(f);
        if (f->mutation) put(f, f->mutation, 0);
    }
    return f->fail_handler;
}
static void resume(void *user, uint32_t frame) {
    fixture *f = user;
    ++f->resumes;
    f->selecting_frame = frame;
    assert(frame == OUTER); /* not saved.activation or saved.esp */
    f->observed = f->saved;
    /* Validation belongs to this test adapter. The helper cannot see it. */
    if (f->saved.cpu != 1 || f->saved.stack != 2 ||
        f->saved.activation != 9 || !f->saved.live ||
        f->saved.eip != TARGET || f->saved.esp < 0x1000 ||
        f->saved.esp >= 0x2000) {
        ++f->rejected;
        return;
    }
    if (f->escape_resume) longjmp(f->escape, 1);
}
static d2r_seh_result dispatch(fixture *f) {
    return d2r_seh_dispatch(f->mem, &f->chain, handler, resume, f);
}
static void unchanged(fixture *f) {
    assert(get(f, HEAD) == INNER && get(f, INNER) == OUTER);
    assert(get(f, OUTER) == D2R_SEH_CHAIN_END);
    assert(get(f, LEVEL) == 1 && get(f, 0x1100) == 0x7777);
}
/* Fixture is heap allocated by main. Neither it nor the jump buffer is an
 * automatic object of this live setjmp activation; f itself is unchanged. */
static void escape_dispatch(fixture *f) {
    if (setjmp(f->escape) == 0) {
        (void)dispatch(f);
        ++f->after_dispatch;
        assert(0 && "resume must abandon the dispatch call");
    }
}
static void dispatch_suite(fixture *f, d2r_memory *mem) {
    reset(f, mem);
    assert(dispatch(f) == D2R_SEH_RESUME_RETURNED);
    assert(f->calls == 2 && f->resumes == 1 && !f->rejected);
    assert(f->observed.eax == 0x1234 && f->observed.activation == 9);
    unchanged(f);
    reset(f, mem);
    f->escape_resume = 1;
    escape_dispatch(f);
    assert(f->calls == 2 && f->resumes == 1 && !f->after_dispatch);
    assert(f->observed.eip == TARGET && f->observed.esp == 0x1100);
    assert(f->observed.flags == 0x202 && f->observed.eax == 0x1234);
    unchanged(f);
    for (int bad = 1; bad <= 6; ++bad) {
        reset(f, mem);
        f->invalidate = bad;
        f->escape_resume = 1;
        assert(dispatch(f) == D2R_SEH_RESUME_RETURNED);
        assert(f->calls == 2 && f->resumes == 1 && f->rejected == 1);
        unchanged(f);
    }
    reset(f, mem);
    f->chain.flags = D2R_SEH_FLAG_NONCONTINUABLE;
    assert(dispatch(f) == D2R_SEH_NONCONTINUABLE);
    assert(f->calls == 2 && !f->resumes);
    unchanged(f);
    reset(f, mem);
    f->fail_handler = 1;
    assert(dispatch(f) == D2R_SEH_CALLBACK_FAILED);
    assert(f->calls == 1 && !f->resumes);
    reset(f, mem);
    f->omit_disposition = 1;
    assert(dispatch(f) == D2R_SEH_BAD_DISPOSITION);
    assert(f->calls == 1 && !f->resumes);
    const uint32_t edits[] = {HEAD, INNER, INNER + 4, OUTER, OUTER + 4};
    for (unsigned d = 0; d <= 1; ++d) {
        for (unsigned i = 0; i < sizeof edits / sizeof *edits; ++i) {
            reset(f, mem);
            f->mutation = edits[i]; f->disposition = d;
            assert(dispatch(f) == D2R_SEH_STATE_CHANGED);
            assert(f->calls == 2 && !f->resumes && get(f, edits[i]) == 0);
        }
    }
    reset(f, mem);
    put(f, OUTER + 4, 0);
    assert(dispatch(f) == D2R_SEH_INVALID && !f->calls && !f->resumes);
    reset(f, mem);
    f->chain.head = 0x3000;
    assert(dispatch(f) == D2R_SEH_MEMORY && !f->calls && !f->resumes);
    reset(f, mem);
    assert(d2r_seh_dispatch(mem, &f->chain, handler, NULL, f) == D2R_SEH_INVALID);
    assert(!f->calls && !f->resumes);
}
static int cleanup(void *user, uint32_t target, uint32_t frame, uint32_t ebp) {
    fixture *f = user;
    assert(frame == OUTER && ebp == 0x1400);
    assert(target == (f->cleanups == 0 ? 0x7000u : 0x7010u));
    assert(get(f, LEVEL) == (f->cleanups == 0 ? 0u : D2R_SEH_END4));
    ++f->cleanups;
    return f->fail_handler;
}
static void scope_suite(fixture *f, d2r_memory *mem) {
    reset(f, mem);
    d2r_seh_scope s = {TABLE, 2, LEVEL, D2R_SEH_END4, OUTER, 0x1400};
    put(f, TABLE, D2R_SEH_END4); put(f, TABLE + 4, 0);
    put(f, TABLE + 8, 0x7010);
    put(f, TABLE + 12, 0); put(f, TABLE + 16, 0);
    put(f, TABLE + 20, 0x7000);
    f->fail_handler = 1;
    assert(d2r_seh_local_unwind(mem, &s, s.end, cleanup, f) == D2R_SEH_CALLBACK_FAILED);
    assert(f->cleanups == 1 && get(f, LEVEL) == 0);
    f->fail_handler = 0;
    assert(d2r_seh_local_unwind(mem, &s, s.end, cleanup, f) == D2R_SEH_OK);
    assert(f->cleanups == 2 && get(f, LEVEL) == s.end);
    /* Outer malformed parent must suppress even the valid inner cleanup. */
    put(f, LEVEL, 1); put(f, TABLE, 7); f->cleanups = 0;
    assert(d2r_seh_local_unwind(mem, &s, s.end, cleanup, f) == D2R_SEH_INVALID);
    assert(!f->cleanups && get(f, LEVEL) == 1);
    assert(get(f, HEAD) == INNER && get(f, 0x1100) == 0x7777);
}
int main(void) {
    fixture *f = calloc(1, sizeof *f);
    assert(f);
    for (int arena = 0; arena <= 1; ++arena) {
        d2r_memory *mem = arena ? d2r_mem_reserve() : d2r_mem_create_flat(0x2000);
        assert(mem);
        if (arena) assert(d2r_mem_map(mem, 0, 0x2000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
        dispatch_suite(f, mem);
        scope_suite(f, mem);
        assert(d2r_mem_destroy(mem) == 0);
    }
    free(f);
    puts("seh contract: PASS (flat + arena; opaque context/owner rejection seam; nonreturning callback; mutation gates; cleanup retirement)");
    return 0;
}
