/* tests/glm_wave2/ordinal_bindings_test.c — ordinal↔name parity and
 * census-coverage proof for d2r/ordinal_bindings.c.
 *
 * Independently authored; the harness pattern (synthetic in-memory PE with
 * hand-built import thunks + a hand-written lifted probe, everything through
 * the real dispatcher) follows tests/claude_wave4/audio_stub_test.c. The
 * synthetic PE imports EXACTLY the ordinal surface that the 1.14d Game.exe
 * presents (IMPORT_CENSUS.md): WS2_32.dll ×24, DSOUND.dll #1/#2,
 * ijl11.dll #2/#3/#5 — ordinal identities only, no Blizzard bytes. The
 * fixture numbers below were generated read-only from
 * priv/game/1.14d/Game.exe with tools/recomp/pe.py.
 *
 * Proven here:
 *   1. the binding table covers exactly the binary's ordinal surface
 *      (bidirectional set equality against the fixture, per DLL);
 *   2. name↔ordinal parity: for every WS2_32 row the resolved handler is
 *      pointer-identical to what the NAME-keyed socket-stub row binds for
 *      the same function, and the live winsock table agrees on the
 *      name↔ordinal pairing;
 *   3. unknown ordinals fail with the documented result (NULL row / -1,
 *      zeroed resolve output), including ordinals that exist in WS2_32 but
 *      are NOT imported by this binary (#7, #8, #14, ...);
 *   4. end to end through the dispatcher: d2r_ordinal_bindings_init()
 *      closes the DSOUND #1/#2 gap (failure bodies bind and behave under
 *      the current catalogue), while ijl11.dll stays unregistered and
 *      traps loudly.
 *
 * Build (see docs/fleet/ORDINAL_BINDINGS.md), link-set copied from the
 * Makefile socket lanes (SOCKET_TEST_CORE + winsock + audio stubs):
 *   cc -std=c11 -Wall -Wextra -Werror -Iruntime/include -o TEST \
 *      tests/glm_wave2/ordinal_bindings_test.c runtime/src/ordinal_bindings.c \
 *      runtime/src/socket_stub_adapters.c runtime/src/audio_stub_adapters.c \
 *      runtime/src/winsock_adapters.c runtime/src/winshim.c \
 *      runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/address_space.c -pthread -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "d2r/address_space.h"
#include "d2r/audio_stub_adapters.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/ordinal_bindings.h"
#include "d2r/pe_image.h"
#include "d2r/socket_stub_adapters.h"
#include "d2r/winshim.h"
#include "d2r/winsock_adapters.h"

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

/* ---- census fixture (facts from the real import table; numbers only) ----- */
static const uint16_t k_ws2_fixture[] = {
    1, 2, 3, 4, 5, 6, 9, 10, 11, 12, 13, 15, 16,
    18, 19, 21, 23, 52, 57, 111, 112, 115, 116, 151};
static const uint16_t k_dsound_fixture[] = {1, 2};
static const uint16_t k_ijl_fixture[] = {2, 3, 5};
#define N_WS2 (sizeof k_ws2_fixture / sizeof k_ws2_fixture[0])
#define N_DS  (sizeof k_dsound_fixture / sizeof k_dsound_fixture[0])
#define N_IJL (sizeof k_ijl_fixture / sizeof k_ijl_fixture[0])
#define N_ALL (N_WS2 + N_DS + N_IJL)                       /* 29, census-wide */

static int fixture_has(const uint16_t *v, uint32_t n, uint32_t ordinal) {
    for (uint32_t i = 0; i < n; i++)
        if (v[i] == ordinal) return 1;
    return 0;
}
static int fixture_sorted_unique(const uint16_t *v, uint32_t n) {
    for (uint32_t i = 0; i + 1 < n; i++)
        if (v[i] >= v[i + 1]) return 0;
    return 1;
}

/* ---- synthetic PE ---------------------------------------------------------- */
#define BASE  0x00400000u
#define RDATA 0x2000u

typedef struct imp {
    const char *dll;
    uint32_t    ordinal;
    uint32_t    slot;     /* VA of the IAT slot, filled by build_pe */
} imp;

static imp g_imps[(size_t)N_ALL];
#define NIMP ((uint32_t)(sizeof g_imps / sizeof g_imps[0]))
#define I_DS1   24u                   /* g_imps layout: 24 WS2_32 rows,   */
#define I_DS2   25u                   /* then DSOUND #1/#2, then ijl11    */
#define I_IJL0  26u

static uint8_t pe[0x1600];
static uint32_t rd_top;

static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }
static uint32_t ralloc(uint32_t n) {
    uint32_t o = rd_top;
    rd_top += (n + 3u) & ~3u;
    return o;
}
#define RAW 0x600u                        /* file offset of .rdata */

static uint32_t build_pe(void) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < N_WS2; i++)
        g_imps[n++] = (imp){"WS2_32.dll", k_ws2_fixture[i], 0};
    for (uint32_t i = 0; i < N_DS; i++)
        g_imps[n++] = (imp){"DSOUND.dll", k_dsound_fixture[i], 0};
    for (uint32_t i = 0; i < N_IJL; i++)
        g_imps[n++] = (imp){"ijl11.dll", k_ijl_fixture[i], 0};

    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    static const struct { const char *nm; uint32_t va, raw, rawsz, chars; } s[2] = {
        {".text", 0x1000, 0x400, 0x200, 0x60000020u},
        {".rdata", RDATA, RAW, 0x1000, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].nm, strlen(s[i].nm));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;

    /* group consecutive imports by exact dll spelling (fixture is grouped) */
    uint32_t ndll = 0, first[8], count[8];
    for (uint32_t i = 0; i < NIMP; i++) {
        if (i == 0 || strcmp(g_imps[i].dll, g_imps[i - 1].dll) != 0) {
            first[ndll] = i;
            count[ndll++] = 0;
        }
        count[ndll - 1]++;
    }
    rd_top = 0;
    uint32_t desc = ralloc((ndll + 1) * 20);
    for (uint32_t d = 0; d < ndll; d++) {
        uint32_t k = count[d];
        uint32_t oft = ralloc((k + 1) * 4), ft = ralloc((k + 1) * 4);
        uint32_t nm = ralloc((uint32_t)strlen(g_imps[first[d]].dll) + 1);
        memcpy(pe + RAW + nm, g_imps[first[d]].dll,
               strlen(g_imps[first[d]].dll) + 1);
        p32(RAW + desc + 20 * d + 0, RDATA + oft);
        p32(RAW + desc + 20 * d + 12, RDATA + nm);
        p32(RAW + desc + 20 * d + 16, RDATA + ft);
        for (uint32_t j = 0; j < k; j++) {
            uint32_t thunk = 0x80000000u | g_imps[first[d] + j].ordinal;
            p32(RAW + oft + 4 * j, thunk);
            p32(RAW + ft + 4 * j, thunk);
            g_imps[first[d] + j].slot = BASE + RDATA + ft + 4 * j;
        }
    }
    p32(opt + 96 + 8, RDATA + desc);
    p32(opt + 96 + 12, (ndll + 1) * 20);
    if (rd_top > 0x1000u) {
        fprintf(stderr, "test PE .rdata overflow\n");
        exit(2);
    }
    return sizeof pe;
}

/* ---- hand-written lifted probe (audio_stub_test.c pattern) ----------------- */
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

static uint32_t call_import(uint32_t idx, const uint32_t *args, uint32_t n,
                            int *balanced) {
    probe_slot = g_imps[idx].slot;
    probe_n = n;
    if (n) memcpy(probe_args, args, 4u * n);
    probe_esp_after = 0;
    d2r_reg_put(&g_c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    (void)d2r_call_guest(&g_c, 0x00401000u, NULL, 0);
    if (balanced) *balanced = probe_esp_after == probe_esp_before;
    return probe_eax;
}

/* ---- guest data page ----------------------------------------------------- */
#define DATA       0x10000000u
#define GUID_VA    (DATA + 0x100u)
#define OUT_VA     (DATA + 0x200u)
#define WSADATA_VA (DATA + 0x400u)   /* D2R_WSADATA_SIZE = 400 bytes */
#define UNMAPPED   0x50000000u
#define CALLBACK_VA 0x00401234u      /* never invoked */

static void out_set(uint32_t v) { d2r_store32(g_mem, OUT_VA, v, 0); }
static uint32_t out_get(void) { return d2r_load32(g_mem, OUT_VA, 0); }

/* ---- dispatcher contract catalogue: the CURRENT metadata shape ------------ */
#define KO(dll, ord, conv, bytes) {dll, NULL, ord, conv, bytes}
static const d2r_import_contract k_catalogue[] = {
    KO("dsound.dll", 1, D2R_CONTRACT_STDCALL, 12),   /* DirectSoundCreate     */
    KO("dsound.dll", 2, D2R_CONTRACT_STDCALL, 8),    /* DirectSoundEnumerateA */
    KO("ijl11.dll", 2, D2R_CONTRACT_UNKNOWN, -1),    /* observed, unverified  */
    KO("ijl11.dll", 3, D2R_CONTRACT_UNKNOWN, -1),
    KO("ijl11.dll", 5, D2R_CONTRACT_UNKNOWN, -1),
    KO("ws2_32.dll", 9, D2R_CONTRACT_STDCALL, 4),    /* htons                 */
    KO("ws2_32.dll", 16, D2R_CONTRACT_STDCALL, 16),  /* recv                  */
    KO("ws2_32.dll", 115, D2R_CONTRACT_STDCALL, 8),  /* WSAStartup            */
    KO("ws2_32.dll", 116, D2R_CONTRACT_STDCALL, 0),  /* WSACleanup            */
};
#define NK_CAT (sizeof k_catalogue / sizeof k_catalogue[0])

static int  ntraps, nmemtraps;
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
    if (!strstr(first_trap, needle)) {
        fprintf(stderr, "FAIL trap %s lacks \"%s\"\n", first_trap, needle);
        failures++;
    }
}

/* Independent HRESULT arithmetic: MAKE_HRESULT(1, facility, code). */
#define EXP_INVALIDARG    0x80070057u
#define EXP_NOAGGREGATION 0x80040110u
#define EXP_DS_NODRIVER   0x88780078u /* HR(0x878, 120) */

/* ---- 1. table covers exactly the real import table ------------------------ */

static uint32_t dll_rows(const char *dll) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < d2r_ordinal_binding_count(); i++) {
        const d2r_ordinal_binding *b = d2r_ordinal_binding_at(i);
        if (b && strcasecmp(b->dll, dll) == 0) n++;
    }
    return n;
}

static void test_table_census(void) {
    CHECK_EQ(d2r_ordinal_binding_count(), N_ALL);
    CHECK(d2r_ordinal_binding_at(N_ALL) == NULL);
    CHECK_EQ(dll_rows("WS2_32.dll"), N_WS2);
    CHECK_EQ(dll_rows("DSOUND.dll"), N_DS);
    CHECK_EQ(dll_rows("ijl11.dll"), N_IJL);

    CHECK(fixture_sorted_unique(k_ws2_fixture, N_WS2));
    CHECK(fixture_sorted_unique(k_dsound_fixture, N_DS));
    CHECK(fixture_sorted_unique(k_ijl_fixture, N_IJL));

    for (uint32_t i = 0; i < d2r_ordinal_binding_count(); i++) {
        const d2r_ordinal_binding *b = d2r_ordinal_binding_at(i);
        CHECK(b && b->dll && b->proof <= D2R_ORDINAL_PROOF_CATALOGUE);
        if (!b) continue;
        if (strcasecmp(b->dll, "WS2_32.dll") == 0)
            CHECK(fixture_has(k_ws2_fixture, N_WS2, b->ordinal));
        else if (strcasecmp(b->dll, "DSOUND.dll") == 0)
            CHECK(fixture_has(k_dsound_fixture, N_DS, b->ordinal));
        else
            CHECK(fixture_has(k_ijl_fixture, N_IJL, b->ordinal));
        for (uint32_t j = 0; j < i; j++) {   /* identities are unique */
            const d2r_ordinal_binding *a = d2r_ordinal_binding_at(j);
            CHECK(!(strcasecmp(a->dll, b->dll) == 0 &&
                    a->ordinal == b->ordinal));
        }
    }
    /* and every fixture ordinal has its row */
    for (uint32_t i = 0; i < N_WS2; i++)
        CHECK(d2r_ordinal_binding_find("WS2_32.dll", k_ws2_fixture[i]));
    for (uint32_t i = 0; i < N_DS; i++)
        CHECK(d2r_ordinal_binding_find("DSOUND.dll", k_dsound_fixture[i]));
    for (uint32_t i = 0; i < N_IJL; i++)
        CHECK(d2r_ordinal_binding_find("ijl11.dll", k_ijl_fixture[i]));

    /* row shapes per DLL contract */
    for (uint32_t i = 0; i < d2r_ordinal_binding_count(); i++) {
        const d2r_ordinal_binding *b = d2r_ordinal_binding_at(i);
        if (!b) continue;
        if (strcasecmp(b->dll, "WS2_32.dll") == 0) {
            CHECK(b->name && !b->fn);            /* identity-only row     */
            CHECK(b->proof == D2R_ORDINAL_PROOF_CATALOGUE);
        } else if (strcasecmp(b->dll, "DSOUND.dll") == 0) {
            CHECK(b->name && !b->fn);
            CHECK(b->proof == D2R_ORDINAL_PROOF_CATALOGUE);
            CHECK((b->ordinal == 1 && b->nargs == 3 &&
                   strcmp(b->name, "DirectSoundCreate") == 0) ||
                  (b->ordinal == 2 && b->nargs == 2 &&
                   strcmp(b->name, "DirectSoundEnumerateA") == 0));
        } else {
            CHECK(!b->name && b->fn);            /* unknown identity,     */
            CHECK(b->nargs == 0);                /* direct PENDING body   */
            CHECK(b->proof == D2R_ORDINAL_PROOF_PENDING);
        }
    }

    /* lookup is dll-case-insensitive, exact-ordinal, and refuse strangers */
    CHECK(d2r_ordinal_binding_find(NULL, 1) == NULL);
    CHECK(d2r_ordinal_binding_find("WS2_32.dll", 0) == NULL);
    CHECK(d2r_ordinal_binding_find("ws2_32.DLL", 115) != NULL);
    CHECK(d2r_ordinal_binding_find("WSOCK32.dll", 115) == NULL);
    CHECK(d2r_ordinal_binding_find("DSOUND.dll", 3) == NULL);
    CHECK(d2r_ordinal_binding_find("ijl11.dll", 1) == NULL);
    CHECK(d2r_ordinal_binding_find("ijl11.dll", 4) == NULL);
}

/* ---- 2. name↔ordinal parity with both socket lanes ------------------------ */

static void test_parity(void) {
    uint32_t n = 0;
    const d2r_socket_stub_adapter *stub = d2r_socket_stub_table(&n);
    CHECK_EQ(n, N_WS2);                      /* same 24-entry surface      */
    uint32_t ln = 0;
    const d2r_socket_stub_adapter *live = d2r_winsock_table(&ln);

    for (uint32_t i = 0; i < d2r_ordinal_binding_count(); i++) {
        const d2r_ordinal_binding *b = d2r_ordinal_binding_at(i);
        if (!b || strcasecmp(b->dll, "WS2_32.dll") != 0) continue;
        d2r_ordinal_resolve r;
        CHECK_EQ(d2r_ordinal_binding_resolve("WS2_32.dll", b->ordinal, &r), 0);
        CHECK(r.fn && r.name && strcmp(r.name, b->name) == 0);
        CHECK_EQ(r.nargs, b->nargs);
        CHECK(r.proof == D2R_ORDINAL_PROOF_CATALOGUE);
        /* the NAME-keyed row of the offline lane binds the SAME handler */
        const d2r_socket_stub_adapter *by_name = NULL, *by_ord = NULL;
        for (uint32_t j = 0; j < n; j++) {
            if (strcmp(stub[j].name, b->name) == 0) by_name = &stub[j];
            if (stub[j].ordinal == b->ordinal) by_ord = &stub[j];
        }
        CHECK(by_name && by_ord);
        if (!by_name || !by_ord) continue;
        CHECK(strcmp(by_name->name, by_ord->name) == 0);
        CHECK_EQ(by_name->ordinal, by_ord->ordinal);
        CHECK(by_name->fn == r.fn);          /* resolved == name-keyed     */
        CHECK_EQ(by_name->nargs, r.nargs);
        /* the live lane pairs the same name with the same ordinal */
        int live_seen = 0;
        for (uint32_t j = 0; j < ln; j++)
            if (live[j].ordinal == b->ordinal) {
                live_seen = 1;
                CHECK(strcmp(live[j].name, b->name) == 0);
                CHECK_EQ(live[j].nargs, b->nargs);
            }
        CHECK(live_seen);
    }
    /* resolve tolerates out == NULL and the exe's exact dll spelling */
    CHECK_EQ(d2r_ordinal_binding_resolve("ws2_32.dll", 115, NULL), 0);
    CHECK_EQ(d2r_ordinal_binding_resolve(NULL, 115, NULL), -1);

    /* unknown ordinals: documented failure, zeroed output. Includes WS2_32
     * ordinals that exist on Windows but are NOT imported by this binary. */
    static const uint32_t absent[] = {7, 8, 14, 17, 20, 22, 24, 53, 100,
                                      999, 0xFFFF, 0x10000};
    for (uint32_t i = 0; i < sizeof absent / sizeof absent[0]; i++) {
        CHECK(d2r_ordinal_binding_find("WS2_32.dll", absent[i]) == NULL);
        d2r_ordinal_resolve r;
        CHECK_EQ(d2r_ordinal_binding_resolve("WS2_32.dll", absent[i], &r), -1);
        CHECK(!r.fn && !r.name && !r.nargs && !r.proof);
    }
}

/* ---- 3. ijl11 rows: direct PENDING bodies, never registered --------------- */

static void test_ijl_pending(void) {
    static const uint32_t ords[] = {2, 3, 5};
    for (uint32_t i = 0; i < sizeof ords / sizeof ords[0]; i++) {
        d2r_ordinal_resolve r;
        CHECK_EQ(d2r_ordinal_binding_resolve("ijl11.dll", ords[i], &r), 0);
        CHECK(r.fn && !r.name && !r.nargs);
        CHECK(r.proof == D2R_ORDINAL_PROOF_PENDING);
        CHECK_EQ(r.fn(NULL, NULL), 0);       /* honest 0/NULL failure body */
    }
}

/* ---- 4. end to end through the real dispatcher ---------------------------- */

static void test_end_to_end(void) {
    d2r_socket_stub_reset();
    CHECK_EQ(d2r_register_socket_stubs(), N_WS2);

    /* Before init: the DSOUND ordinal imports have no shim — the exact gap
     * ADAPTER_DEBT.md ranks #1/#2 (90 frozen reports each). */
    uint32_t a[3] = {0, OUT_VA, 0};
    d2r_dispatch_stats before = d2r_dispatch_get_stats();
    ntraps = 0;
    out_set(0xDEADBEEFu);
    (void)call_import(I_DS1, a, 3, NULL);
    expect_trap("DSOUND.dll!#1");
    expect_trap("has no registered shim");
    CHECK_EQ(out_get(), 0xDEADBEEFu);        /* untouched */
    ntraps = 0;
    (void)call_import(I_DS2, a, 2, NULL);
    expect_trap("DSOUND.dll!#2");
    d2r_dispatch_stats after = d2r_dispatch_get_stats();
    CHECK_EQ(after.unresolved - before.unresolved, 2);
    CHECK_EQ(after.shim_calls - before.shim_calls, 0);

    /* init(): one call binds the census-verified DSOUND mapping. */
    CHECK(d2r_ordinal_bindings_init() == 0);
    CHECK(d2r_ordinal_bindings_init() == 0); /* idempotent (replaces) */

    int bal;
    d2r_audio_stub_reset_counts();
    ntraps = 0;
    out_set(0xDEADBEEFu);
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_DS_NODRIVER);
    CHECK(bal);                              /* stdcall 12 bytes popped  */
    CHECK_EQ(out_get(), 0);                  /* *ppDS cleared, no object */
    a[0] = GUID_VA;
    out_set(0xDEADBEEFu);
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_DS_NODRIVER);
    CHECK_EQ(out_get(), 0);
    d2r_store32(g_mem, GUID_VA, 1, 0);       /* a mapped "GUID" range    */
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_DS_NODRIVER);
    a[0] = UNMAPPED;                         /* bad GUID pointer         */
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_INVALIDARG);
    a[0] = 0; a[2] = GUID_VA;                /* aggregation requested    */
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_NOAGGREGATION);
    a[1] = 0; a[2] = 0;                      /* NULL ppDS                */
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_INVALIDARG);
    CHECK_EQ(d2r_audio_stub_dsound_create_calls(), 6); /* counts every call */
    uint32_t e[2] = {CALLBACK_VA, 0};
    CHECK_EQ(call_import(I_DS2, e, 2, &bal), EXP_DS_NODRIVER);
    CHECK(bal);
    e[0] = 0;
    CHECK_EQ(call_import(I_DS2, e, 2, &bal), EXP_INVALIDARG);
    CHECK_EQ(d2r_audio_stub_dsound_enumerate_calls(), 2);
    CHECK_EQ(ntraps, 0);
    CHECK_EQ(nmemtraps, 0);

    /* The helper mirrors the audio-stub contract exactly. */
    CHECK(d2r_ordinal_bindings_register_dsound(0, 2) == -1);
    CHECK(d2r_ordinal_bindings_register_dsound(1, 0) == -1);
    CHECK(d2r_ordinal_bindings_register_dsound(2, 2) == -1);
    /* swapped mapping binds but the catalogue refuses it at call time */
    CHECK(d2r_ordinal_bindings_register_dsound(2, 1) == 0);
    ntraps = 0;
    a[0] = 0; a[1] = OUT_VA; a[2] = 0;
    (void)call_import(I_DS1, a, 3, NULL);
    expect_trap("contract is stdcall/12 bytes but the shim is registered "
                "stdcall/2");
    CHECK(d2r_ordinal_bindings_init() == 0); /* restore the census mapping */

    /* WS2_32 parity pays off behaviorally: ordinal-only imports bind and
     * behave through the same handlers the name-keyed path resolves. */
    uint32_t w[2] = {0x0202u, WSADATA_VA};   /* WSAStartup(2.2)          */
    CHECK_EQ(call_import(21, w, 2, &bal), 0);/* fixture index of 115     */
    CHECK(bal);
    CHECK_EQ(d2r_load16(g_mem, WSADATA_VA, 0), 0x0202u);
    CHECK_EQ(d2r_load8(g_mem, WSADATA_VA + 4, 0), (uint8_t)'d');
    uint32_t hx[1] = {0x1234u};              /* htons                    */
    CHECK_EQ(call_import(6, hx, 1, &bal), 0x3412u);
    CHECK(bal);
    uint32_t rv[4] = {0, 0, 0, 0};           /* recv: offline -> NETDOWN */
    CHECK_EQ(call_import(12, rv, 4, &bal), 0xFFFFFFFFu);
    CHECK(bal);
    CHECK_EQ(d2r_GetLastError(), 10050u);    /* WSAENETDOWN              */
    CHECK_EQ(call_import(22, NULL, 0, &bal), 0);  /* WSACleanup(), pops 0 */
    CHECK(bal);

    /* ijl11 stays unregistered: loud trap by name, guest memory untouched */
    for (uint32_t i = 0; i < N_IJL; i++) {
        ntraps = 0;
        out_set(0xDEADBEEFu);
        uint32_t junk[3] = {UNMAPPED, UNMAPPED + 4, UNMAPPED + 8};
        (void)call_import(I_IJL0 + i, junk, 3, NULL);
        char needle[32];
        snprintf(needle, sizeof needle, "ijl11.dll!#%u", k_ijl_fixture[i]);
        expect_trap(needle);
        expect_trap("has no registered shim");
        CHECK_EQ(out_get(), 0xDEADBEEFu);
    }
    CHECK_EQ(after.shim_calls < d2r_dispatch_get_stats().shim_calls, 1);
    d2r_socket_stub_reset();
}

/* ---- main ------------------------------------------------------------------ */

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

    CHECK(d2r_mem_map(g_mem, DATA, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_dispatch_init(g_mem, targets, 1);
    CHECK(d2r_dispatch_add_image(img) == 0);
    d2r_shim_reset();
    d2r_dispatch_set_contracts(k_catalogue, (uint32_t)NK_CAT);
    CHECK(d2r_thread_setup_main(&g_c, g_mem) == 0);

    test_table_census();
    test_parity();
    test_ijl_pending();
    test_end_to_end();

    d2r_pe_destroy(img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_shim_reset();
    d2r_mem_destroy(g_mem);
    if (failures) {
        fprintf(stderr, "ordinal bindings: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("ordinal bindings: PASS");
    return 0;
}
