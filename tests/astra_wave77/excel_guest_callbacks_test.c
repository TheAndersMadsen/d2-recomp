/* Authored guest functions/arenas only. Real CPU, dispatch and compiler APIs. */
#include "d2r/excel_guest_callbacks.h"
#include "d2r/dispatch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define PACK_SLOT 0x1000u
#define STR_SLOT 0x1004u
#define PACK_OBJECT 0x2000u
#define STR_OBJECT 0x3000u
#define SCRATCH 0x4000u
#define REG_PACK 0x10100u
#define REG_STR 0x10200u
#define LOOK_PACK 0x10300u
#define OUTER 0x10400u

static d2r_cpu cpu;
static d2r_memory *mem;
static d2r_guest_session *session;
static d2r_excel_guest_config config;
static d2r_excel_guest_callbacks *bridge;
static const d2r_excel_callbacks *cb;
static unsigned calls, mode;
static uint32_t expected_caller_esp;
static uint32_t observed_object, observed_string, observed_code;
static d2r_excel_column packed_col = {"code", 10, 0, 0, PACK_SLOT};
static d2r_excel_column string_col = {"sequence", 17, 0, 0, STR_SLOT};
static d2r_excel_column lookup_col = {"mode", 13, 0, 2, PACK_SLOT};

static uint32_t load(uint32_t a) { return d2r_load32(mem, a, 0); }
static void store(uint32_t a, uint32_t v) { d2r_store32(mem, a, v, 0); }
static uint32_t reg(d2r_cpu *c, uint32_t r) { return (uint32_t)d2r_reg_get(c, r, 4); }
static void put(d2r_cpu *c, uint32_t r, uint32_t v) { d2r_reg_put(c, r, 4, v); }
static void finish(d2r_cpu *c, uint32_t esp, uint32_t pop, uint32_t result) {
    if (mode == 2 || mode == 3) {
        uint32_t untouched = 0xaabbccdd;
        CHECK(cb->resolve_link(cb->context, &lookup_col, "abc", &untouched));
        CHECK(untouched == 0xaabbccdd);
    }
    /* Clobber every register byte, including flags/FPU/SIMD; bridge restores. */
    memset(c->reg, 0xa5, sizeof c->reg);
    if (mode == 1 || mode == 3) {
        CHECK(d2r_guest_request_stop(c, 0xabcdef12));
        return; /* Deliberately neither a RET nor a valid EAX result. */
    }
    put(c, D2R_REG_EIP, load(esp));
    put(c, D2R_REG_ESP, esp + 4 + pop);
    put(c, D2R_REG_EAX, result);
}
static void register_packed(d2r_cpu *c) {
    CHECK(d2r_current_cpu() == c && c == &cpu);
    uint32_t esp = reg(c, D2R_REG_ESP);
    CHECK(esp == expected_caller_esp - 12);
    CHECK(load(esp) == D2R_GUEST_RET_SENTINEL);
    uint32_t object = load(esp + 4), code = load(esp + 8);
    observed_object = object; observed_code = code; ++calls;
    uint32_t count = load(object);
    CHECK(count < 16);
    /* Authored collision policy, not an engine-equivalence oracle. */
    for (uint32_t i = 0; i < count;) {
        if (load(object + 16 + 8 * i) == code) { ++code; i = 0; }
        else ++i;
    }
    store(object + 16 + 8 * count, code);
    store(object + 20 + 8 * count, count);
    store(object, count + 1);
    finish(c, esp, 8, count);
}
static void register_string(d2r_cpu *c) {
    CHECK(d2r_current_cpu() == c && c == &cpu);
    uint32_t esp = reg(c, D2R_REG_ESP);
    CHECK(esp == expected_caller_esp - 4);
    CHECK(load(esp) == D2R_GUEST_RET_SENTINEL);
    uint32_t object = reg(c, D2R_REG_ECX), text = reg(c, D2R_REG_EDX);
    CHECK(text == config.scratch);
    observed_object = object; observed_string = text; ++calls;
    char key[32] = {0};
    for (unsigned i = 0; i < 31; ++i) {
        unsigned char ch = d2r_load8(mem, text + i, 0);
        if (!ch) break;
        key[i] = (char)(ch >= 'A' && ch <= 'Z' ? ch + 'a' - 'A' : ch);
    }
    uint32_t count = load(object), id = count;
    CHECK(count < 16);
    for (uint32_t i = 0; i < count; ++i) {
        char existing[32];
        d2r_loadbuf(mem, object + 16 + 32 * i, existing, 32, 0);
        if (!memcmp(key, existing, 32)) { id = i; break; }
    }
    if (id == count) {
        d2r_storebuf(mem, object + 16 + 32 * count, key, 32, 0);
        store(object, count + 1);
    }
    finish(c, esp, 0, id);
}
static void lookup_packed(d2r_cpu *c) {
    CHECK(d2r_current_cpu() == c && c == &cpu);
    uint32_t esp = reg(c, D2R_REG_ESP);
    CHECK(esp == expected_caller_esp - 16);
    CHECK(load(esp) == D2R_GUEST_RET_SENTINEL && load(esp + 12) == 1);
    uint32_t object = load(esp + 4), code = load(esp + 8), result = UINT32_MAX;
    observed_object = object; observed_code = code; ++calls;
    for (uint32_t i = 0; i < load(object); ++i)
        if (load(object + 16 + 8 * i) == code) result = load(object + 20 + 8 * i);
    finish(c, esp, 12, result);
}
static void outer(d2r_cpu *c) {
    uint8_t saved[D2R_REG_FILE_SIZE];
    memcpy(saved, c->reg, sizeof saved);
    CHECK(d2r_current_cpu() == c);
    uint32_t value = 0x20636261;
    expected_caller_esp = reg(c, D2R_REG_ESP);
    int rc = cb->register_link(cb->context, &packed_col, 0, "abc", &value);
    CHECK(memcmp(saved, c->reg, sizeof saved) == 0);
    CHECK(d2r_current_cpu() == c && value == 0x20636261);
    if (d2r_guest_stopped(c)) { CHECK(rc != 0); return; }
    CHECK(rc == 0);
    uint32_t esp = reg(c, D2R_REG_ESP);
    put(c, D2R_REG_EIP, load(esp)); put(c, D2R_REG_ESP, esp + 4);
    put(c, D2R_REG_EAX, 42);
}
static const d2r_target targets[] = {
    {REG_PACK, register_packed}, {REG_STR, register_string},
    {LOOK_PACK, lookup_packed}, {OUTER, outer}
};
static const d2r_guest_certificate certificates[] = {
    {register_packed, D2R_COOPERATIVE_ABI}, {register_string, D2R_COOPERATIVE_ABI},
    {lookup_packed, D2R_COOPERATIVE_ABI}, {outer, D2R_COOPERATIVE_ABI}
};
static void new_bridge(void) {
    bridge = d2r_excel_guest_callbacks_create(&config); CHECK(bridge);
    cb = d2r_excel_guest_callbacks_table(bridge); CHECK(cb);
    CHECK(!cb->missing && !cb->filter_row);
}
static void setup(void) {
    mem = d2r_mem_create(0x10000); CHECK(mem && d2r_mem_is_arena(mem));
    d2r_dispatch_init(mem, targets, 4);
    const d2r_guest_certificate *certs[4];
    for (unsigned i = 0; i < 4; ++i) certs[i] = &certificates[i];
    session = d2r_guest_session_create(certs, 4); CHECK(session);
    d2r_cpu_init(&cpu, mem); d2r_cpu_bind_session(&cpu, session);
    for (unsigned i = 0; i < sizeof cpu.reg; ++i) cpu.reg[i] = (uint8_t)(i * 13);
    put(&cpu, D2R_REG_ESP, 0xf000);
    expected_caller_esp = 0xf000;
    store(PACK_SLOT, PACK_OBJECT); store(STR_SLOT, STR_OBJECT);
    config = (d2r_excel_guest_config){&cpu, PACK_SLOT, STR_SLOT,
        REG_PACK, REG_STR, LOOK_PACK, SCRATCH, 64, 0x8000, 0x10000};
    calls = mode = 0; observed_object = observed_string = observed_code = 0;
    new_bridge();
}
static void cleanup(void) {
    d2r_excel_guest_callbacks_destroy(bridge); bridge = NULL; cb = NULL;
    d2r_cpu_bind_session(&cpu, NULL); d2r_guest_session_destroy(session);
    d2r_dispatch_shutdown(); memset(&cpu, 0, sizeof cpu);
    CHECK(d2r_mem_destroy(mem) == 0); mem = NULL;
}
static int call(const d2r_excel_column *col, const char *s, uint32_t *v, int registration) {
    d2r_cpu before = cpu;
    expected_caller_esp = reg(&cpu, D2R_REG_ESP);
    int result = registration ? cb->register_link(cb->context, col, 999, s, v) :
                                cb->resolve_link(cb->context, col, s, v);
    CHECK(memcmp(before.reg, cpu.reg, sizeof cpu.reg) == 0);
    CHECK(cpu.mem == before.mem && cpu.session == before.session);
    CHECK(d2r_current_cpu() == NULL);
    return result;
}
static void happy(void) {
    setup();
    uint32_t v = 0x20636261;
    CHECK(!call(&packed_col, "abc", &v, 1) && v == 0x20636261);
    CHECK(observed_object == PACK_OBJECT && observed_code == v);
    CHECK(!call(&packed_col, "abc", &v, 1) && load(PACK_OBJECT) == 2);
    CHECK(!call(&lookup_col, "bbc", &v, 0) && v == 1);
    CHECK(!call(&lookup_col, "ABC", &v, 0) && v == UINT32_MAX);
    v = 0x20202020;
    CHECK(!call(&packed_col, "", &v, 1) && v == 0x20202020);
    CHECK(!call(&lookup_col, "", &v, 0) && v == 2);
    v = 0x64636261;
    CHECK(!call(&packed_col, "abcdef", &v, 1));
    CHECK(!call(&lookup_col, "abcdOther", &v, 0) && v == 3);
    CHECK(!call(&string_col, "Alpha", &v, 1) && v == 0);
    CHECK(observed_object == STR_OBJECT && observed_string == SCRATCH);
    CHECK(!memcmp(d2r_mem_host_ptr(mem, SCRATCH, 6), "Alpha", 6));
    CHECK(!call(&string_col, "ALPHA", &v, 1) && v == 0);
    CHECK(!call(&string_col, "", &v, 1) && v == 1);
    CHECK(!call(&string_col, " Alpha", &v, 1) && v == 2);
    char longest[64]; memset(longest, 'Q', 63); longest[63] = 0;
    CHECK(!call(&string_col, longest, &v, 1) && v == 3);
    CHECK(!memcmp(d2r_mem_host_ptr(mem, SCRATCH, 64), longest, 64));
    CHECK(!call(&string_col, "Alpha", &v, 1) && v == 0); /* copied guest key lives */
    /* Same bridge follows replacement slots for both object families. */
    store(PACK_SLOT, 0x5000); store(STR_SLOT, 0x6000);
    v = 0x20636261;
    CHECK(!call(&packed_col, "abc", &v, 1) && observed_object == 0x5000);
    CHECK(!call(&lookup_col, "abc", &v, 0) && v == 0 && observed_object == 0x5000);
    CHECK(!call(&string_col, "Alpha", &v, 1) && v == 0 && observed_object == 0x6000);
    CHECK(load(PACK_OBJECT) == 4 && load(STR_OBJECT) == 4);
    CHECK(d2r_excel_guest_callbacks_status(bridge) == D2R_EXCEL_GUEST_OK);
    CHECK(d2r_excel_guest_callbacks_entered(bridge));
    cleanup();
    puts("PASS: three ABIs, packed padding/truncation/collision/miss, string copy/dedup/boundary, live slots, full CPU restore");
}
static void rejected(void) {
    for (unsigned test = 0; test < 22; ++test) {
        setup();
        d2r_excel_column col = string_col;
        const char *text = "a"; uint32_t v = 0x76543210;
        int registration = 1;
        d2r_excel_guest_status expected = D2R_EXCEL_GUEST_ARGUMENT;
        char long_string[65]; memset(long_string, 'x', 64); long_string[64] = 0;
        switch (test) {
        case 0: col.type = 18; break;
        case 1: col.link = PACK_SLOT; break;
        case 2: col.auxiliary = 1; break;
        case 3: col.offset = 1; break;
        case 4: col = packed_col; break; /* wrong padded input */
        case 5: registration = 0; break; /* register type through resolve */
        case 6: col = lookup_col; break; /* lookup type through register */
        case 7: text = long_string; expected = D2R_EXCEL_GUEST_RANGE; break;
        case 8: store(STR_SLOT, 0); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 9: store(STR_SLOT, 0xfffffff8); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 10: store(STR_SLOT, SCRATCH); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 11: store(STR_SLOT, STR_SLOT); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 12: store(STR_SLOT, 0x8000); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 13: put(&cpu, D2R_REG_ESP, config.stack_low + 3); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 14: put(&cpu, D2R_REG_ESP, config.stack_high + 1); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 15: CHECK(!d2r_mem_protect(mem, SCRATCH, 4096, D2R_PROT_READ)); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 16: CHECK(!d2r_mem_protect(mem, STR_OBJECT, 4096, D2R_PROT_READ)); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 17: CHECK(!d2r_mem_unmap(mem, PACK_SLOT, 4096)); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 18: CHECK(!d2r_mem_protect(mem, 0xe000, 4096, D2R_PROT_READ)); expected = D2R_EXCEL_GUEST_RANGE; break;
        case 19: d2r_set_targets(NULL, 0); expected = D2R_EXCEL_GUEST_BINDING; break;
        case 20: text = NULL; break;
        case 21: col.link = STR_SLOT + 4; break;
        }
        CHECK(call(&col, text, &v, registration) != 0 && v == 0x76543210);
        CHECK(calls == 0 && !d2r_excel_guest_callbacks_entered(bridge));
        CHECK(d2r_excel_guest_callbacks_status(bridge) == expected);
        CHECK(call(&string_col, "valid", &v, 1) != 0 && calls == 0);
        cleanup();
    }
    setup();
    d2r_cpu_bind_session(&cpu, NULL);
    uint32_t v = 88;
    CHECK(call(&string_col, "a", &v, 1) && v == 88);
    CHECK(d2r_excel_guest_callbacks_status(bridge) == D2R_EXCEL_GUEST_BINDING);
    d2r_cpu_bind_session(&cpu, session); cleanup();
    puts("PASS: type/slot/aux/offset, code, bounds, permissions, null/overlap objects, stack, binding and sticky rejection");
}
static void configs(void) {
    setup();
    for (unsigned i = 0; i < 13; ++i) {
        d2r_excel_guest_config bad = config;
        switch (i) {
        case 0: bad.cpu = NULL; break;
        case 1: bad.scratch_size = 0; break;
        case 2: bad.scratch_size = 65537; break;
        case 3: bad.scratch = UINT32_MAX; break;
        case 4: bad.string_slot = PACK_SLOT + 1; break;
        case 5: bad.scratch = STR_SLOT; break;
        case 6: bad.scratch = config.stack_low; break;
        case 7: bad.stack_high = bad.stack_low; break;
        case 8: bad.register_string = 0; break;
        case 9: bad.lookup_packed = bad.register_packed; break;
        case 10: bad.packed_slot = config.stack_low; break;
        case 11: bad.string_slot = UINT32_MAX; break;
        case 12: bad.packed_slot = 0; break;
        }
        CHECK(!d2r_excel_guest_callbacks_create(&bad));
    }
    CHECK(!d2r_excel_guest_callbacks_create(NULL));
    CHECK(!d2r_excel_guest_callbacks_table(NULL));
    CHECK(d2r_excel_guest_callbacks_status(NULL) == D2R_EXCEL_GUEST_ARGUMENT);
    CHECK(!d2r_excel_guest_callbacks_entered(NULL));
    d2r_excel_guest_callbacks_destroy(NULL);
    /* No legacy CPU entry; no reset of cooperative stop by creation. */
    d2r_cpu_bind_session(&cpu, NULL); CHECK(!d2r_excel_guest_callbacks_create(&config));
    d2r_cpu_bind_session(&cpu, session);
    cleanup();
    puts("PASS: explicit config validation, no defaults, no legacy entry");
}
static void stopping(void) {
    for (unsigned op = 0; op < 4; ++op) {
        setup();
        uint32_t v = op == 1 ? 0x20636261 : 123;
        if (op == 0) CHECK(d2r_guest_request_stop(&cpu, 0xabcdef12));
        else mode = 1;
        const d2r_excel_column *col = op == 1 ? &packed_col : op == 3 ? &lookup_col : &string_col;
        CHECK(call(col, "abc", &v, op != 3) != 0);
        CHECK(v == (op == 1 ? 0x20636261u : 123u));
        CHECK(calls == (op != 0));
        CHECK(d2r_excel_guest_callbacks_status(bridge) == D2R_EXCEL_GUEST_STOPPED);
        uint32_t exit_code = 0;
        CHECK(d2r_guest_exit_code(session, &exit_code) && exit_code == 0xabcdef12);
        CHECK(call(&string_col, "never replay", &v, 1) != 0 && calls == (op != 0));
        if (op == 1) CHECK(load(PACK_OBJECT) == 1); /* no rollback */
        if (op == 2) CHECK(load(STR_OBJECT) == 1);
        cleanup();
    }
    uint32_t v;
    for (unsigned action = 2; action <= 3; ++action) {
        setup(); mode = action; v = 123;
        CHECK(call(&string_col, "abc", &v, 1) && v == 123);
        CHECK(calls == 1 && load(STR_OBJECT) == 1);
        CHECK(d2r_excel_guest_callbacks_status(bridge) ==
            (action == 2 ? D2R_EXCEL_GUEST_REENTRANT : D2R_EXCEL_GUEST_STOPPED));
        CHECK(call(&string_col, "again", &v, 1) && calls == 1);
        cleanup();
    }
    for (unsigned stop = 0; stop < 2; ++stop) {
        setup(); mode = stop ? 1 : 0; v = 123;
        d2r_guest_outcome result = d2r_call_guest_ex(&cpu, OUTER, NULL, 0, &v);
        CHECK(result == (stop ? D2R_GUEST_STOPPED : D2R_GUEST_RETURNED));
        CHECK(v == (stop ? 123u : 42u));
        CHECK(reg(&cpu, D2R_REG_ESP) == 0xf000 && d2r_current_cpu() == NULL);
        cleanup();
    }
    puts("PASS: pre-stop and all in-call stops, unchanged outputs, retained mutations, no replay, reentry poison, nested dispatcher restoration");
}
static void compiler(void) {
    setup();
    d2r_excel_schema modes = {&packed_col, 1, 4};
    const char text[] = "code\nabc\nabc\n";
    d2r_excel_bin bin; d2r_excel_error error;
    CHECK(d2r_excel_compile_source_order(&modes, text, sizeof text - 1, cb, &bin, &error) == D2R_EXCEL_OK);
    const unsigned char expected_modes[] = {2,0,0,0,'a','b','c',' ','a','b','c',' '};
    CHECK(bin.size == sizeof expected_modes && !memcmp(bin.data, expected_modes, bin.size));
    d2r_excel_bin_free(&bin);
    const d2r_excel_column columns[] = {
        {"sequence",17,0,0,STR_SLOT}, {"mode",13,0,2,PACK_SLOT},
        {"frame",4,0,3,0}, {"dir",4,0,4,0}, {"event",4,0,5,0}
    };
    const d2r_excel_schema seq = {columns, 5, 6};
    const char seq_text[] = "sequence\tmode\tframe\tdir\tevent\nAlpha\tabc\t1\t2\t3\nalpha\tbbc\t4\t5\t6\nBeta\tXXX\t7\t8\t9\n";
    const unsigned char expected_seq[] = {3,0,0,0, 0,0,0,1,2,3, 0,0,1,4,5,6, 1,0,255,7,8,9};
    CHECK(d2r_excel_compile_source_order(&seq, seq_text, sizeof seq_text - 1, cb, &bin, &error) == D2R_EXCEL_OK);
    CHECK(bin.size == sizeof expected_seq && !memcmp(bin.data, expected_seq, bin.size));
    d2r_excel_bin_free(&bin);
    CHECK(load(PACK_OBJECT) == 2 && load(STR_OBJECT) == 2);
    /* Second compiler pass preserves original guest object side effects. */
    CHECK(d2r_excel_compile_source_order(&modes, text, sizeof text - 1, cb, &bin, &error) == D2R_EXCEL_OK);
    CHECK(load(PACK_OBJECT) == 4 && !memcmp(bin.data, expected_modes, bin.size));
    d2r_excel_bin_free(&bin);
    mode = 1;
    CHECK(d2r_excel_compile_source_order(&seq, seq_text, sizeof seq_text - 1, cb, &bin, &error) == D2R_EXCEL_CALLBACK);
    CHECK(!bin.data && !bin.size && !bin.count);
    CHECK(d2r_excel_guest_callbacks_status(bridge) == D2R_EXCEL_GUEST_STOPPED);
    cleanup();
    puts("PASS: authored two-table compiler composition, full expected bins, second pass side effects, stop abort has no partial bin");
}
int main(void) {
    happy(); rejected(); configs(); stopping(); compiler();
    puts("PASS: W77 authored guest callback bridge (UNINSTALLED)");
    return 0;
}
