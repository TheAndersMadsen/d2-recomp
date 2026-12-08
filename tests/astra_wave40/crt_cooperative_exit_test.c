/* Authored guest callbacks composed with real CRT, CPU and dispatch services.
 * No game objects, import routing, generated-code certification or activation. */
#include "d2r/crt_native.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define ENTRY 0x1000u
#define CMP 0x2000u
#define LEAF 0x3000u
#define DATA 0x10000u
#define STACK 0x19000u
#define CANARY 0xaabbccddu
static unsigned comparisons, services, continuations, fallbacks, leaf_after;
static unsigned stop_at, nested, legacy, poison;
static uint32_t stopped_value, native_esp;
static d2r_cpu stopped_cpu;
static _Thread_local d2r_teb *teb;
d2r_teb *d2r_teb_current(void) { return teb; }
d2r_teb *d2r_teb_install(d2r_teb *next) {
    d2r_teb *old = teb; teb = next; return old;
}
static uint32_t reg(d2r_cpu *c, uint32_t r) {
    return (uint32_t)d2r_reg_get(c, r, 4);
}
static void put(d2r_cpu *c, uint32_t r, uint32_t v) {
    d2r_reg_put(c, r, 4, v);
}
static void ret(d2r_cpu *c, uint32_t value) {
    uint32_t sp = reg(c, D2R_REG_ESP);
    put(c, D2R_REG_EAX, value);
    put(c, D2R_REG_EIP, d2r_load32(c->mem, sp, 0));
    put(c, D2R_REG_ESP, sp + 4);
}
static void leaf(d2r_cpu *c) {
    assert(d2r_current_cpu() == c);
    assert(d2r_guest_request_stop(c, 37));
    put(c, D2R_REG_EAX, CANARY);
    /* Ordinary stopped C return deliberately has no guest RET. */
}
static void comparator(d2r_cpu *c) {
    assert(d2r_current_cpu() == c);
    ++comparisons;
    if (comparisons == stop_at) {
        if (nested) {
            uint32_t out = CANARY, sp = reg(c, D2R_REG_ESP);
            assert(d2r_call_guest_ex(c, LEAF, NULL, 0, &out) == D2R_GUEST_STOPPED);
            assert(out == CANARY && reg(c, D2R_REG_ESP) == sp);
            assert(d2r_current_cpu() == c);
            if (d2r_guest_stopped(c)) return;
            ++leaf_after;
        } else leaf(c);
        return;
    }
    uint32_t sp = reg(c, D2R_REG_ESP);
    uint32_t key = d2r_load32(c->mem, sp + 4, 0);
    uint32_t at = d2r_load32(c->mem, sp + 8, 0);
    uint32_t x = d2r_load32(c->mem, key, 0), y = d2r_load32(c->mem, at, 0);
    ret(c, x < y ? UINT32_MAX : x > y ? 1 : 0);
}
/* The existing service ABI carries EAX only. Consume the core outcome here;
 * CRT must consult sticky stop before interpreting any returned integer. */
static uint32_t service(d2r_cpu *c, uint32_t target, const uint32_t *a, uint32_t n) {
    ++services;
    assert(target == CMP && n == 2);
    uint32_t out = CANARY, sp = reg(c, D2R_REG_ESP);
    assert(sp == native_esp);
    if (legacy) return d2r_call_guest(c, target, a, n);
    d2r_guest_outcome outcome = d2r_call_guest_ex(c, target, a, n, &out);
    assert(reg(c, D2R_REG_ESP) == sp && d2r_current_cpu() == c);
    if (outcome == D2R_GUEST_STOPPED) {
        assert(out == CANARY && d2r_guest_stopped(c));
        stopped_cpu = *c;
        /* A RET load would fault, even if all register writes were suppressed. */
        if (poison) assert(!d2r_mem_unmap(c->mem, sp & ~4095u, 4096));
        return stopped_value;
    }
    assert(outcome == D2R_GUEST_RETURNED);
    return out;
}
static const d2r_crt_services svc = {service};
static void entry(d2r_cpu *c) {
    native_esp = reg(c, D2R_REG_ESP);
    int handled = d2r_crt_native_try(c, 0x0068a788u, &svc);
    /* Test the historical predicate selection as well as stopped caller flow. */
    if (!handled) ++fallbacks;
    if (d2r_guest_stopped(c)) {
        assert(handled && !memcmp(c, &stopped_cpu, sizeof *c));
        return;
    }
    assert(handled);
    assert(reg(c, D2R_REG_ESP) == native_esp + 4);
    assert(reg(c, D2R_REG_EIP) == D2R_GUEST_RET_SENTINEL);
    ++continuations;
    d2r_store32(c->mem, DATA + 128, 1, 0);
}
static const d2r_target targets[] = {{ENTRY, entry}, {CMP, comparator}, {LEAF, leaf}};
static const d2r_guest_certificate certs[] = {
    {entry, D2R_COOPERATIVE_ABI}, {comparator, D2R_COOPERATIVE_ABI},
    {leaf, D2R_COOPERATIVE_ABI}
};
static const d2r_guest_certificate *const cert_ptrs[] = {certs, certs + 1, certs + 2};

static void run(d2r_memory *mem, uint32_t key, uint32_t count, unsigned when,
                unsigned in_leaf, uint32_t meaningless, unsigned unbound) {
    comparisons = services = continuations = fallbacks = leaf_after = 0;
    stop_at = when; nested = in_leaf; stopped_value = meaningless; legacy = unbound;
    poison = when != 0;
    assert(!d2r_mem_map(mem, 0x18000, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    d2r_cpu c;
    d2r_cpu_init(&c, mem);
    d2r_guest_session *session = NULL;
    if (!unbound) {
        session = d2r_guest_session_create(cert_ptrs, 3); assert(session);
        d2r_cpu_bind_session(&c, session);
    }
    put(&c, D2R_REG_ESP, STACK);
    put(&c, D2R_REG_EAX, CANARY);
    put(&c, D2R_REG_EBX, CANARY);
    d2r_store32(mem, DATA, key, 0);
    for (uint32_t i = 0; i < 7; ++i) d2r_store32(mem, DATA + 4 + i * 4, i * 2, 0);
    d2r_store32(mem, DATA + 128, 0, 0);
    uint32_t args[] = {DATA, DATA + 4, count, 4, CMP}, out = CANARY;
    assert(d2r_current_cpu() == NULL);
    d2r_guest_outcome outcome = d2r_call_guest_ex(&c, ENTRY, args, 5, &out);
    assert(d2r_current_cpu() == NULL && reg(&c, D2R_REG_ESP) == STACK);
    assert(reg(&c, D2R_REG_EBX) == CANARY && !fallbacks && !leaf_after);
    if (when) {
        assert(outcome == D2R_GUEST_STOPPED && out == CANARY);
        assert(comparisons == when && services == when && !continuations);
        assert(reg(&c, D2R_REG_EAX) == CANARY);
        assert(reg(&c, D2R_REG_EIP) == (nested ? LEAF : CMP));
        assert(!d2r_load32(mem, DATA + 128, 0));
        uint32_t code;
        assert(d2r_guest_exit_code(session, &code) && code == 37);
        assert(d2r_guest_request_stop(&c, 99));
        assert(d2r_guest_exit_code(session, &code) && code == 37);
        /* Unmapped ESP proves refusal precedes all argument/return reads. */
        put(&c, D2R_REG_ESP, 0xdead0000u);
        d2r_cpu before = c;
        assert(d2r_crt_native_call(&c, D2R_CRT_BSEARCH, &svc));
        assert(d2r_crt_native_try(&c, 0x0068a788u, &svc));
        assert(d2r_crt_native_try(&c, 0xdeadbeefu, NULL));
        assert(d2r_crtn_memset(&c));
        assert(d2r_call_guest_ex(&c, ENTRY, args, 5, &out) == D2R_GUEST_STOPPED);
        assert(!memcmp(&c, &before, sizeof c) && comparisons == when);
    } else {
        uint32_t expected = count && key <= 12 && !(key & 1) ? DATA + 4 + key * 2 : 0;
        assert(outcome == D2R_GUEST_RETURNED && out == expected);
        assert(continuations == 1 && d2r_load32(mem, DATA + 128, 0) == 1);
        assert(reg(&c, D2R_REG_EIP) == D2R_GUEST_RET_SENTINEL);
        assert(comparisons == services && comparisons == (count ? 3u : 0u));
    }
    d2r_cpu_bind_session(&c, NULL);
    d2r_guest_session_destroy(session);
}
int main(void) {
    d2r_memory *mem = d2r_mem_reserve(); assert(mem);
    assert(!d2r_mem_map(mem, DATA, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    d2r_dispatch_init(mem, targets, 3);
    for (unsigned unbound = 0; unbound < 2; ++unbound) {
        run(mem, 12, 7, 0, 0, 0, unbound); /* right branch and found */
        run(mem, 1, 7, 0, 0, 0, unbound); /* left branch and absent */
        run(mem, 12, 0, 0, 0, 0, unbound);
    }
    const uint32_t results[] = {0, 1, UINT32_MAX};
    for (unsigned in_leaf = 0; in_leaf < 2; ++in_leaf)
        for (unsigned when = 1; when <= 2; ++when)
            for (unsigned i = 0; i < 3; ++i)
                run(mem, 12, 7, when, in_leaf, results[i], 0);
    d2r_dispatch_shutdown();
    assert(!d2r_mem_destroy(mem));
    puts("crt_cooperative_exit: 6 normal + 12 stop compositions PASS; no later comparison/fallback/RET/EAX; admission and nested cleanup PASS");
    return 0;
}
