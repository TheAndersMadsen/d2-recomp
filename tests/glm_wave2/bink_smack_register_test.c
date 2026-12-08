/* tests/glm_wave2/bink_smack_register_test.c — parity + behaviour proof for
 * the opt-in binkw32/smackw32 name-keyed registrar
 * (runtime/src/bink_smack_register.c, docs/fleet/BINK_SMACK_REGISTER.md).
 *
 * Independently authored, mirroring tests/claude_wave4/audio_stub_test.c:
 * a hand-built in-memory PE importing the fifteen name-keyed codec imports
 * (identities only, no Blizzard bytes) plus one NON-imported export name
 * (_BinkGetError@0) that must never bind, and a hand-written "lifted" probe
 * that calls each import through the real dispatcher (thunk lookup, catalogue
 * contract check, stdcall stack pop).
 *
 * It answers, with evidence:
 *   1. characterization — d2r_register_audio_stubs() binds all fifteen
 *      names and each answers through the dispatch surface;
 *   2. opt-in registrar — d2r_register_bink_smack_stubs() replaces those
 *      bodies, keeps every guest-visible EAX at 0, and counts calls,
 *      refusals and alien handles honestly;
 *   3. parity — module table == audio-stub table == transcript of the
 *      SIDECAR_ABI.md must-implement subset == (when the read-only
 *      priv/game/1.14d/Game.exe is present) the real IAT, each name exactly
 *      once, no extras; a non-imported name never registers and traps loudly.
 *
 * Build + run (see docs/fleet/BINK_SMACK_REGISTER.md):
 *   cc -std=c11 -Wall -Wextra -Werror -Iruntime/include -pthread \
 *      tests/glm_wave2/bink_smack_register_test.c \
 *      runtime/src/bink_smack_register.c runtime/src/audio_stub_adapters.c \
 *      runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
 *      runtime/src/address_space.c -o <out> -pthread -lm
 *   <out> [path-to-Game.exe]        (real-IAT leg skips if absent)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "d2r/address_space.h"
#include "d2r/audio_stub_adapters.h"
#include "d2r/bink_smack_register.h"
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
        uint64_t g_ = (uint64_t)(got), w_ = (uint64_t)(want);                \
        if (g_ != w_) {                                                      \
            fprintf(stderr, "FAIL %s:%d: %s = %llu, want %llu\n",            \
                    __FILE__, __LINE__, #got,                                \
                    (unsigned long long)g_, (unsigned long long)w_);         \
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
    if (ntraps < 1 || !strstr(first_trap, needle)) {
        fprintf(stderr, "  trap was: %s\n",
                ntraps ? first_trap : "(none)");
    }
}

/* ---- synthetic PE ---------------------------------------------------------- */
#define BASE  0x00400000u
#define RDATA 0x2000u
#define RAW   0x600u

typedef struct imp {
    const char *dll;
    const char *name;
    uint32_t    slot;    /* VA of the IAT slot, filled by build_pe */
} imp;

/* Import order matters for nothing but readability: the nine Bink, the six
 * Smacker — exactly the SIDECAR_ABI.md starred set — plus one export of
 * binkw32.dll that Game.exe does NOT import (the loud-trap control). */
static imp g_imps[] = {
    {"binkw32.dll", "_BinkOpen@8",             0},
    {"binkw32.dll", "_BinkClose@4",            0},
    {"binkw32.dll", "_BinkDoFrame@4",          0},
    {"binkw32.dll", "_BinkNextFrame@4",        0},
    {"binkw32.dll", "_BinkCopyToBuffer@28",    0},
    {"binkw32.dll", "_BinkDDSurfaceType@4",    0},
    {"binkw32.dll", "_BinkOpenDirectSound@4",  0},
    {"binkw32.dll", "_BinkSetSoundSystem@8",   0},
    {"binkw32.dll", "_BinkWait@4",             0},
    {"smackw32.dll", "_SmackOpen@12",          0},
    {"smackw32.dll", "_SmackClose@4",          0},
    {"smackw32.dll", "_SmackDoFrame@4",        0},
    {"smackw32.dll", "_SmackNextFrame@4",      0},
    {"smackw32.dll", "_SmackToBuffer@28",      0},
    {"smackw32.dll", "_SmackWait@4",           0},
    {"binkw32.dll", "_BinkGetError@0",         0},   /* NOT imported (control) */
};
#define NIMP ((uint32_t)(sizeof g_imps / sizeof g_imps[0]))
#define I_CTRL (NIMP - 1)

static int find_imp(const char *name) {
    for (uint32_t i = 0; i < NIMP; i++)
        if (strcmp(g_imps[i].name, name) == 0) return (int)i;
    return -1;
}

static uint8_t pe[0x1600];
static uint32_t rd_top;

static void p16(uint32_t o, uint32_t v) {
    pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8);
}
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

    uint32_t ndll = 0, first[4], count[4];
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
            uint32_t h = ralloc(2 + (uint32_t)strlen(m->name) + 1);
            memcpy(pe + RAW + h + 2, m->name, strlen(m->name) + 1);
            p32(RAW + oft + 4 * k, RDATA + h);
            p32(RAW + ft + 4 * k, RDATA + h);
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
 * ESP is restored afterwards so a trapped call cannot unbalance the
 * harness, then the sentinel return is consumed exactly like a `ret`. */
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
static d2r_pe_image *g_img;

/* Call import index `idx` with `n` dword arguments; returns EAX and sets
 * *balanced when the callee popped exactly the pushed bytes. */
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

/* The dispatch-surface probe: bind the thunk exactly the way the resolver
 * would (d2r_dispatch_describe runs bind_thunk) and report the verdict. */
static int thunk_binds(uint32_t idx) {
    uint32_t thunk = d2r_load32(g_mem, g_imps[idx].slot, 0);
    const d2r_pe_thunk *t = d2r_pe_thunk_lookup(g_img, thunk);
    if (!t) return -1;
    char buf[160];
    d2r_dispatch_describe(t->thunk_addr, buf, sizeof buf);
    return strstr(buf, "[shim]") != NULL;
}

/* ---- transcript of the catalogue rows (metadata/win32-import-contracts.json;
 * ---- the generated g_d2r_import_contracts rows for the fifteen are exactly
 * ---- this: stdcall + the decoration's stack bytes). The control name has
 * ---- no row (Game.exe does not import it). */
#define K(dll, name, bytes) {dll, name, 0, D2R_CONTRACT_STDCALL, (bytes)}
static const d2r_import_contract k_real[] = {
    K("binkw32.dll", "_BinkOpen@8", 8),
    K("binkw32.dll", "_BinkClose@4", 4),
    K("binkw32.dll", "_BinkDoFrame@4", 4),
    K("binkw32.dll", "_BinkNextFrame@4", 4),
    K("binkw32.dll", "_BinkCopyToBuffer@28", 28),
    K("binkw32.dll", "_BinkDDSurfaceType@4", 4),
    K("binkw32.dll", "_BinkOpenDirectSound@4", 4),
    K("binkw32.dll", "_BinkSetSoundSystem@8", 8),
    K("binkw32.dll", "_BinkWait@4", 4),
    K("smackw32.dll", "_SmackOpen@12", 12),
    K("smackw32.dll", "_SmackClose@4", 4),
    K("smackw32.dll", "_SmackDoFrame@4", 4),
    K("smackw32.dll", "_SmackNextFrame@4", 4),
    K("smackw32.dll", "_SmackToBuffer@28", 28),
    K("smackw32.dll", "_SmackWait@4", 4),
};
#define NK_REAL (sizeof k_real / sizeof k_real[0])
static const d2r_import_contract k_bad_bink = {
    "binkw32.dll", "_BinkOpen@8", 0, D2R_CONTRACT_STDCALL, 12};

/* ---- guest data page -------------------------------------------------------- */
#define DATA     0x10000000u
#define NAME_VA  (DATA + 0x100u)
#define OUT_VA   (DATA + 0x200u)
#define UNMAPPED 0x50000000u

/* ---- phase 0: table parity (module vs audio-stub vs manifest transcript) --- */
static int dll_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return *a == *b;
}

static void test_table_parity(void) {
    CHECK_EQ(d2r_bink_smack_stub_count(), 15);
    CHECK(d2r_bink_smack_stub_at(15) == NULL);
    /* every module row: exact identity of one imported name, decorated byte
     * count agrees, kind valid, contract text present; each exactly once */
    for (uint32_t i = 0; i < 15; i++) {
        const d2r_bink_smack_stub_info *a = d2r_bink_smack_stub_at(i);
        CHECK(a && a->dll && a->name && a->contract && a->contract[0]);
        if (!a) continue;
        const char *at = strrchr(a->name, '@');
        CHECK(at && atoi(at + 1) == (int)a->stack_bytes);
        CHECK(a->stack_bytes % 4u == 0);
        CHECK(a->kind == D2R_BSMACK_OPEN || a->kind == D2R_BSMACK_OBJECT ||
              a->kind == D2R_BSMACK_COPY || a->kind == D2R_BSMACK_SET);
        int in_manifest = 0, audio_row = -1;
        for (size_t j = 0; j < NK_REAL; j++)
            if (strcmp(k_real[j].name, a->name) == 0 &&
                dll_eq(k_real[j].dll, a->dll) &&
                k_real[j].stack_bytes == (int)a->stack_bytes)
                in_manifest = 1;
        for (uint32_t j = 0; j < d2r_audio_stub_count(); j++) {
            const d2r_audio_stub_info *s = d2r_audio_stub_info_at(j);
            if (strcmp(s->name, a->name) == 0 && dll_eq(s->dll, a->dll) &&
                s->stack_bytes == a->stack_bytes)
                audio_row = (int)j;
        }
        CHECK(in_manifest);          /* == SIDECAR_ABI.md starred transcript */
        CHECK(audio_row >= 0);       /* == currently-registered default set  */
        for (uint32_t j = 0; j < i; j++) {   /* no duplicates */
            const d2r_bink_smack_stub_info *b = d2r_bink_smack_stub_at(j);
            CHECK(!(strcmp(a->dll, b->dll) == 0 &&
                    strcmp(a->name, b->name) == 0));
        }
        CHECK(find_imp(a->name) >= 0);       /* == synthetic import set */
    }
    /* and the import set has no row the module lacks (control excluded) */
    for (uint32_t i = 0; i < NIMP; i++) {
        if (i == I_CTRL) continue;
        int found = 0;
        for (uint32_t j = 0; j < 15; j++)
            if (strcmp(d2r_bink_smack_stub_at(j)->name, g_imps[i].name) == 0)
                found = 1;
        CHECK(found);
    }
}

/* ---- phase 1: characterize the CURRENT default registration ----------------- */
static void test_characterize_default(void) {
    CHECK_EQ(d2r_bink_smack_stub_calls(0), 0);
    CHECK(d2r_register_audio_stubs() == 0);
    /* all fifteen bind through the dispatch surface; the control does not */
    for (uint32_t i = 0; i < NIMP; i++)
        CHECK_EQ(thunk_binds(i), i == I_CTRL ? 0 : 1);
    /* and each registered stub answers with the documented EAX 0 and a
     * correctly popped stdcall frame, without touching unmapped memory */
    nmemtraps = 0;
    uint64_t before = d2r_audio_stub_total_calls();
    for (uint32_t i = 0; i < NIMP; i++) {
        if (i == I_CTRL) continue;
        const d2r_audio_stub_info *info = NULL;
        for (uint32_t j = 0; j < d2r_audio_stub_count(); j++) {
            const d2r_audio_stub_info *s = d2r_audio_stub_info_at(j);
            if (strcmp(s->name, g_imps[i].name) == 0) info = s;
        }
        uint32_t n = info->stack_bytes / 4u, a[16];
        for (uint32_t k = 0; k < n; k++) a[k] = UNMAPPED + k;
        int bal = 0;
        CHECK_EQ(call_import(i, a, n, &bal), 0);
        CHECK(bal);
    }
    CHECK_EQ(nmemtraps, 0);
    CHECK_EQ(d2r_audio_stub_total_calls() - before, 15);
    /* the control still traps loudly, by name */
    ntraps = 0;
    (void)call_import(I_CTRL, (const uint32_t *)"", 0, NULL);
    expect_trap("_BinkGetError@0");
    expect_trap("has no registered shim");
}

/* ---- phase 2: the opt-in registrar replaces the default bodies -------------- */
static void test_optin_replaces(void) {
    CHECK_EQ(d2r_bink_smack_stub_calls(0), 0);   /* module untouched so far */
    CHECK(d2r_register_bink_smack_stubs() == 0);
    for (uint32_t i = 0; i < NIMP; i++)
        CHECK_EQ(thunk_binds(i), i == I_CTRL ? 0 : 1);

    d2r_bink_smack_stub_reset();
    uint64_t audio_before = d2r_audio_stub_total_calls();
    nmemtraps = 0;
    for (uint32_t i = 0; i < NIMP; i++) {
        if (i == I_CTRL) continue;
        const d2r_bink_smack_stub_info *info = d2r_bink_smack_stub_at(i);
        uint32_t n = info->stack_bytes / 4u, a[16];
        for (uint32_t k = 0; k < n; k++) a[k] = UNMAPPED + k;
        int bal = 0;
        CHECK_EQ(call_import(i, a, n, &bal), 0);   /* the documented EAX 0 */
        CHECK(bal);
        CHECK_EQ(d2r_bink_smack_stub_calls(i), 1); /* the module counted it */
    }
    CHECK_EQ(nmemtraps, 0);
    /* junk unmapped pointers: every OPEN/COPY refused, honestly */
    CHECK_EQ(d2r_bink_smack_stub_refusals(), 3 + 2); /* opens + copies */
    /* junk nonzero handles on the 9 OBJECT + 2 COPY rows: alien, counted */
    CHECK_EQ(d2r_bink_smack_stub_alien_handles(), 11);
    /* the replaced default bodies were NOT reached */
    CHECK_EQ(d2r_audio_stub_total_calls(), audio_before);
}

/* ---- phase 3: honest-body semantics ----------------------------------------- */
static void test_honest_bodies(void) {
    uint32_t out = OUT_VA;
    CHECK(d2r_mem_map(g_mem, DATA, 0x1000, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    d2r_store32(g_mem, NAME_VA, 0x216F6E69u, 0);   /* bytes, never parsed */

    int i_open = find_imp("_BinkOpen@8");
    int i_sopen = find_imp("_SmackOpen@12");
    int i_doframe = find_imp("_BinkDoFrame@4");
    int i_copy = find_imp("_BinkCopyToBuffer@28");
    int iscopy = find_imp("_SmackToBuffer@28");
    int i_wait = find_imp("_BinkWait@4");
    CHECK(i_open >= 0 && i_sopen >= 0 && i_doframe >= 0 && i_copy >= 0 &&
          iscopy >= 0 && i_wait >= 0);

    d2r_bink_smack_stub_reset();
    nmemtraps = 0;
    int bal;
    uint32_t nm[2] = {NAME_VA, 0};
    uint32_t sm[3] = {UNMAPPED, 0, 0};

    /* OPEN: a mapped name is a real open attempt (EAX 0 = no handle, as
     * documented); NULL and unmapped refuse */
    CHECK_EQ(call_import((uint32_t)i_open, nm, 2, &bal), 0);
    CHECK(bal);
    CHECK_EQ(d2r_bink_smack_stub_refusals(), 0);
    uint32_t a2[2] = {0, 0};
    CHECK_EQ(call_import((uint32_t)i_open, a2, 2, &bal), 0);
    CHECK_EQ(d2r_bink_smack_stub_refusals(), 1);
    a2[0] = UNMAPPED;
    CHECK_EQ(call_import((uint32_t)i_open, a2, 2, &bal), 0);
    CHECK_EQ(d2r_bink_smack_stub_refusals(), 2);
    CHECK_EQ(call_import((uint32_t)i_sopen, sm, 3, &bal), 0);
    CHECK_EQ(d2r_bink_smack_stub_refusals(), 3);
    CHECK_EQ(d2r_bink_smack_stub_calls((uint32_t)i_open), 3);

    /* OBJECT: this registrar never issued a handle — nonzero is alien */
    uint32_t h1[1] = {0};
    CHECK_EQ(call_import((uint32_t)i_doframe, h1, 1, &bal), 0);
    CHECK_EQ(d2r_bink_smack_stub_alien_handles(), 0);
    uint32_t h2[1] = {0x000B1A5Cu};
    CHECK_EQ(call_import((uint32_t)i_doframe, h2, 1, &bal), 0);
    CHECK_EQ(d2r_bink_smack_stub_alien_handles(), 1);
    /* WAIT on no handle answers 0 (documented diagnostic: nothing to wait for) */
    CHECK_EQ(call_import((uint32_t)i_wait, h1, 1, &bal), 0);
    CHECK(bal);

    /* COPY: valid destination accepted, never written; bad dst refused */
    uint32_t c_ok[7] = {0, out, 0x40, 0x20, 0, 0, 0};
    d2r_store32(g_mem, OUT_VA, 0xDEADBEEFu, 0);
    CHECK_EQ(call_import((uint32_t)i_copy, c_ok, 7, &bal), 0);
    CHECK(bal);
    CHECK_EQ(d2r_load32(g_mem, OUT_VA, 0), 0xDEADBEEFu);  /* untouched */
    CHECK_EQ(d2r_bink_smack_stub_refusals(), 3);
    uint32_t c_null[7] = {0, 0, 0x40, 0x20, 0, 0, 0};
    CHECK_EQ(call_import((uint32_t)i_copy, c_null, 7, &bal), 0);
    CHECK_EQ(d2r_bink_smack_stub_refusals(), 4);
    uint32_t c_bad[7] = {0, UNMAPPED, 0x40, 0x20, 0, 0, 0};
    CHECK_EQ(call_import((uint32_t)i_copy, c_bad, 7, &bal), 0);
    CHECK_EQ(d2r_bink_smack_stub_refusals(), 5);
    uint32_t c_alien[7] = {0x000B1A5Cu, out, 0x40, 0x20, 0, 0, 0};
    CHECK_EQ(call_import((uint32_t)iscopy, c_alien, 7, &bal), 0);
    CHECK_EQ(d2r_bink_smack_stub_alien_handles(), 2);
    CHECK_EQ(nmemtraps, 0);
}

/* ---- phase 4: idempotency + catalogue gating still applies ------------------- */
static void test_idempotent_and_gated(void) {
    CHECK(d2r_register_bink_smack_stubs() == 0);    /* replaces itself, 0 */
    CHECK_EQ(thunk_binds((uint32_t)find_imp("_BinkWait@4")), 1);

    /* the dispatcher's contract gate still refuses a disagreeing catalogue */
    d2r_dispatch_set_contracts(&k_bad_bink, 1);
    ntraps = 0;
    uint32_t a[2] = {0, 0};
    (void)call_import((uint32_t)find_imp("_BinkOpen@8"), a, 2, NULL);
    expect_trap("contract is stdcall/12 bytes but the shim is registered "
                "stdcall/2");
    /* and a missing contract refuses too (only _BinkClose@4's row remains) */
    d2r_dispatch_set_contracts(&k_real[1], 1);
    ntraps = 0;
    (void)call_import((uint32_t)find_imp("_BinkOpen@8"), a, 2, NULL);
    expect_trap("has no ABI contract in the catalogue");
    d2r_dispatch_set_contracts(k_real, (uint32_t)NK_REAL);
    CHECK_EQ(thunk_binds((uint32_t)find_imp("_BinkOpen@8")), 1);
}

/* ---- phase 5: real-IAT parity (static import-directory read; skips when
 * ---- the read-only Game.exe is not present in this checkout) ----------------- */
static int rva_off(const uint8_t *f, size_t len, uint32_t rva, uint32_t *off) {
    uint32_t pehdr, nsec, optsize, sect;
    if (len < 0x40 || f[0] != 'M' || f[1] != 'Z') return -1;
    pehdr = (uint32_t)f[0x3C] | ((uint32_t)f[0x3D] << 8) |
            ((uint32_t)f[0x3E] << 16) | ((uint32_t)f[0x3F] << 24);
    if (pehdr + 248 > len || memcmp(f + pehdr, "PE\0\0", 4) != 0) return -1;
    nsec = (uint32_t)f[pehdr + 6] | ((uint32_t)f[pehdr + 7] << 8);
    optsize = (uint32_t)f[pehdr + 20] | ((uint32_t)f[pehdr + 21] << 8);
    sect = pehdr + 24 + optsize;
    for (uint32_t s = 0; s < nsec; s++) {
        uint32_t o = sect + 40u * s, va, raw, rawsz;
        if (o + 40 > len) return -1;
        va = (uint32_t)f[o + 12] | ((uint32_t)f[o + 13] << 8) |
             ((uint32_t)f[o + 14] << 16) | ((uint32_t)f[o + 15] << 24);
        rawsz = (uint32_t)f[o + 16] | ((uint32_t)f[o + 17] << 8) |
                ((uint32_t)f[o + 18] << 16) | ((uint32_t)f[o + 19] << 24);
        raw = (uint32_t)f[o + 20] | ((uint32_t)f[o + 21] << 8) |
              ((uint32_t)f[o + 22] << 16) | ((uint32_t)f[o + 23] << 24);
        if (rva >= va && rva - va < rawsz && raw + (rva - va) < len) {
            *off = raw + (rva - va);
            return 0;
        }
    }
    return -1;
}

static uint32_t rd32(const uint8_t *f, size_t len, uint32_t off) {
    if (off + 4 > len || off + 4 < off) return 0;
    return (uint32_t)f[off] | ((uint32_t)f[off + 1] << 8) |
           ((uint32_t)f[off + 2] << 16) | ((uint32_t)f[off + 3] << 24);
}

static void test_real_iat(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        puts("real-game IAT parity: SKIP (Game.exe not present)");
        return;
    }
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); CHECK(0); return; }
    long sz = ftell(fp);
    if (sz <= 0 || fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); CHECK(0); return; }
    uint8_t *f = malloc((size_t)sz);
    if (!f || fread(f, 1, (size_t)sz, fp) != (size_t)sz) {
        free(f); fclose(fp); CHECK(0); return;
    }
    fclose(fp);

    uint32_t pehdr = rd32(f, (size_t)sz, 0x3C);
    uint32_t dirrva = rd32(f, (size_t)sz, pehdr + 24 + 96 + 8);
    uint32_t off, seen = 0, matched = 0;
    int ok = dirrva && rva_off(f, (size_t)sz, dirrva, &off) == 0;
    CHECK(ok);
    for (uint32_t d = 0; ok && d < 96u; d++) {
        uint32_t e = off + 20u * d;
        if (e + 20 > (uint32_t)sz) break;
        uint32_t oft = rd32(f, (size_t)sz, e);
        uint32_t namerva = rd32(f, (size_t)sz, e + 12);
        uint32_t ft = rd32(f, (size_t)sz, e + 16);
        if (!oft && !namerva && !ft) break;      /* terminator */
        uint32_t nameoff;
        if (rva_off(f, (size_t)sz, namerva, &nameoff) != 0) { ok = 0; break; }
        int is_bink = 0, is_smack = 0;
        if (!strncasecmp((const char *)f + nameoff, "binkw32.dll", 11))
            is_bink = 1;
        else if (!strncasecmp((const char *)f + nameoff, "smackw32.dll", 12))
            is_smack = 1;
        if (!is_bink && !is_smack) continue;
        uint32_t thunkrva = oft ? oft : ft, thunkoff;
        if (rva_off(f, (size_t)sz, thunkrva, &thunkoff) != 0) { ok = 0; break; }
        for (;;) {
            uint32_t val = rd32(f, (size_t)sz, thunkoff);
            if (!val) break;
            CHECK(!(val & 0x80000000u));        /* these import by name */
            if (val & 0x80000000u) { ok = 0; break; }
            uint32_t noff;
            if (rva_off(f, (size_t)sz, val + 2, &noff) != 0) { ok = 0; break; }
            char name[64];
            size_t k = 0;
            while (noff + k < (uint32_t)sz && f[noff + k] &&
                   k + 1 < sizeof name) {
                name[k] = (char)f[noff + k];
                k++;
            }
            name[k] = 0;
            seen++;
            for (uint32_t j = 0; j < 15; j++) {
                const d2r_bink_smack_stub_info *r =
                    d2r_bink_smack_stub_at(j);
                if (strcmp(r->name, name) == 0 &&
                    ((is_bink && !strcmp(r->dll, "binkw32.dll")) ||
                     (is_smack && !strcmp(r->dll, "smackw32.dll")))) {
                    matched++;
                    break;
                }
            }
            thunkoff += 4;
        }
    }
    free(f);
    CHECK(ok);
    CHECK_EQ(seen, 15);        /* the real IAT: nothing more, nothing less */
    CHECK_EQ(matched, 15);     /* and the module table covers it exactly  */
    printf("real-game IAT parity: %u binkw32/smackw32 imports, %u covered\n",
           seen, matched);
}

int main(int argc, char **argv) {
    const char *game = argc > 1 ? argv[1] : "priv/game/1.14d/Game.exe";
    d2r_cpu_set_trap(count_trap, NULL);
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;
    d2r_mem_set_trap(g_mem, mem_trap, NULL);
    uint32_t len = build_pe();
    int lrc = d2r_pe_load(g_mem, pe, len, 0, &g_img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && g_img);
    if (!g_img) return 1;
    CHECK_EQ(d2r_pe_thunk_count(g_img), NIMP);

    d2r_dispatch_init(g_mem, targets, 1);
    CHECK(d2r_dispatch_add_image(g_img) == 0);
    d2r_shim_reset();
    d2r_dispatch_set_contracts(k_real, (uint32_t)NK_REAL);
    CHECK(d2r_thread_setup_main(&g_c, g_mem) == 0);

    test_table_parity();
    test_characterize_default();
    test_optin_replaces();
    test_honest_bodies();
    test_idempotent_and_gated();
    test_real_iat(game);

    d2r_pe_destroy(g_img);
    d2r_set_unresolved_hook(NULL);
    d2r_set_targets(NULL, 0);
    d2r_shim_reset();
    d2r_mem_destroy(g_mem);
    if (failures) {
        fprintf(stderr, "bink_smack_register: %d FAILURE(S)\n", failures);
        return 1;
    }
    puts("bink_smack_register: PASS");
    return 0;
}
