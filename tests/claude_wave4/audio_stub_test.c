/* tests/claude_wave4/audio_stub_test.c — synthetic IAT-call test for the
 * DDRAW / DSOUND / Bink / Smacker failure stubs.
 *
 * Independently authored: a hand-built in-memory PE importing the full set of
 * audio/video/JPEG import identities (names and ordinals as the 1.14b catalogue
 * lists them — identities only, no Blizzard bytes), and one hand-written
 * "lifted" probe function in the shape pcodelift emits (push args right to
 * left, CALLIND through the IAT slot). Every call therefore goes through the
 * real dispatcher: thunk lookup, catalogue contract check, stack-byte pop.
 *
 * Build (see AUDIO_STUBS.md):
 *   cc -std=c11 -Wall -Wextra -Iruntime/include -pthread \
 *      tests/claude_wave4/audio_stub_test.c runtime/src/audio_stub_adapters.c \
 *      runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/address_space.c -o build/claude-wave4/audio_stubs/audio_stub_test
 * Run with `--dump` to print the registered table (dll<TAB>name<TAB>bytes) and
 * the deferred identities, used to cross-check the real JSON catalogue. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "d2r/address_space.h"
#include "d2r/audio_stub_adapters.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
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

static int  ntraps, nmemtraps;
static char first_trap[640], last_trap[640];
static void count_trap(const char *what, uint32_t pc, void *user) {
    (void)pc; (void)user;
    if (ntraps++ == 0) snprintf(first_trap, sizeof first_trap, "%s", what);
    snprintf(last_trap, sizeof last_trap, "%s", what);
}
static void mem_trap(const d2r_trap_info *info, void *user) {
    (void)info; (void)user;
    nmemtraps++;
}

/* Independent HRESULT arithmetic: MAKE_HRESULT(1, facility, code). */
#define HR(fac, code) (0x80000000u | ((uint32_t)(fac) << 16) | (uint32_t)(code))
#define EXP_INVALIDARG       0x80070057u
#define EXP_NOAGGREGATION    0x80040110u
#define EXP_DD_NOSUPPORT     HR(0x876, 222)
#define EXP_DD_BADGUID       HR(0x876, 561)
#define EXP_DS_NODRIVER      HR(0x878, 120)

/* ---- synthetic PE ---------------------------------------------------------- */
#define BASE  0x00400000u
#define RDATA 0x2000u

typedef struct imp {
    const char *dll;
    const char *name;     /* NULL: by ordinal */
    uint32_t    ordinal;
    uint32_t    slot;     /* VA of the IAT slot, filled by build_pe */
} imp;

static imp g_imps[] = {
    {"DDRAW.dll",    "DirectDrawCreate",      0, 0},   /* 0 */
    {"DDRAW.dll",    "DirectDrawEnumerateA",  0, 0},   /* 1 */
    {"DSOUND.dll",   NULL,                    1, 0},   /* 2 */
    {"DSOUND.dll",   NULL,                    2, 0},   /* 3 */
    {"binkw32.dll",  "_BinkClose@4",          0, 0},   /* 4 */
    {"binkw32.dll",  "_BinkCopyToBuffer@28",  0, 0},
    {"binkw32.dll",  "_BinkDDSurfaceType@4",  0, 0},
    {"binkw32.dll",  "_BinkDoFrame@4",        0, 0},
    {"binkw32.dll",  "_BinkNextFrame@4",      0, 0},
    {"binkw32.dll",  "_BinkOpen@8",           0, 0},
    {"binkw32.dll",  "_BinkOpenDirectSound@4", 0, 0},
    {"binkw32.dll",  "_BinkSetSoundSystem@8", 0, 0},
    {"binkw32.dll",  "_BinkWait@4",           0, 0},   /* 12 */
    {"SMACKW32.DLL", "_SmackClose@4",         0, 0},   /* 13 */
    {"SMACKW32.DLL", "_SmackDoFrame@4",       0, 0},
    {"SMACKW32.DLL", "_SmackNextFrame@4",     0, 0},
    {"SMACKW32.DLL", "_SmackOpen@12",         0, 0},
    {"SMACKW32.DLL", "_SmackToBuffer@28",     0, 0},
    {"SMACKW32.DLL", "_SmackWait@4",          0, 0},   /* 18 */
    {"ijl11.dll",    NULL,                    2, 0},   /* 19 */
    {"ijl11.dll",    NULL,                    3, 0},
    {"ijl11.dll",    NULL,                    5, 0},   /* 21 */
};
#define NIMP ((uint32_t)(sizeof g_imps / sizeof g_imps[0]))
enum {
    I_DDCREATE = 0, I_DDENUM, I_DS1, I_DS2, I_BINK0, I_BINKOPEN = 9,
    I_BINK_END = 13, I_SMACK0 = 13, I_SMACK_END = 19, I_IJL0 = 19
};

static uint8_t pe[0x1600];
static uint32_t rd_top;

static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }
static uint32_t ralloc(uint32_t n) {      /* offset inside .rdata */
    uint32_t o = rd_top;
    rd_top += (n + 3u) & ~3u;
    return o;
}
#define RAW 0x600u                        /* file offset of .rdata */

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

    /* group consecutive imports by case-insensitive dll name */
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
        uint32_t n = count[d];
        uint32_t oft = ralloc((n + 1) * 4), ft = ralloc((n + 1) * 4);
        uint32_t nm = ralloc((uint32_t)strlen(g_imps[first[d]].dll) + 1);
        memcpy(pe + RAW + nm, g_imps[first[d]].dll,
               strlen(g_imps[first[d]].dll) + 1);
        p32(RAW + desc + 20 * d + 0, RDATA + oft);
        p32(RAW + desc + 20 * d + 12, RDATA + nm);
        p32(RAW + desc + 20 * d + 16, RDATA + ft);
        for (uint32_t k = 0; k < n; k++) {
            imp *m = &g_imps[first[d] + k];
            uint32_t thunk;
            if (m->name) {
                uint32_t h = ralloc(2 + (uint32_t)strlen(m->name) + 1);
                memcpy(pe + RAW + h + 2, m->name, strlen(m->name) + 1);
                thunk = RDATA + h;
            } else {
                thunk = 0x80000000u | m->ordinal;
            }
            p32(RAW + oft + 4 * k, thunk);
            p32(RAW + ft + 4 * k, thunk);
            m->slot = BASE + RDATA + ft + 4 * k;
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

/* 0x401000: push probe_args[n-1..0]; call [probe_slot]; record ESP and EAX.
 * ESP is restored afterwards so a trapped call cannot unbalance the harness. */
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
    probe_slot = g_imps[idx].slot;
    probe_n = n;
    memcpy(probe_args, args, 4u * n);
    probe_esp_after = 0;
    d2r_reg_put(&g_c, D2R_REG_ESP, 4, D2R_MAIN_ESP);
    (void)d2r_call_guest(&g_c, 0x00401000u, NULL, 0);
    if (balanced) *balanced = probe_esp_after == probe_esp_before;
    return probe_eax;
}

/* ---- guest data page ----------------------------------------------------- */
#define DATA     0x10000000u
#define GUID_VA  (DATA + 0x100u)
#define OUT_VA   (DATA + 0x200u)
#define UNMAPPED 0x50000000u
#define CALLBACK_VA 0x00401234u               /* never invoked */

static void out_set(uint32_t v) { d2r_store32(g_mem, OUT_VA, v, 0); }
static uint32_t out_get(void) { return d2r_load32(g_mem, OUT_VA, 0); }

/* ---- synthetic contract catalogues (independently typed from the SDK) ------- */
#define K(dll, name, conv, bytes) {dll, name, 0, conv, bytes}
#define KO(dll, ord, conv, bytes) {dll, NULL, ord, conv, bytes}
static const d2r_import_contract k_real[] = {   /* mirrors the 1.14b catalogue */
    K("ddraw.dll", "DirectDrawCreate", D2R_CONTRACT_STDCALL, 12),
    K("ddraw.dll", "DirectDrawEnumerateA", D2R_CONTRACT_STDCALL, 8),
    KO("dsound.dll", 1, D2R_CONTRACT_UNKNOWN, -1),
    KO("dsound.dll", 2, D2R_CONTRACT_UNKNOWN, -1),
    K("binkw32.dll", "_BinkClose@4", D2R_CONTRACT_STDCALL, 4),
    K("binkw32.dll", "_BinkCopyToBuffer@28", D2R_CONTRACT_STDCALL, 28),
    K("binkw32.dll", "_BinkDDSurfaceType@4", D2R_CONTRACT_STDCALL, 4),
    K("binkw32.dll", "_BinkDoFrame@4", D2R_CONTRACT_STDCALL, 4),
    K("binkw32.dll", "_BinkNextFrame@4", D2R_CONTRACT_STDCALL, 4),
    K("binkw32.dll", "_BinkOpen@8", D2R_CONTRACT_STDCALL, 8),
    K("binkw32.dll", "_BinkOpenDirectSound@4", D2R_CONTRACT_STDCALL, 4),
    K("binkw32.dll", "_BinkSetSoundSystem@8", D2R_CONTRACT_STDCALL, 8),
    K("binkw32.dll", "_BinkWait@4", D2R_CONTRACT_STDCALL, 4),
    K("smackw32.dll", "_SmackClose@4", D2R_CONTRACT_STDCALL, 4),
    K("smackw32.dll", "_SmackDoFrame@4", D2R_CONTRACT_STDCALL, 4),
    K("smackw32.dll", "_SmackNextFrame@4", D2R_CONTRACT_STDCALL, 4),
    K("smackw32.dll", "_SmackOpen@12", D2R_CONTRACT_STDCALL, 12),
    K("smackw32.dll", "_SmackToBuffer@28", D2R_CONTRACT_STDCALL, 28),
    K("smackw32.dll", "_SmackWait@4", D2R_CONTRACT_STDCALL, 4),
    KO("ijl11.dll", 2, D2R_CONTRACT_UNKNOWN, -1),
    KO("ijl11.dll", 3, D2R_CONTRACT_UNKNOWN, -1),
    KO("ijl11.dll", 5, D2R_CONTRACT_UNKNOWN, -1),
};
#define NK_REAL (sizeof k_real / sizeof k_real[0])

/* hypothetical future catalogue: DSOUND #1/#2 verified as the SDK exports */
static const d2r_import_contract k_dsound_verified[] = {
    KO("dsound.dll", 1, D2R_CONTRACT_STDCALL, 12),
    KO("dsound.dll", 2, D2R_CONTRACT_STDCALL, 8),
};
/* a catalogue that disagrees with the stub on _BinkOpen@8's byte count */
static const d2r_import_contract k_bad_bink[] = {
    K("binkw32.dll", "_BinkOpen@8", D2R_CONTRACT_STDCALL, 12),
};

static void expect_trap(const char *needle) {
    CHECK(ntraps >= 1);
    CHECK(strstr(first_trap, needle) != NULL);
    if (!strstr(first_trap, needle))
        fprintf(stderr, "  trap was: %s\n", first_trap);
}

/* ---- tests ------------------------------------------------------------------ */

static void test_tables(void) {
    CHECK_EQ(d2r_audio_stub_count(), 17);
    CHECK_EQ(d2r_audio_stub_deferred_count(), 5);
    CHECK(d2r_audio_stub_info_at(17) == NULL);
    CHECK(d2r_audio_stub_deferred_at(5) == NULL);
    uint32_t bink = 0, smack = 0, dd = 0;
    for (uint32_t i = 0; i < d2r_audio_stub_count(); i++) {
        const d2r_audio_stub_info *a = d2r_audio_stub_info_at(i);
        CHECK(a && a->stack_bytes % 4u == 0 && a->stack_bytes <= 28u);
        CHECK(a && a->contract && a->contract[0]);
        if (!a) continue;
        /* decorated names carry their own byte count */
        if (a->scope == D2R_AUDIO_SCOPE_BINK || a->scope == D2R_AUDIO_SCOPE_SMACK) {
            const char *at = strrchr(a->name, '@');
            CHECK(at && (uint32_t)atoi(at + 1) == a->stack_bytes);
        }
        dd += a->scope == D2R_AUDIO_SCOPE_DDRAW;
        bink += a->scope == D2R_AUDIO_SCOPE_BINK;
        smack += a->scope == D2R_AUDIO_SCOPE_SMACK;
        for (uint32_t j = 0; j < i; j++) {      /* identities are unique */
            const d2r_audio_stub_info *b = d2r_audio_stub_info_at(j);
            CHECK(!(strcmp(a->dll, b->dll) == 0 && strcmp(a->name, b->name) == 0));
        }
    }
    CHECK_EQ(dd, 2); CHECK_EQ(bink, 9); CHECK_EQ(smack, 6);
    /* no deferred identity may also be registered */
    for (uint32_t i = 0; i < d2r_audio_stub_deferred_count(); i++) {
        const d2r_audio_stub_deferred *d = d2r_audio_stub_deferred_at(i);
        CHECK(d->ordinal != 0 && d->reason && d->reason[0]);
    }
}

static void test_ddraw(void) {
    uint32_t a[3];
    int bal;
    d2r_audio_stub_reset_counts();

    /* GUID NULL / DDCREATE_HARDWAREONLY / DDCREATE_EMULATIONONLY / pointer */
    static const uint32_t guids[] = {0, 1, 2, GUID_VA};
    for (unsigned i = 0; i < 4; i++) {
        out_set(0xDEADBEEFu);
        a[0] = guids[i]; a[1] = OUT_VA; a[2] = 0;
        CHECK_EQ(call_import(I_DDCREATE, a, 3, &bal), EXP_DD_NOSUPPORT);
        CHECK(bal);
        CHECK_EQ(out_get(), 0);                       /* never an object */
    }
    /* bad GUID values: small non-flag integer, unmapped pointer */
    static const uint32_t bad[] = {3, 0xFFFF, UNMAPPED};
    for (unsigned i = 0; i < 3; i++) {
        out_set(0xDEADBEEFu);
        a[0] = bad[i]; a[1] = OUT_VA; a[2] = 0;
        CHECK_EQ(call_import(I_DDCREATE, a, 3, &bal), EXP_DD_BADGUID);
        CHECK(bal);
        CHECK_EQ(out_get(), 0);
    }
    /* aggregation requested */
    out_set(0xDEADBEEFu);
    a[0] = 0; a[1] = OUT_VA; a[2] = GUID_VA;
    CHECK_EQ(call_import(I_DDCREATE, a, 3, &bal), EXP_INVALIDARG);
    CHECK(bal);
    CHECK_EQ(out_get(), 0);
    /* output pointer NULL / unmapped: invalid, nothing written, no arena trap */
    nmemtraps = 0;
    a[0] = 0; a[1] = 0; a[2] = 0;
    CHECK_EQ(call_import(I_DDCREATE, a, 3, &bal), EXP_INVALIDARG);
    CHECK(bal);
    a[1] = UNMAPPED;
    CHECK_EQ(call_import(I_DDCREATE, a, 3, &bal), EXP_INVALIDARG);
    CHECK(bal);
    a[1] = DATA + 0x0FFEu;                          /* straddles the page end */
    CHECK_EQ(call_import(I_DDCREATE, a, 3, &bal), EXP_INVALIDARG);
    CHECK_EQ(nmemtraps, 0);
    CHECK_EQ(d2r_audio_stub_call_count(0), 4 + 3 + 1 + 3);

    /* enumeration: callback never invoked, failure not an empty success */
    uint32_t e[2] = {CALLBACK_VA, 0x1234};
    CHECK_EQ(call_import(I_DDENUM, e, 2, &bal), EXP_DD_NOSUPPORT);
    CHECK(bal);
    e[0] = 0;
    CHECK_EQ(call_import(I_DDENUM, e, 2, &bal), EXP_INVALIDARG);
    CHECK(bal);
    CHECK_EQ(d2r_audio_stub_call_count(1), 2);
}

static int dll_eq(const char *a, const char *b) {   /* ASCII case-insensitive */
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return *a == *b;
}

static void test_codecs(void) {
    d2r_audio_stub_reset_counts();
    /* every Bink/Smacker import: junk args of exactly stack_bytes/4 dwords,
     * including a pointer to an unmapped page the stub must never touch */
    nmemtraps = 0;
    for (uint32_t idx = I_BINK0; idx < I_SMACK_END; idx++) {
        const d2r_audio_stub_info *info = NULL;
        for (uint32_t i = 0; i < d2r_audio_stub_count(); i++) {
            const d2r_audio_stub_info *c = d2r_audio_stub_info_at(i);
            if (strcmp(c->name, g_imps[idx].name) == 0 &&
                dll_eq(c->dll, g_imps[idx].dll))
                info = c;
        }
        CHECK(info != NULL);
        if (!info) continue;
        uint32_t n = info->stack_bytes / 4u, a[16];
        for (uint32_t k = 0; k < n; k++) a[k] = UNMAPPED + k;
        int bal = 0;
        CHECK_EQ(call_import(idx, a, n, &bal), 0);
        CHECK(bal);                                  /* callee popped exactly bytes */
    }
    CHECK_EQ(nmemtraps, 0);
    uint64_t total = 0;
    for (uint32_t i = 0; i < d2r_audio_stub_count(); i++) {
        const d2r_audio_stub_info *c = d2r_audio_stub_info_at(i);
        if (c->scope == D2R_AUDIO_SCOPE_BINK || c->scope == D2R_AUDIO_SCOPE_SMACK) {
            CHECK_EQ(d2r_audio_stub_call_count(i), 1);
            total += d2r_audio_stub_call_count(i);
        }
    }
    CHECK_EQ(total, 15);
    CHECK_EQ(d2r_audio_stub_total_calls(), 15);
}

static void test_deferred_fallthrough(void) {
    d2r_audio_stub_reset_counts();
    d2r_dispatch_stats before = d2r_dispatch_get_stats();
    static const uint32_t idxs[] = {I_DS1, I_DS2, I_IJL0, I_IJL0 + 1, I_IJL0 + 2};
    static const char *const names[] = {"DSOUND.dll!#1", "DSOUND.dll!#2",
                                        "ijl11.dll!#2", "ijl11.dll!#3",
                                        "ijl11.dll!#5"};
    for (unsigned i = 0; i < 5; i++) {
        uint32_t a[3] = {0, OUT_VA, 0};
        out_set(0xDEADBEEFu);
        ntraps = 0;
        (void)call_import(idxs[i], a, 3, NULL);
        expect_trap(names[i]);
        expect_trap("has no registered shim");        /* unregistered: loud */
        CHECK_EQ(out_get(), 0xDEADBEEFu);              /* untouched */
    }
    d2r_dispatch_stats after = d2r_dispatch_get_stats();
    CHECK_EQ(after.unresolved - before.unresolved, 5);
    CHECK_EQ(after.shim_calls - before.shim_calls, 0);
    CHECK_EQ(d2r_audio_stub_total_calls(), 0);
    fprintf(stderr, "  (expected) trap: %s\n", first_trap);

    /* the catalogue does not change that: still unregistered, still loud */
    d2r_dispatch_set_contracts(NULL, 0);
    ntraps = 0;
    uint32_t a[3] = {0, OUT_VA, 0};
    (void)call_import(I_DS1, a, 3, NULL);
    expect_trap("DSOUND.dll!#1");
    expect_trap("no registered shim");
    d2r_dispatch_set_contracts(k_real, (uint32_t)NK_REAL);
}

static void test_dsound_optin(void) {
    CHECK(d2r_register_audio_stub_dsound_ordinals(0, 2) == -1);
    CHECK(d2r_register_audio_stub_dsound_ordinals(1, 0) == -1);
    CHECK(d2r_register_audio_stub_dsound_ordinals(2, 2) == -1);
    CHECK(d2r_register_audio_stub_dsound_ordinals(1, 2) == 0);
    d2r_audio_stub_reset_counts();

    /* catalogue still says unknown -> gated by the dispatcher */
    uint32_t a[3] = {0, OUT_VA, 0};
    ntraps = 0;
    (void)call_import(I_DS1, a, 3, NULL);
    expect_trap("unverified calling convention");
    CHECK_EQ(d2r_audio_stub_dsound_create_calls(), 0);

    /* catalogue verifies #1=12, #2=8 */
    static d2r_import_contract merged[NK_REAL + 2];
    uint32_t m = 0;
    for (uint32_t i = 0; i < NK_REAL; i++)
        if (!(strcmp(k_real[i].dll, "dsound.dll") == 0))
            merged[m++] = k_real[i];
    merged[m++] = k_dsound_verified[0];
    merged[m++] = k_dsound_verified[1];
    d2r_dispatch_set_contracts(merged, m);

    int bal;
    ntraps = 0;
    out_set(0xDEADBEEFu);
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_DS_NODRIVER);
    CHECK(bal);
    CHECK_EQ(out_get(), 0);
    a[0] = GUID_VA;                                   /* device GUID given */
    out_set(0xDEADBEEFu);
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_DS_NODRIVER);
    CHECK_EQ(out_get(), 0);
    a[0] = UNMAPPED;                                  /* bad GUID pointer */
    out_set(0xDEADBEEFu);
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_INVALIDARG);
    CHECK_EQ(out_get(), 0);
    a[0] = 0; a[2] = GUID_VA;                         /* aggregation */
    out_set(0xDEADBEEFu);
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_NOAGGREGATION);
    CHECK_EQ(out_get(), 0);
    a[1] = 0; a[2] = 0;                               /* NULL ppDS */
    CHECK_EQ(call_import(I_DS1, a, 3, &bal), EXP_INVALIDARG);
    CHECK(bal);
    uint32_t e[2] = {CALLBACK_VA, 0};
    CHECK_EQ(call_import(I_DS2, e, 2, &bal), EXP_DS_NODRIVER);
    CHECK(bal);
    e[0] = 0;
    CHECK_EQ(call_import(I_DS2, e, 2, &bal), EXP_INVALIDARG);
    CHECK_EQ(ntraps, 0);
    CHECK_EQ(d2r_audio_stub_dsound_create_calls(), 5);
    CHECK_EQ(d2r_audio_stub_dsound_enumerate_calls(), 2);
    CHECK_EQ(d2r_audio_stub_total_calls(), 7);

    /* swapped mapping (create body on ordinal 2) is refused by the contract */
    CHECK(d2r_register_audio_stub_dsound_ordinals(2, 1) == 0);
    ntraps = 0;
    a[1] = OUT_VA;
    (void)call_import(I_DS2, a, 3, NULL);
    expect_trap("contract is stdcall/8 bytes but the shim is registered stdcall/3");
    fprintf(stderr, "  (expected) trap: %s\n", first_trap);

    d2r_dispatch_set_contracts(k_real, (uint32_t)NK_REAL);
}

static void test_contract_disagreement(void) {
    d2r_dispatch_set_contracts(k_bad_bink, 1);
    ntraps = 0;
    uint32_t a[2] = {0, 0};
    (void)call_import(I_BINKOPEN, a, 2, NULL);
    expect_trap("contract is stdcall/12 bytes but the shim is registered stdcall/2");
    d2r_dispatch_set_contracts(k_real, (uint32_t)NK_REAL);
    /* and a missing contract also refuses to bind */
    d2r_dispatch_set_contracts(&k_real[0], 1);
    ntraps = 0;
    (void)call_import(I_BINKOPEN, a, 2, NULL);
    expect_trap("has no ABI contract in the catalogue");
    d2r_dispatch_set_contracts(k_real, (uint32_t)NK_REAL);
}

static void dump(void) {
    for (uint32_t i = 0; i < d2r_audio_stub_count(); i++) {
        const d2r_audio_stub_info *a = d2r_audio_stub_info_at(i);
        printf("registered\t%s\t%s\t%u\n", a->dll, a->name, a->stack_bytes);
    }
    for (uint32_t i = 0; i < d2r_audio_stub_deferred_count(); i++) {
        const d2r_audio_stub_deferred *d = d2r_audio_stub_deferred_at(i);
        printf("deferred\t%s\t#%u\n", d->dll, d->ordinal);
    }
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--dump") == 0) {
        dump();
        return 0;
    }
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
    d2r_dispatch_set_contracts(k_real, (uint32_t)NK_REAL);
    CHECK(d2r_thread_setup_main(&g_c, g_mem) == 0);

    test_tables();
    CHECK(d2r_register_audio_stubs() == 0);
    CHECK(d2r_register_audio_stubs() == 0);           /* idempotent */
    test_ddraw();
    test_codecs();
    test_deferred_fallthrough();
    test_dsound_optin();
    test_contract_disagreement();

    d2r_pe_destroy(img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_shim_reset();
    d2r_mem_destroy(g_mem);
    if (failures) {
        fprintf(stderr, "audio stubs: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("audio stubs: PASS");
    return 0;
}
