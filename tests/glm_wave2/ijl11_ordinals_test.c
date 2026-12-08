/* tests/glm_wave2/ijl11_ordinals_test.c — opt-in registrar test for the
 * honest ijl11.dll ordinal bodies (#2 ijlInit, #3 ijlFree, #5 ijlWrite).
 *
 * Independently authored: a hand-built in-memory PE importing ijl11.dll
 * exactly by ordinals #2/#3/#5 (identities only, no Blizzard bytes — the
 * same import shape Game.exe uses), and one hand-written "lifted" probe in
 * the shape pcodelift emits (push args right to left, CALLIND through the
 * IAT slot). Every call goes through the real dispatcher: thunk lookup,
 * catalogue contract gate, stack-byte pop — so the test proves
 * register → resolve-by-ordinal → call-shape parity with the verified ABI
 * (stdcall, pops 4/4/8) end to end. See docs/fleet/IJL11_ABI.md.
 *
 * Build (drafted under build/glm2-ijl11-register/, both compilers):
 *   cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
 *      tests/glm_wave2/ijl11_ordinals_test.c runtime/src/ijl11_ordinals.c \
 *      runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/address_space.c -o <out> -pthread -lm
 *
 * Deterministic: no time, no randomness, no files, unique guest addresses. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/ijl11_ordinals.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"

/* ---- fakes for winshim's TEB accessors (dispatch.c links against them) ---- */
static _Thread_local d2r_teb *fake_teb;
d2r_teb *d2r_teb_current(void) { return fake_teb; }
d2r_teb *d2r_teb_install(d2r_teb *teb) {
    d2r_teb *prev = fake_teb;
    fake_teb = teb;
    return prev;
}

static int failures;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)
#define CHECK_EQ(got, want)                                                  \
    do {                                                                     \
        uint32_t g_ = (uint32_t)(got), w_ = (uint32_t)(want);                \
        if (g_ != w_) {                                                      \
            fprintf(stderr, "FAIL %s:%d: %s = 0x%08x, want 0x%08x\n",        \
                    __FILE__, __LINE__, #got, g_, w_);                       \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static int ntraps, nmemtraps;
static char first_trap[640];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    if (ntraps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
}
static void mem_trap(const d2r_trap_info *info, void *user) {
    (void)info; (void)user;
    nmemtraps++;
}

static void expect_trap(const char *needle) {
    CHECK(ntraps >= 1);
    if (ntraps >= 1 && !strstr(first_trap, needle)) {
        fprintf(stderr, "  trap was: %s\n  wanted: %s\n", first_trap, needle);
        failures++;
    }
}

/* ---- synthetic PE: ijl11.dll imported by ordinal only ---------------------- */
#define BASE  0x00400000u
#define RDATA 0x2000u
#define RAW   0x600u

static const uint32_t g_ords[3] = {2, 3, 5};   /* ijlInit, ijlFree, ijlWrite */
enum { I_INIT = 0, I_FREE, I_WRITE };
#define NIMP 3u

static uint8_t pe[0x1600];
static uint32_t rd_top, g_slot[3];

static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }
static uint32_t ralloc(uint32_t n) {
    uint32_t o = rd_top;
    rd_top += (n + 3u) & ~3u;
    return o;
}

static uint32_t build_pe(void) {
    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    static const struct { const char *n; uint32_t va, raw, rawsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, RAW, 0x1000, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;

    /* one descriptor: ijl11.dll, three ordinal-only thunks */
    static const char dll[] = "ijl11.dll";
    rd_top = 0;
    uint32_t desc = ralloc(2 * 20);
    uint32_t oft = ralloc((NIMP + 1) * 4), ft = ralloc((NIMP + 1) * 4);
    uint32_t nm = ralloc((uint32_t)sizeof dll);
    memcpy(pe + RAW + nm, dll, sizeof dll);
    p32(RAW + desc + 0, RDATA + oft);
    p32(RAW + desc + 12, RDATA + nm);
    p32(RAW + desc + 16, RDATA + ft);
    for (uint32_t k = 0; k < NIMP; k++) {
        uint32_t thunk = 0x80000000u | g_ords[k];   /* import by ordinal */
        p32(RAW + oft + 4 * k, thunk);
        p32(RAW + ft + 4 * k, thunk);
        g_slot[k] = BASE + RDATA + ft + 4 * k;
    }
    p32(RAW + oft + 4 * NIMP, 0);
    p32(RAW + ft + 4 * NIMP, 0);
    p32(opt + 96 + 8, RDATA + desc);
    p32(opt + 96 + 12, 2 * 20);
    if (rd_top > 0x1000u) {
        fprintf(stderr, "test PE .rdata overflow\n");
        exit(2);
    }
    return sizeof pe;
}

/* ---- hand-written lifted probe --------------------------------------------- */
static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}
static void ret_n(d2r_cpu *c, uint32_t n) {
    uint32_t esp = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load(c->mem, esp, 4, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + n);
}

static uint32_t probe_slot, probe_args[16], probe_n;
static uint32_t probe_esp_before, probe_esp_after, probe_eax;

static void f_probe(d2r_cpu *c) {
    probe_esp_before = esp_of(c);
    for (uint32_t i = probe_n; i > 0; i--) push(c, probe_args[i - 1]);
    push(c, 0x401000u + 6u);                       /* call [slot] */
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, probe_slot, 4, 0x401000u),
                 0x401000u);
    probe_esp_after = esp_of(c);
    probe_eax = (uint32_t)d2r_reg_get(c, D2R_REG_EAX, 4);
    d2r_reg_put(c, D2R_REG_ESP, 4, probe_esp_before);
    ret_n(c, 0);
}
static const d2r_target targets[] = {{0x00401000u, f_probe}};

static d2r_cpu g_c;
static d2r_memory *g_mem;

/* Call import `idx` with `n` dword arguments. Returns EAX; `*balanced` tells
 * whether the callee popped exactly the pushed argument bytes. */
static uint32_t call_import(uint32_t idx, const uint32_t *args, uint32_t n,
                            int *balanced) {
    probe_slot = g_slot[idx];
    probe_n = n;
    memcpy(probe_args, args, 4u * n);
    probe_esp_after = 0;
    d2r_reg_put(&g_c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    (void)d2r_call_guest(&g_c, 0x00401000u, NULL, 0);
    if (balanced) *balanced = probe_esp_after == probe_esp_before;
    return probe_eax;
}

/* ---- guest data page: nine >= 0x4e40-byte JPEG_CORE_PROPERTIES homes ------- */
#define DATA     0x10000000u
#define DATA_LEN 0x180000u
#define STRIDE   0x20000u
#define S(n)     (DATA + (n) * STRIDE)
#define STRADDLE (DATA + DATA_LEN - 0x4E40u + 1u)  /* range crosses the end */
#define UNMAPPED 0x50000000u

/* ---- contract catalogues (the graduation this lane unlocks) ----------------- */
#define KO(dll, ord, conv, bytes) {dll, NULL, ord, conv, bytes}
static const d2r_import_contract k_unverified[] = {   /* today's catalogue */
    KO("ijl11.dll", 2, D2R_CONTRACT_UNKNOWN, -1),
    KO("ijl11.dll", 3, D2R_CONTRACT_UNKNOWN, -1),
    KO("ijl11.dll", 5, D2R_CONTRACT_UNKNOWN, -1),
};
static const d2r_import_contract k_verified[] = {     /* verified ABI proposal */
    KO("ijl11.dll", 2, D2R_CONTRACT_STDCALL, 4),
    KO("ijl11.dll", 3, D2R_CONTRACT_STDCALL, 4),
    KO("ijl11.dll", 5, D2R_CONTRACT_STDCALL, 8),
};
#define NK (uint32_t)(sizeof k_verified / sizeof k_verified[0])

/* ---- tests ------------------------------------------------------------------ */

/* Opt-in isolation: before the registrar runs, the ordinals keep the default
 * behavior — a loud "no registered shim" trap, no body, no counters. */
static void test_optin_default(void) {
    static const uint32_t bad[][3] = {
        {0, 3, 5}, {2, 0, 5}, {2, 3, 0}, {2, 2, 5}, {2, 3, 2},
        {2, 3, 3}, {5, 5, 5}, {0, 0, 0}};
    for (uint32_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
        CHECK(d2r_register_audio_stub_ijl11_ordinals
              (bad[i][0], bad[i][1], bad[i][2]) == -1);

    d2r_dispatch_stats before = d2r_dispatch_get_stats();
    ntraps = 0;
    uint32_t a[1] = {S(0)};
    (void)call_import(I_INIT, a, 1, NULL);
    expect_trap("ijl11.dll!#2");
    expect_trap("has no registered shim");
    d2r_dispatch_stats after = d2r_dispatch_get_stats();
    CHECK_EQ(after.unresolved - before.unresolved, 1);
    CHECK_EQ(after.shim_calls - before.shim_calls, 0);
    CHECK_EQ(d2r_ijl11_stub_init_calls(), 0);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 0);
}

/* The registrar binds, but the dispatcher still gates on the catalogue:
 * unverified rows refuse the bind (SIDECAR_LOADING.md G5) and no body runs. */
static void test_optin_gate(void) {
    CHECK(d2r_register_audio_stub_ijl11_ordinals(2, 3, 5) == 0);
    CHECK(d2r_register_audio_stub_ijl11_ordinals(2, 3, 5) == 0);  /* replaces */

    ntraps = 0;
    uint32_t a[1] = {S(0)};
    (void)call_import(I_INIT, a, 1, NULL);
    expect_trap("ijl11.dll!#2");
    expect_trap("has an unverified calling convention");
    CHECK_EQ(d2r_ijl11_stub_init_calls(), 0);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 0);

    d2r_dispatch_set_contracts(k_verified, NK);   /* graduate the rows */
}

/* init/write/free lifecycle through the real binding surface, at the
 * contract-exact widths (balanced ESP proves pops of 4/8/4). */
static void test_lifecycle(void) {
    d2r_ijl11_stub_reset();
    int bal;
    uint32_t p = S(0);

    CHECK_EQ(call_import(I_INIT, (uint32_t[]){p}, 1, &bal), D2R_IJL_OK);
    CHECK(bal);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 1);
    CHECK_EQ(call_import(I_INIT, (uint32_t[]){p}, 1, &bal), D2R_IJL_OK);
    CHECK(bal);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 2);   /* each init claims a cookie */

    CHECK_EQ(call_import(I_WRITE, (uint32_t[]){p, 2}, 2, &bal),
             D2R_IJL_UNSUPPORTED_FUNCTION);
    CHECK(bal);
    CHECK_EQ(call_import(I_WRITE, (uint32_t[]){UNMAPPED, 7}, 2, &bal),
             D2R_IJL_UNSUPPORTED_FUNCTION);
    CHECK(bal);                                    /* pops 8 even so */
    CHECK_EQ(nmemtraps, 0);                        /* write touches nothing */

    CHECK_EQ(call_import(I_FREE, (uint32_t[]){p}, 1, &bal), D2R_IJL_OK);
    CHECK(bal);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 1);
    CHECK_EQ(call_import(I_FREE, (uint32_t[]){p}, 1, &bal), D2R_IJL_OK);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 0);
    CHECK_EQ(call_import(I_FREE, (uint32_t[]){p}, 1, &bal), D2R_IJL_OK);
    CHECK_EQ(call_import(I_FREE, (uint32_t[]){UNMAPPED}, 1, &bal), D2R_IJL_OK);
    CHECK_EQ(call_import(I_FREE, (uint32_t[]){0}, 1, &bal), D2R_IJL_OK);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 0);    /* idempotent throughout */

    /* structurally impossible inits refuse loudly, trap-free, cookie-free */
    nmemtraps = 0;
    CHECK_EQ(call_import(I_INIT, (uint32_t[]){0}, 1, &bal),
             D2R_IJL_UNSUPPORTED_FUNCTION);
    CHECK_EQ(call_import(I_INIT, (uint32_t[]){UNMAPPED}, 1, &bal),
             D2R_IJL_UNSUPPORTED_FUNCTION);
    CHECK_EQ(call_import(I_INIT, (uint32_t[]){STRADDLE}, 1, &bal),
             D2R_IJL_UNSUPPORTED_FUNCTION);
    CHECK_EQ(nmemtraps, 0);
    CHECK_EQ(d2r_ijl11_stub_init_refused(), 3);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 0);

    CHECK_EQ(d2r_ijl11_stub_init_calls(), 5);
    CHECK_EQ(d2r_ijl11_stub_write_calls(), 2);
    CHECK_EQ(d2r_ijl11_stub_free_calls(), 5);
    CHECK_EQ(d2r_ijl11_stub_init_exhausted(), 0);
}

/* Exhaustion is honest resource reporting (IJL_MEMORY_ERROR), not a
 * fabricated success: 8 slots, the 9th init fails. */
static void test_exhaustion(void) {
    d2r_ijl11_stub_reset();
    int bal;
    for (uint32_t i = 0; i < 8; i++) {
        CHECK_EQ(call_import(I_INIT, (uint32_t[]){S(i)}, 1, &bal),
                 D2R_IJL_OK);
        CHECK(bal);
    }
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 8);
    CHECK_EQ(call_import(I_INIT, (uint32_t[]){S(8)}, 1, &bal),
             D2R_IJL_MEMORY_ERROR);
    CHECK_EQ(d2r_ijl11_stub_init_exhausted(), 1);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 8);
    for (uint32_t i = 0; i < 8; i++)
        CHECK_EQ(call_import(I_FREE, (uint32_t[]){S(i)}, 1, &bal),
                 D2R_IJL_OK);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 0);
    CHECK_EQ(call_import(I_FREE, (uint32_t[]){S(8)}, 1, &bal), D2R_IJL_OK);
    CHECK_EQ(d2r_ijl11_stub_init_calls(), 9);
    CHECK_EQ(d2r_ijl11_stub_free_calls(), 9);
    CHECK_EQ(d2r_ijl11_stub_init_refused(), 0);
}

/* The catalogue gate is arity-exact: a 1-arg body on the 2-arg ordinal is
 * refused at bind time. The 4/4 pair cannot be told apart by the catalogue —
 * that swap test documents the limitation honestly. */
static void test_contract_mismatch(void) {
    CHECK(d2r_register_audio_stub_ijl11_ordinals(5, 3, 6) == 0);
    ntraps = 0;
    (void)call_import(I_WRITE, (uint32_t[]){S(0), 2}, 2, NULL);
    expect_trap("contract is stdcall/8 bytes but the shim is registered "
                "stdcall/1");

    /* init/free swap is mechanically consistent but invisible to the gate:
     * after (3,2,5) thunk #3 carries the init body and thunk #2 the free */
    CHECK(d2r_register_audio_stub_ijl11_ordinals(3, 2, 5) == 0);
    int bal;
    CHECK_EQ(call_import(I_FREE, (uint32_t[]){S(0)}, 1, &bal),  /* #3 = init */
             D2R_IJL_OK);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 1);
    CHECK_EQ(call_import(I_INIT, (uint32_t[]){S(0)}, 1, &bal), D2R_IJL_OK);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 0);

    /* restore the verified mapping; later registrations replace earlier */
    CHECK(d2r_register_audio_stub_ijl11_ordinals(2, 3, 5) == 0);
    CHECK_EQ(call_import(I_WRITE, (uint32_t[]){S(0), 2}, 2, &bal),
             D2R_IJL_UNSUPPORTED_FUNCTION);
    CHECK(bal);
}

static void test_reset(void) {
    d2r_ijl11_stub_reset();
    CHECK_EQ(d2r_ijl11_stub_init_calls(), 0);
    CHECK_EQ(d2r_ijl11_stub_init_refused(), 0);
    CHECK_EQ(d2r_ijl11_stub_init_exhausted(), 0);
    CHECK_EQ(d2r_ijl11_stub_write_calls(), 0);
    CHECK_EQ(d2r_ijl11_stub_free_calls(), 0);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 0);
    /* still registered and working after a diagnostic reset */
    int bal;
    CHECK_EQ(call_import(I_INIT, (uint32_t[]){S(0)}, 1, &bal), D2R_IJL_OK);
    CHECK_EQ(d2r_ijl11_stub_live_cookies(), 1);
    CHECK_EQ(call_import(I_FREE, (uint32_t[]){S(0)}, 1, &bal), D2R_IJL_OK);
}

int main(void) {
    d2r_cpu_set_trap(count_trap, NULL);
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;
    d2r_mem_set_trap(g_mem, mem_trap, NULL);
    d2r_pe_image *img = NULL;
    uint32_t len = build_pe();
    int lrc = d2r_pe_load(g_mem, pe, len, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK_EQ(d2r_pe_thunk_count(img), NIMP);

    CHECK(d2r_mem_map(g_mem, DATA, DATA_LEN,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_dispatch_init(g_mem, targets, 1);
    CHECK(d2r_dispatch_add_image(img) == 0);
    d2r_shim_reset();
    d2r_dispatch_set_contracts(k_unverified, NK);
    CHECK(d2r_thread_setup_main(&g_c, g_mem) == 0);

    test_optin_default();
    test_optin_gate();
    test_lifecycle();
    test_exhaustion();
    test_contract_mismatch();
    test_reset();

    d2r_pe_destroy(img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_shim_reset();
    d2r_mem_destroy(g_mem);
    if (failures) {
        fprintf(stderr, "ijl11 ordinals: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("ijl11 ordinals: PASS");
    return 0;
}
