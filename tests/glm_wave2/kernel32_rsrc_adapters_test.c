/* kernel32_rsrc_adapters_test.c — authored-fixture tests for the KERNEL32
 * resource + local-memory adapters (runtime/src/kernel32_rsrc_adapters.c).
 *
 * Everything is authored here — no Blizzard bytes:
 *   - resource-only PE32 fixtures built by in-test writers following
 *     the tools/recomp/test_pe.py / lng_test.c builder conventions.
 *     Fixture 1: an RT_STRING block (ordinal name) and an RT_RCDATA
 *     type carrying an ORDINAL name with TWO language leaves and a
 *     NAMED ("Table") Unicode name, so the walker's find-by-ID,
 *     find-by-name, multi-lang "first language" rule and name
 *     enumeration all have distinct paths. Fixture 2: a CUSTOM STRING
 *     TYPE ("MYTYPE") carrying an ordinal name (42) with two languages
 *     and a NAMED ("Alpha") name with THREE languages (0x409, neutral
 *     0, 0x407), so every FindResourceEx best-language step (exact /
 *     neutral / first) lands on a distinct leaf;
 *   - the Local* family runs against a real 32 MiB flat arena through
 *     the process-heap shim.
 *
 * The same fixture is also opened with d2r_lng_open (runtime/src/lng.c,
 * included here renamed): the walker in kernel32_rsrc_adapters.c is
 * derived from lng.c with attribution, and the cross-check pins the
 * shared semantics (same leaf count and same first-leaf view).
 *
 * Adapter-level tests call the registered d2r_shim_fn bodies directly
 * (the table accessor exposes them) on a real CPU/arena, and the
 * EnumResourceNamesA/W guest callback is an authored fake target
 * (d2r_target) driven through d2r_call_guest -> d2r_dispatch, exactly
 * the way the dispatcher would invoke lifted guest code.
 *
 * Coverage: walker open/count/at/find/find_q/find_named/name_at(+named)
 * errors, header rejections, truncation below the validity threshold,
 * the Local fixed/movable/discarded lifecycle with Win32 error codes
 * (INVALID_HANDLE 6, NOT_ENOUGH_MEMORY 8, INVALID_PARAMETER 87,
 * DISCARDED 157, NOT_LOCKED 158), FindResourceA/W/ExA/W hit/miss/
 * ordinal/named/string-type paths with 1812/1813/1814 error selection
 * and Ex best-language (exact -> neutral -> first), LoadResource copy +
 * cache + FreeResource, SizeofResource, enum full/stop/miss/string-type,
 * module registry forget (d2r_rsrc_reset), and registration widths.
 *
 * Auto-build note: the make-runtime generic rule builds only the
 * runtime/src wildcard of test files (the lng-reader lane documented
 * the same constraint), so runtime/src/kernel32_rsrc_adapters_test.c
 * is a one-line #include shim of THIS file — the canonical test lives
 * here.
 */
#include "../../runtime/src/cpu.c" /* first: carries _POSIX_C_SOURCE */
#include "../../runtime/src/pe_image.c"
#include "../../runtime/src/winshim.c"
/* cpu.c and dispatch.c both have a file-static g_unresolved; the
 * default runtime test rule links only kernel32_rsrc_adapters.c +
 * address_space.c, so the modules are included here and one static is
 * renamed (d2gfx_driver_test.c pattern). */
#define g_unresolved g_dispatch_unresolved_count
#include "../../runtime/src/dispatch.c"
#undef g_unresolved
/* lng.c's rd16/rd32/span_of collide with pe_image.c's same-named
 * statics in this TU; rename lng's copies for the cross-check only. */
#define rd16    k32rsrc_lng_rd16
#define rd32    k32rsrc_lng_rd32
#define span_of k32rsrc_lng_span_of
#include "../../runtime/src/lng.c"
#undef rd16
#undef rd32
#undef span_of

#include "d2r/kernel32_rsrc_adapters.h"
#include "d2r/lng.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
static unsigned failed;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            failed++;                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        } else {                                                           \
            checks++;                                                      \
        }                                                                  \
    } while (0)

#define CHECK_EQ(a, b)                                                     \
    do {                                                                   \
        unsigned long long va_ = (unsigned long long)(a);                  \
        unsigned long long vb_ = (unsigned long long)(b);                  \
        if (va_ != vb_) {                                                  \
            failed++;                                                      \
            printf("FAIL %s:%d: %s == %s (%llu vs %llu)\n", __FILE__,      \
                   __LINE__, #a, #b, va_, vb_);                            \
        } else {                                                           \
            checks++;                                                      \
        }                                                                  \
    } while (0)

#define CHECK_STR(got, want)                                               \
    do {                                                                   \
        const char *g_ = (got);                                            \
        CHECK(g_ != NULL && strcmp(g_, (want)) == 0);                      \
    } while (0)

/* ------------------------------------------------------------------ *
 * Fixture writer (test_pe.py / lng_test.c conventions, in C). The
 * fx_ prefixes avoid the winshim.c wr16/wr32 statics in this TU.
 * ------------------------------------------------------------------ */

#define FIX_HDRS    0x400u
#define FIX_RSRC_VA 0x1000u
#define FIX_SPAN    0x800u
#define FIX_LEN     (FIX_HDRS + FIX_SPAN)

static void fx_wr16(uint8_t *b, size_t off, uint16_t v) {
    b[off]     = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)(v >> 8);
}

static void fx_wr32(uint8_t *b, size_t off, uint32_t v) {
    b[off]     = (uint8_t)(v & 0xff);
    b[off + 1] = (uint8_t)((v >> 8) & 0xff);
    b[off + 2] = (uint8_t)((v >> 16) & 0xff);
    b[off + 3] = (uint8_t)((v >> 24) & 0xff);
}

static void put(uint8_t *b, uint32_t rva, const void *blob, size_t n) {
    memcpy(b + (size_t)(rva - FIX_RSRC_VA) + FIX_HDRS, blob, n);
}

static void put_dir(uint8_t *b, uint32_t rva, const uint32_t *names,
                    const uint32_t *offs, uint32_t n, uint16_t nname) {
    uint8_t hdr[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    fx_wr16(hdr, 12, nname);
    fx_wr16(hdr, 14, (uint16_t)(n - nname));
    put(b, rva, hdr, sizeof hdr);
    for (uint32_t i = 0; i < n; i++) {
        uint8_t e[8];
        fx_wr32(e, 0, names[i]);
        fx_wr32(e, 4, offs[i]);
        put(b, rva + 16 + 8 * i, e, sizeof e);
    }
}

static void put_data_entry(uint8_t *b, uint32_t rva, uint32_t data_rva,
                           uint32_t size, uint32_t codepage) {
    uint8_t e[16];
    fx_wr32(e, 0, data_rva);
    fx_wr32(e, 4, size);
    fx_wr32(e, 8, codepage);
    fx_wr32(e, 12, 0);
    put(b, rva, e, sizeof e);
}

/* Tree RVAs (non-overlapping: dirs, then data entries, then the       *
 * inline name string; dir extents include header + 8 bytes per entry) */
#define RVA_ROOT       0x1000u /* 2 entries                            */
#define RVA_RCD_DIR    0x1030u /* RT_RCDATA dir: id 7 + named "Table"  */
#define RVA_STR_DIR    0x1060u /* RT_STRING dir: name id 1             */
#define RVA_STR_LANG   0x1080u
#define RVA_RCD7_LANG  0x10A0u /* lang dir for ord 7: 0x409 and 0x407  */
#define RVA_TBL_LANG   0x10C0u /* lang dir for "Table": 0x409          */
#define RVA_STR_DATA   0x10E0u
#define RVA_RCD7_EN    0x10F0u
#define RVA_RCD7_DE    0x1100u
#define RVA_TBL_EN     0x1110u
#define RVA_NAME_TABLE 0x1140u /* inline UTF-16 name L"Table"          */
#define RVA_STR_BLOB   0x1200u
#define RVA_RCD7_BLOB  0x1240u
#define RVA_RCD7_DEB   0x1280u
#define RVA_TBL_BLOB   0x12C0u

/* Last tree-referenced file byte + 1 (the Table payload spans file
 * 0x6C0..0x6C6; shorter buffers cut a declared extent).               */
#define FIX_MIN_OK     0x6C7u

static const uint8_t UTF16_TABLE[] = /* L"Table": cch + code units      */
    {5, 0, 'T', 0, 'a', 0, 'b', 0, 'l', 0, 'e', 0};

/* Common PE32 container for both fixtures: MZ + PE + i386 optional
 * header with the .rsrc data directory at index 2 and one .rsrc
 * section; only the declared directory size differs. */
static void fx_pe_skeleton(uint8_t *b, uint32_t dir_size) {
    b[0] = 'M';
    b[1] = 'Z';
    fx_wr32(b, 0x3C, 0x40);

    b[0x40] = 'P';
    b[0x41] = 'E';
    fx_wr16(b, 0x44, 0x014C);      /* i386                                   */
    fx_wr16(b, 0x46, 1);           /* one section                            */
    fx_wr16(b, 0x54, 224);
    fx_wr16(b, 0x56, 0x2102);

    {
        size_t o = 0x58;
        fx_wr16(b, o + 0, 0x010B);
        fx_wr32(b, o + 28, 0x00400000);
        fx_wr32(b, o + 32, 0x1000);
        fx_wr32(b, o + 36, 0x200);
        fx_wr32(b, o + 56, 0x2000);
        fx_wr32(b, o + 60, FIX_HDRS);
        fx_wr16(b, o + 68, 2);
        fx_wr32(b, o + 92, 16);
        fx_wr32(b, o + 96 + 8 * 2 + 0, FIX_RSRC_VA);
        fx_wr32(b, o + 96 + 8 * 2 + 4, dir_size);
    }
    {
        size_t s = 0x58 + 224;
        memcpy(b + s, ".rsrc", 6);
        fx_wr32(b, s + 8, FIX_SPAN);
        fx_wr32(b, s + 12, FIX_RSRC_VA);
        fx_wr32(b, s + 16, FIX_SPAN);
        fx_wr32(b, s + 20, FIX_HDRS);
        fx_wr32(b, s + 36, 0x40000040);
    }
}

static size_t build_resource_pe(uint8_t *b, size_t cap) {
    if (cap < FIX_LEN) return 0;
    memset(b, 0, FIX_LEN);
    fx_pe_skeleton(b, 0x1C0);

    {
        /* root: RT_RCDATA(10) then RT_STRING(6)                        */
        const uint32_t rn[2] = {10, 6};
        const uint32_t ro[2] = {0x80000000u | (RVA_RCD_DIR - FIX_RSRC_VA),
                                0x80000000u | (RVA_STR_DIR - FIX_RSRC_VA)};
        put_dir(b, RVA_ROOT, rn, ro, 2, 0);

        /* RT_STRING: ord 1 -> lang 0x409 -> one leaf                   */
        {
            const uint32_t nn[1] = {1};
            const uint32_t no[1] = {0x80000000u | (RVA_STR_LANG - FIX_RSRC_VA)};
            put_dir(b, RVA_STR_DIR, nn, no, 1, 0);
        }
        {
            const uint32_t ln[1] = {0x409};
            const uint32_t lo[1] = {RVA_STR_DATA - FIX_RSRC_VA};
            put_dir(b, RVA_STR_LANG, ln, lo, 1, 0);
        }
        put_data_entry(b, RVA_STR_DATA, RVA_STR_BLOB, 0x2A, 0);

        /* RT_RCDATA: ord 7 (TWO langs) + named "Table" (one lang)      */
        {
            const uint32_t nn[2] = {7, 0x80000000u | (RVA_NAME_TABLE - FIX_RSRC_VA)};
            const uint32_t no[2] = {0x80000000u | (RVA_RCD7_LANG - FIX_RSRC_VA),
                                    0x80000000u | (RVA_TBL_LANG - FIX_RSRC_VA)};
            put_dir(b, RVA_RCD_DIR, nn, no, 2, 1);
        }
        {
            /* lang dir for ord 7: 0x409 (named first, ID order free —  */
            /* the tree order is the order below, deterministic)        */
            const uint32_t ln[2] = {0x409, 0x407};
            const uint32_t lo[2] = {RVA_RCD7_EN - FIX_RSRC_VA,
                                    RVA_RCD7_DE - FIX_RSRC_VA};
            put_dir(b, RVA_RCD7_LANG, ln, lo, 2, 0);
        }
        {
            const uint32_t ln[1] = {0x409};
            const uint32_t lo[1] = {RVA_TBL_EN - FIX_RSRC_VA};
            put_dir(b, RVA_TBL_LANG, ln, lo, 1, 0);
        }
        put_data_entry(b, RVA_RCD7_EN, RVA_RCD7_BLOB, 7, 0);
        put_data_entry(b, RVA_RCD7_DE, RVA_RCD7_DEB, 7, 0);
        put_data_entry(b, RVA_TBL_EN, RVA_TBL_BLOB, 7, 0);
    }

    /* payloads                                                        */
    {
        /* STRINGTABLE: 16 slots; slot 0 = L"Hello", the rest empty.
         * Size = 2 + 10 (slot 0) + 15 * 2 empty slots = 42 bytes.      */
        uint8_t st[0x2A];
        memset(st, 0, sizeof st);
        st[0] = 5;
        st[1] = 0;
        memcpy(st + 2, "H\0e\0l\0l\0o\0", 10);
        put(b, RVA_STR_BLOB, st, sizeof st);
    }
    {
        uint8_t name[2 + sizeof UTF16_TABLE];
        put(b, RVA_RCD7_BLOB, "ORD7-EN", 7);
        put(b, RVA_RCD7_DEB, "ORD7-DE", 7);
        put(b, RVA_TBL_BLOB, "TBLDATA", 7);
        memset(name, 0, sizeof name);
        memcpy(name, UTF16_TABLE, sizeof UTF16_TABLE);
        put(b, RVA_NAME_TABLE, name, sizeof name);
    }
    return FIX_LEN;
}

/* ---- fixture 2: custom string TYPE + three-language leaves ---------- */

#define FIX2_LEN (FIX_HDRS + FIX_SPAN)

/* Tree RVAs (same layout discipline as fixture 1).                    */
#define RVA2_ROOT       0x1000u /* 2 entries: RT_RCDATA + "MYTYPE"     */
#define RVA2_RCD_DIR    0x1020u /* RT_RCDATA dir: id 7                 */
#define RVA2_MY_DIR     0x1040u /* "MYTYPE" dir: id 42 + named "Alpha" */
#define RVA2_RCD7_LANG  0x1060u /* id 7: 0x409                         */
#define RVA2_42_LANG    0x1080u /* id 42: 0x409, 0x407 (no neutral)    */
#define RVA2_AL_LANG    0x10A0u /* "Alpha": 0x409, NEUTRAL 0, 0x407    */
#define RVA2_NAME_MY    0x10D0u /* inline UTF-16 L"MYTYPE"             */
#define RVA2_NAME_AL    0x10E0u /* inline UTF-16 L"Alpha"              */
#define RVA2_DE_RCD7    0x10F0u
#define RVA2_DE_42_EN   0x1100u
#define RVA2_DE_42_DE   0x1110u
#define RVA2_DE_AL_EN   0x1120u
#define RVA2_DE_AL_NEU  0x1130u
#define RVA2_DE_AL_DE   0x1140u
#define RVA2_BLOB_RCD   0x1200u /* payloads live past the declared dir */
#define RVA2_BLOB_42_EN 0x1240u
#define RVA2_BLOB_42_DE 0x1280u
#define RVA2_BLOB_AL_EN 0x12C0u
#define RVA2_BLOB_AL_NEU 0x1300u
#define RVA2_BLOB_AL_DE 0x1340u

/* Declared .rsrc directory size (tree spans 0x1000..0x1150).          */
#define FIX2_DIR_SIZE   0x150u
/* Last tree-referenced file byte + 1 (the ALDE payload spans file
 * 0x740..0x743; shorter buffers cut a declared extent).               */
#define FIX2_MIN_OK     0x744u

static const uint8_t UTF16_MYTYPE[] = /* L"MYTYPE": cch + code units    */
    {6, 0, 'M', 0, 'Y', 0, 'T', 0, 'Y', 0, 'P', 0, 'E', 0};
static const uint8_t UTF16_ALPHA[] =  /* L"Alpha"                       */
    {5, 0, 'A', 0, 'l', 0, 'p', 0, 'h', 0, 'a', 0};

static size_t build_strtype_pe(uint8_t *b, size_t cap) {
    if (cap < FIX2_LEN) return 0;
    memset(b, 0, FIX2_LEN);
    fx_pe_skeleton(b, FIX2_DIR_SIZE);

    {
        /* root: RT_RCDATA(10) then named "MYTYPE"                      */
        const uint32_t rn[2] = {10,
                                0x80000000u | (RVA2_NAME_MY - FIX_RSRC_VA)};
        const uint32_t ro[2] = {0x80000000u | (RVA2_RCD_DIR - FIX_RSRC_VA),
                                0x80000000u | (RVA2_MY_DIR - FIX_RSRC_VA)};
        put_dir(b, RVA2_ROOT, rn, ro, 2, 1);

        /* RT_RCDATA: ord 7 -> lang 0x409                               */
        {
            const uint32_t nn[1] = {7};
            const uint32_t no[1] = {
                0x80000000u | (RVA2_RCD7_LANG - FIX_RSRC_VA)};
            put_dir(b, RVA2_RCD_DIR, nn, no, 1, 0);
        }
        {
            const uint32_t ln[1] = {0x409};
            const uint32_t lo[1] = {RVA2_DE_RCD7 - FIX_RSRC_VA};
            put_dir(b, RVA2_RCD7_LANG, ln, lo, 1, 0);
        }
        put_data_entry(b, RVA2_DE_RCD7, RVA2_BLOB_RCD, 4, 0);

        /* "MYTYPE": ord 42 (0x409, 0x407) + named "Alpha"
         * (0x409, NEUTRAL 0, 0x407) — table order is walk order       */
        {
            const uint32_t nn[2] = {42,
                                    0x80000000u | (RVA2_NAME_AL - FIX_RSRC_VA)};
            const uint32_t no[2] = {0x80000000u | (RVA2_42_LANG - FIX_RSRC_VA),
                                    0x80000000u | (RVA2_AL_LANG - FIX_RSRC_VA)};
            put_dir(b, RVA2_MY_DIR, nn, no, 2, 1);
        }
        {
            const uint32_t ln[2] = {0x409, 0x407};
            const uint32_t lo[2] = {RVA2_DE_42_EN - FIX_RSRC_VA,
                                    RVA2_DE_42_DE - FIX_RSRC_VA};
            put_dir(b, RVA2_42_LANG, ln, lo, 2, 0);
        }
        {
            const uint32_t ln[3] = {0x409, 0x0, 0x407};
            const uint32_t lo[3] = {RVA2_DE_AL_EN - FIX_RSRC_VA,
                                    RVA2_DE_AL_NEU - FIX_RSRC_VA,
                                    RVA2_DE_AL_DE - FIX_RSRC_VA};
            put_dir(b, RVA2_AL_LANG, ln, lo, 3, 0);
        }
        put_data_entry(b, RVA2_DE_42_EN, RVA2_BLOB_42_EN, 6, 0);
        put_data_entry(b, RVA2_DE_42_DE, RVA2_BLOB_42_DE, 6, 0);
        put_data_entry(b, RVA2_DE_AL_EN, RVA2_BLOB_AL_EN, 4, 0);
        put_data_entry(b, RVA2_DE_AL_NEU, RVA2_BLOB_AL_NEU, 5, 0);
        put_data_entry(b, RVA2_DE_AL_DE, RVA2_BLOB_AL_DE, 4, 0);
    }

    /* payloads + inline type/name strings                             */
    put(b, RVA2_BLOB_RCD, "RCD2", 4);
    put(b, RVA2_BLOB_42_EN, "MYEN-1", 6);
    put(b, RVA2_BLOB_42_DE, "MYDE-1", 6);
    put(b, RVA2_BLOB_AL_EN, "ALEN", 4);
    put(b, RVA2_BLOB_AL_NEU, "ALNEU", 5);
    put(b, RVA2_BLOB_AL_DE, "ALDE", 4);
    {
        uint8_t name[2 + sizeof UTF16_MYTYPE];
        memset(name, 0, sizeof name);
        memcpy(name, UTF16_MYTYPE, sizeof UTF16_MYTYPE);
        put(b, RVA2_NAME_MY, name, sizeof name);
    }
    {
        uint8_t name[2 + sizeof UTF16_ALPHA];
        memset(name, 0, sizeof name);
        memcpy(name, UTF16_ALPHA, sizeof UTF16_ALPHA);
        put(b, RVA2_NAME_AL, name, sizeof name);
    }
    return FIX2_LEN;
}

/* ------------------------------------------------------------------ *
 * Shared state (arena, CPU, fixture)
 * ------------------------------------------------------------------ */

static d2r_memory *M;
static d2r_cpu     C;
static uint8_t    *pe;
static size_t      pe_len;
static uint8_t    *pe2;        /* fixture 2: custom string TYPE          */
static size_t      pe2_len;

#define MOD2   0x00500002u /* second module handle (string-typed PE)  */

#define GSTR_A  0x00900000u /* guest scratch: "Table" ANSI              */
#define GSTR_W  0x00900100u /* guest scratch: L"Table" UTF-16           */
#define GSTR_T  0x00900200u /* guest scratch: "MYTYPE" custom type      */
#define GSTR_MY 0x00900300u /* guest scratch: L"MYTYPE" UTF-16          */
#define GSTR_AL 0x00900400u /* guest scratch: L"Alpha" UTF-16           */
#define GSTR_AA 0x00900500u /* guest scratch: "Alpha" ANSI              */
#define GSTR_MS 0x00900600u /* guest scratch: "NoType" (never exists)   */
static int g_cpu_traps;
static int g_mem_traps;

static void on_cpu_trap(const char *what, uint32_t pc, void *u) {
    (void)pc;
    (void)u;
    g_cpu_traps++;
    printf("cpu trap: %s\n", what ? what : "");
}

static void on_mem_trap(const d2r_trap_info *i, void *u) {
    (void)u;
    g_mem_traps++;
    printf("mem trap: %s @0x%08x\n", i->what ? i->what : "", i->addr);
}

/* ---- fake guest EnumResNameProc ----------------------------------- */

#define CB_ADDR 0x00407000u

typedef struct {
    uint32_t type_arg;
    uint32_t name_raw;
    int      is_id;
    char     ansi[64];
    uint16_t wstr[64];
    uint32_t lparam;
} enum_rec;

static enum_rec g_enum[8];
static uint32_t g_enum_n;
static uint32_t g_enum_stop_after; /* 0 = never stop */

static uint32_t sarg(d2r_cpu *c, uint32_t i) {
    return d2r_load32(c->mem,
                      (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4) + 4u + 4u * i,
                      0);
}

/* stdcall return: pop 4 stack dwords + the return address. */
static void fake_ret(d2r_cpu *c, uint32_t eax, uint32_t nstack) {
    uint32_t esp = (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4);
    d2r_reg_put(c, D2R_REG_EAX, 4, eax);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load32(c->mem, esp, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + 4u * nstack);
}

static void fake_enum_proc(d2r_cpu *c) {
    enum_rec *r = &g_enum[g_enum_n < 8 ? g_enum_n : 7];
    r->type_arg = sarg(c, 2);
    r->name_raw = sarg(c, 1);
    r->lparam   = sarg(c, 3);
    r->is_id    = r->name_raw != 0 && r->name_raw < 0x10000u;
    memset(r->ansi, 0, sizeof r->ansi);
    memset(r->wstr, 0, sizeof r->wstr);
    if (!r->is_id) {
        const uint8_t *p = d2r_mem_host_ptr(c->mem, r->name_raw, 2);
        if (p && p[1] == 0) { /* looks like UTF-16 (the W adapter)      */
            for (uint32_t i = 0; i < 63; i++) {
                uint16_t u = d2r_load16(c->mem, r->name_raw + 2u * i, 0);
                r->wstr[i] = u;
                if (!u) break;
            }
        } else {
            for (uint32_t i = 0; i < 63; i++) {
                uint8_t b = d2r_load8(c->mem, r->name_raw + i, 0);
                r->ansi[i] = (char)b;
                if (!b) break;
            }
        }
    }
    g_enum_n++;
    fake_ret(c, (g_enum_stop_after && g_enum_n >= g_enum_stop_after) ? 0 : 1,
             4);
}

static const d2r_target g_cb_targets[] = {
    {CB_ADDR, fake_enum_proc},
};

/* ---- fake guest EnumResTypeProc (3 args, pops 12) ------------------ */

#define CB3_ADDR 0x00407100u

static void fake_types_proc(d2r_cpu *c) {
    enum_rec *r = &g_enum[g_enum_n < 8 ? g_enum_n : 7];
    r->type_arg = sarg(c, 0);
    r->name_raw = sarg(c, 1); /* the TYPE argument of the type proc */
    r->lparam   = sarg(c, 2);
    r->is_id    = r->name_raw != 0 && r->name_raw < 0x10000u;
    memset(r->ansi, 0, sizeof r->ansi);
    memset(r->wstr, 0, sizeof r->wstr);
    if (!r->is_id) {
        const uint8_t *p = d2r_mem_host_ptr(c->mem, r->name_raw, 2);
        if (p && p[1] == 0) { /* looks like UTF-16 (the W adapter)      */
            for (uint32_t i = 0; i < 63; i++) {
                uint16_t u = d2r_load16(c->mem, r->name_raw + 2u * i, 0);
                r->wstr[i] = u;
                if (!u) break;
            }
        } else {
            for (uint32_t i = 0; i < 63; i++) {
                uint8_t b = d2r_load8(c->mem, r->name_raw + i, 0);
                r->ansi[i] = (char)b;
                if (!b) break;
            }
        }
    }
    g_enum_n++;
    fake_ret(c, (g_enum_stop_after && g_enum_n >= g_enum_stop_after) ? 0 : 1,
             3);
}

static const d2r_target g_cb2_targets[] = {
    {CB_ADDR, fake_enum_proc},
    {CB3_ADDR, fake_types_proc},
};

/* ---- adapter invocation helper ------------------------------------ */

static const d2r_rsrc_adapter *row(const char *name) {
    uint32_t n = 0;
    const d2r_rsrc_adapter *t = d2r_kernel32_rsrc_table(&n);
    for (uint32_t i = 0; i < n; i++)
        if (strcmp(t[i].name, name) == 0) return &t[i];
    return NULL;
}

static uint32_t call1(const char *name, uint32_t a0) {
    const uint32_t a[] = {a0};
    return row(name)->fn(&C, a);
}

static uint32_t call2(const char *name, uint32_t a0, uint32_t a1) {
    const uint32_t a[] = {a0, a1};
    return row(name)->fn(&C, a);
}

static uint32_t call3(const char *name, uint32_t a0, uint32_t a1,
                      uint32_t a2) {
    const uint32_t a[] = {a0, a1, a2};
    return row(name)->fn(&C, a);
}

static uint32_t call4(const char *name, uint32_t a0, uint32_t a1,
                      uint32_t a2, uint32_t a3) {
    const uint32_t a[] = {a0, a1, a2, a3};
    return row(name)->fn(&C, a);
}

/* ------------------------------------------------------------------ *
 * A. resource walker core                                              *
 * ------------------------------------------------------------------ */

static void test_walker(void) {    d2r_rsrc t;
    d2r_rsrc_entry e;
    d2r_rsrc_name nm[4];

    CHECK_EQ(d2r_rsrc_open(&t, pe, pe_len), D2R_RSRC_OK);
    CHECK_EQ(d2r_rsrc_count(&t), 4);

    /* deterministic order: RCDATA ord7/0x409, ord7/0x407, Table/0x409,
     * STRING 1/0x409 (root entries in table order, then name, lang)   */
    CHECK_EQ(d2r_rsrc_at(&t, 0, &e), D2R_RSRC_OK);
    CHECK_EQ(e.type, 10);
    CHECK_EQ(e.name, 7);
    CHECK_EQ(e.lang, 0x409);
    CHECK(e.data && e.data_len == 7 && memcmp(e.data, "ORD7-EN", 7) == 0);
    CHECK_EQ(d2r_rsrc_at(&t, 1, &e), D2R_RSRC_OK);
    CHECK_EQ(e.lang, 0x407);
    CHECK(memcmp(e.data, "ORD7-DE", 7) == 0);
    CHECK_EQ(d2r_rsrc_at(&t, 2, &e), D2R_RSRC_OK);
    CHECK_EQ(e.name, 0);
    CHECK(e.name_utf16 && e.name_cch == 5 &&
          memcmp(e.name_utf16, "T\0a\0b\0l\0e\0", 10) == 0);
    CHECK_EQ(d2r_rsrc_at(&t, 3, &e), D2R_RSRC_OK);
    CHECK_EQ(e.type, 6);
    CHECK_EQ(e.name, 1);
    CHECK_EQ(d2r_rsrc_at(&t, 4, NULL), D2R_RSRC_ERR_NOT_FOUND);

    /* find by ID: FIRST language wins (the FindResource shape)        */
    CHECK_EQ(d2r_rsrc_find(&t, 10, 7, &e), D2R_RSRC_OK);
    CHECK_EQ(e.lang, 0x409);
    CHECK(memcmp(e.data, "ORD7-EN", 7) == 0);
    CHECK_EQ(d2r_rsrc_find(&t, 6, 1, NULL), D2R_RSRC_OK);
    CHECK_EQ(d2r_rsrc_find(&t, 10, 999, &e), D2R_RSRC_ERR_NOT_FOUND);
    CHECK_EQ(d2r_rsrc_find(NULL, 10, 7, &e), D2R_RSRC_ERR_ARG);

    /* find by ANSI name (case-insensitive fold)                       */
    CHECK_EQ(d2r_rsrc_find_named(&t, 10, "Table", &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "TBLDATA", 7) == 0);
    CHECK_EQ(d2r_rsrc_find_named(&t, 10, "TABLE", NULL), D2R_RSRC_OK);
    CHECK_EQ(d2r_rsrc_find_named(&t, 10, "tAbLe", NULL), D2R_RSRC_OK);
    CHECK_EQ(d2r_rsrc_find_named(&t, 10, "Tabl", &e),
             D2R_RSRC_ERR_NOT_FOUND);
    CHECK_EQ(d2r_rsrc_find_named(&t, 10, "Tablx", &e),
             D2R_RSRC_ERR_NOT_FOUND);
    CHECK_EQ(d2r_rsrc_find_named(&t, 6, "Table", &e),
             D2R_RSRC_ERR_NOT_FOUND);
    CHECK_EQ(d2r_rsrc_find_named(&t, 10, NULL, &e), D2R_RSRC_ERR_ARG);

    /* name enumeration                                                */
    CHECK_EQ(d2r_rsrc_names_of_type(&t, 10, nm, 4), 2);
    CHECK_EQ(nm[0].id, 7);
    CHECK(nm[0].utf16 == NULL);
    CHECK(nm[1].id == 0 && nm[1].utf16 && nm[1].cch == 5);
    CHECK_EQ(d2r_rsrc_names_of_type(&t, 10, NULL, 0), 2);
    CHECK_EQ(d2r_rsrc_names_of_type(&t, 10, nm, 1), 2); /* cap 1       */
    CHECK_EQ(d2r_rsrc_names_of_type(&t, 5, nm, 4), 0);  /* no type dir */
    CHECK_EQ(d2r_rsrc_name_at(&t, 10, 0, &nm[0]), D2R_RSRC_OK);
    CHECK_EQ(nm[0].id, 7);
    CHECK_EQ(d2r_rsrc_name_at(&t, 10, 1, &nm[0]), D2R_RSRC_OK);
    CHECK_EQ(nm[0].cch, 5);
    CHECK_EQ(d2r_rsrc_name_at(&t, 10, 2, &nm[0]), D2R_RSRC_ERR_NOT_FOUND);

    /* header rejections                                               */
    CHECK_EQ(d2r_rsrc_open(NULL, pe, pe_len), D2R_RSRC_ERR_ARG);
    CHECK_EQ(d2r_rsrc_open(&t, NULL, pe_len), D2R_RSRC_ERR_ARG);
    CHECK_EQ(d2r_rsrc_open(&t, pe, 0), D2R_RSRC_ERR_ARG);
    CHECK_EQ(d2r_rsrc_open(&t, "MZ", 2), D2R_RSRC_ERR_TRUNCATED);
    {
        uint8_t bad[FIX_LEN];
        memcpy(bad, pe, FIX_LEN);
        bad[0] = 'X';
        CHECK_EQ(d2r_rsrc_open(&t, bad, FIX_LEN), D2R_RSRC_ERR_BAD_IMAGE);
        memcpy(bad, pe, FIX_LEN);
        bad[0x40] = 'P';
        bad[0x41] = 'X';
        CHECK_EQ(d2r_rsrc_open(&t, bad, FIX_LEN), D2R_RSRC_ERR_BAD_IMAGE);
        memcpy(bad, pe, FIX_LEN);
        fx_wr16(bad, 0x58, 0x20B); /* PE32+                                 */
        CHECK_EQ(d2r_rsrc_open(&t, bad, FIX_LEN), D2R_RSRC_ERR_BAD_IMAGE);
        memcpy(bad, pe, FIX_LEN);
        fx_wr32(bad, 0x58 + 96 + 8 * 2, 0); /* no resource dir              */
        CHECK_EQ(d2r_rsrc_open(&t, bad, FIX_LEN), D2R_RSRC_ERR_NO_RESOURCE);
    }

    /* truncation at every byte below the exact validity threshold     */
    for (size_t cut = 1; cut < FIX_MIN_OK; cut++) {
        int rc = d2r_rsrc_open(&t, pe, cut);
        CHECK(rc != D2R_RSRC_OK);
        CHECK(rc == D2R_RSRC_ERR_TRUNCATED ||
              rc == D2R_RSRC_ERR_BAD_OFFSET ||
              rc == D2R_RSRC_ERR_BAD_IMAGE);
    }
    CHECK_EQ(d2r_rsrc_open(&t, pe, FIX_MIN_OK), D2R_RSRC_OK);

    /* determinism                                                     */
    {
        d2r_rsrc u;
        CHECK_EQ(d2r_rsrc_open(&u, pe, pe_len), D2R_RSRC_OK);
        CHECK(u.leaf_count == t.leaf_count && u.rsrc_rva == t.rsrc_rva);
    }

    /* lng.c cross-check: the derived walk agrees with its origin      */
    {
        d2r_lng l;
        d2r_lng_entry le;
        CHECK_EQ(d2r_lng_open(&l, pe, pe_len), D2R_LNG_OK);
        CHECK_EQ(d2r_lng_count(&l), 4);
        CHECK_EQ(d2r_lng_find(&l, 10, 7, 0x409, &le), D2R_LNG_OK);
        CHECK(le.data_len == 7 && memcmp(le.data, "ORD7-EN", 7) == 0);
    }
}

/* ------------------------------------------------------------------ *
 * B. Local memory family                                               *
 * ------------------------------------------------------------------ */

static uint32_t last_error(void) {
    return d2r_GetLastError();
}

static void test_local_fixed(void) {
    uint32_t p, q;
    uint8_t *hp;

    p = d2r_LocalAlloc(M, D2R_LMEM_ZEROINIT, 100);
    CHECK(p != 0);
    hp = d2r_mem_host_ptr(M, p, 100);
    CHECK(hp != NULL);
    memset(hp, 0xAB, 100);
    CHECK_EQ(d2r_LocalSize(M, p) >= 100, 1);
    CHECK_EQ(d2r_LocalLock(M, p), p);   /* fixed: identity             */
    CHECK_EQ(d2r_LocalUnlock(M, p), 1); /* fixed: always TRUE           */

    q = d2r_LocalReAlloc(M, p, 200, D2R_LMEM_ZEROINIT);
    CHECK(q != 0);
    hp = d2r_mem_host_ptr(M, q, 200);
    CHECK(hp != NULL);
    CHECK_EQ(hp[0], 0xAB);       /* prefix preserved                    */
    CHECK_EQ(hp[99], 0xAB);
    CHECK_EQ(hp[150], 0);        /* growth zeroed                       */
    CHECK_EQ(d2r_LocalSize(M, q) >= 200, 1);

    CHECK_EQ(d2r_LocalFree(M, q), 0);
    CHECK_EQ(d2r_LocalFree(M, q) != 0, 1); /* double free fails        */
    CHECK_EQ(last_error(), 6);   /* ERROR_INVALID_HANDLE                */
    CHECK_EQ(d2r_LocalSize(M, q), 0);
    CHECK_EQ(last_error(), 6);
    CHECK_EQ(d2r_LocalFree(M, 0), 0); /* NULL free: no-op success       */
}

static void test_local_movable(void) {
    uint32_t h, p1, p2;
    uint8_t *hp;

    h = d2r_LocalAlloc(M, D2R_LMEM_MOVEABLE | D2R_LMEM_ZEROINIT, 64);
    CHECK(h != 0);
    CHECK_EQ((h & ~0xFFFFu), D2R_LOCAL_HANDLE_BASE); /* a TAG, not a ptr */
    CHECK_EQ(d2r_LocalSize(M, h) >= 64, 1);

    p1 = d2r_LocalLock(M, h);
    CHECK(p1 != 0 && (p1 & ~0xFFFFu) != D2R_LOCAL_HANDLE_BASE);
    hp = d2r_mem_host_ptr(M, p1, 8);
    CHECK(hp != NULL);
    hp[0] = 0x5A;
    /* first unlock drops the count to zero: returns 0, ERROR_SUCCESS   */
    CHECK_EQ(d2r_LocalUnlock(M, h), 0);
    CHECK_EQ(last_error(), 0);
    /* over-unlock: 0 + ERROR_NOT_LOCKED                               */
    CHECK_EQ(d2r_LocalUnlock(M, h), 0);
    CHECK_EQ(last_error(), 158);

    /* lock-count discipline: two locks, two unlocks                   */
    CHECK(d2r_LocalLock(M, h) != 0);
    CHECK(d2r_LocalLock(M, h) != 0);
    CHECK_EQ(d2r_LocalUnlock(M, h), 1); /* still locked                 */
    CHECK_EQ(d2r_LocalUnlock(M, h), 0); /* now unlocked                 */

    /* realloc keeps the HANDLE, may move the block, preserves prefix  */
    p2 = d2r_LocalReAlloc(M, h, 128, D2R_LMEM_MOVEABLE | D2R_LMEM_ZEROINIT);
    CHECK_EQ(p2, h);
    p1 = d2r_LocalLock(M, h);
    CHECK(p1 != 0);
    hp = d2r_mem_host_ptr(M, p1, 1);
    CHECK(hp && hp[0] == 0x5A);
    CHECK_EQ(d2r_LocalSize(M, h) >= 128, 1);
    d2r_LocalUnlock(M, h);
    CHECK_EQ(d2r_LocalFree(M, h), 0);

    /* zero-size movable = discarded object                            */
    h = d2r_LocalAlloc(M, D2R_LMEM_MOVEABLE, 0);
    CHECK(h != 0);
    CHECK_EQ(d2r_LocalSize(M, h), 0);
    CHECK_EQ(d2r_LocalLock(M, h), 0);
    CHECK_EQ(last_error(), 157); /* ERROR_DISCARDED                     */
    /* realloc re-materializes                                         */
    CHECK_EQ(d2r_LocalReAlloc(M, h, 32, D2R_LMEM_MOVEABLE), h);
    CHECK(d2r_LocalLock(M, h) != 0);
    d2r_LocalUnlock(M, h);
    CHECK_EQ(d2r_LocalSize(M, h) >= 32, 1);
    /* realloc to zero discards again                                  */
    CHECK_EQ(d2r_LocalReAlloc(M, h, 0, D2R_LMEM_MOVEABLE), h);
    CHECK_EQ(d2r_LocalSize(M, h), 0);
    CHECK_EQ(d2r_LocalLock(M, h), 0);
    CHECK_EQ(d2r_LocalFree(M, h), 0);
}

static void test_local_modify_and_errors(void) {
    uint32_t p, h;

    /* LMEM_MODIFY: fixed -> movable conversion keeps the block        */
    p = d2r_LocalAlloc(M, D2R_LMEM_ZEROINIT, 50);
    CHECK(p != 0);
    h = d2r_LocalReAlloc(M, p, 0, D2R_LMEM_MODIFY | D2R_LMEM_MOVEABLE);
    CHECK(h != 0);
    CHECK_EQ((h & ~0xFFFFu), D2R_LOCAL_HANDLE_BASE);
    CHECK_EQ(d2r_LocalLock(M, h), p); /* the SAME block                  */
    d2r_LocalUnlock(M, h);
    CHECK_EQ(d2r_LocalSize(M, h) >= 50, 1);
    CHECK_EQ(d2r_LocalFree(M, h), 0);

    /* movable -> fixed is rejected (LMEM_MODIFY without MOVEABLE on a
     * movable handle)                                                 */
    h = d2r_LocalAlloc(M, D2R_LMEM_MOVEABLE, 16);
    CHECK(h != 0);
    CHECK_EQ(d2r_LocalReAlloc(M, h, 32, D2R_LMEM_MODIFY), 0);
    CHECK_EQ(last_error(), 87); /* ERROR_INVALID_PARAMETER              */
    CHECK_EQ(d2r_LocalFree(M, h), 0);

    /* invalid flags are rejected before any allocation                */
    CHECK_EQ(d2r_LocalAlloc(M, 0x8000u, 10), 0);
    CHECK_EQ(last_error(), 87);
    CHECK_EQ(d2r_LocalAlloc(M, D2R_LMEM_MOVEABLE | 0x0100u | 0x8000u, 10), 0);
    CHECK_EQ(last_error(), 87);

    /* invalid handles                                                 */
    CHECK_EQ(d2r_LocalReAlloc(M, 0, 10, 0), 0);
    CHECK_EQ(last_error(), 6);
    CHECK_EQ(d2r_LocalFree(M, 0xDEADBEEFu), 0xDEADBEEFu);
    CHECK_EQ(last_error(), 6);
    CHECK_EQ(d2r_LocalLock(M, D2R_LOCAL_HANDLE_BASE | 0xFFFFu), 0);
    CHECK_EQ(last_error(), 6);
    CHECK_EQ(d2r_LocalSize(M, 0x1234u), 0); /* not a heap block         */
    CHECK_EQ(last_error(), 6);
    CHECK_EQ(d2r_LocalUnlock(M, D2R_LOCAL_HANDLE_BASE | 0xFFFFu), 0);
    CHECK_EQ(last_error(), 6);
}

static void test_local_discard(void) {
    uint32_t h, p;
    uint8_t *hp;

    /* FIXED objects cannot discard: NULL + INVALID_PARAMETER, and the
     * block stays allocated, sized and byte-identical                   */
    p = d2r_LocalAlloc(M, D2R_LMEM_ZEROINIT, 40);
    CHECK(p != 0);
    hp = d2r_mem_host_ptr(M, p, 40);
    CHECK(hp != NULL);
    memset(hp, 0xCD, 40);
    d2r_SetLastError(0);
    CHECK_EQ(d2r_LocalDiscard(M, p), 0);
    CHECK_EQ(last_error(), 87);  /* ERROR_INVALID_PARAMETER              */
    CHECK_EQ(d2r_LocalSize(M, p) >= 40, 1); /* object untouched          */
    hp = d2r_mem_host_ptr(M, p, 1);
    CHECK(hp != NULL && hp[0] == 0xCD);
    CHECK_EQ(d2r_LocalFree(M, p), 0);

    /* movable discard lifecycle: locked objects cannot discard         */
    h = d2r_LocalAlloc(M, D2R_LMEM_MOVEABLE | D2R_LMEM_ZEROINIT, 96);
    CHECK(h != 0);
    p = d2r_LocalLock(M, h);
    CHECK(p != 0);
    hp = d2r_mem_host_ptr(M, p, 96);
    CHECK(hp != NULL);
    memset(hp, 0x5A, 96);
    d2r_SetLastError(0);
    CHECK_EQ(d2r_LocalDiscard(M, h), 0); /* lock count must be zero      */
    CHECK_EQ(last_error(), 87);
    CHECK_EQ(d2r_LocalUnlock(M, h), 0);  /* drop the lock (SUCCESS)      */
    CHECK_EQ(last_error(), 0);

    /* discard: SAME handle, LMEM_DISCARDED state                       */
    CHECK_EQ(d2r_LocalDiscard(M, h), h);
    CHECK_EQ(d2r_LocalSize(M, h), 0);
    CHECK_EQ(d2r_LocalLock(M, h), 0);
    CHECK_EQ(last_error(), 157);         /* ERROR_DISCARDED              */
    CHECK_EQ(d2r_LocalUnlock(M, h), 0);  /* discarded = not locked       */
    CHECK_EQ(last_error(), 158);         /* ERROR_NOT_LOCKED             */
    /* re-discard is an idempotent success (LocalReAlloc(h,0,MOVEABLE)) */
    CHECK_EQ(d2r_LocalDiscard(M, h), h);

    /* ReAlloc re-materializes zeroed under the same handle             */
    CHECK_EQ(d2r_LocalReAlloc(M, h, 48, D2R_LMEM_MOVEABLE |
                                           D2R_LMEM_ZEROINIT), h);
    CHECK_EQ(d2r_LocalSize(M, h) >= 48, 1);
    p = d2r_LocalLock(M, h);
    CHECK(p != 0);
    hp = d2r_mem_host_ptr(M, p, 48);
    CHECK(hp != NULL);
    CHECK_EQ(hp[0], 0);                  /* fresh block, NOT the old 0x5A */
    CHECK_EQ(hp[47], 0);
    hp[0] = 0x11;
    CHECK_EQ(d2r_LocalUnlock(M, h), 0);
    /* realloc-to-zero discards; explicit discard stays idempotent      */
    CHECK_EQ(d2r_LocalReAlloc(M, h, 0, D2R_LMEM_MOVEABLE), h);
    CHECK_EQ(d2r_LocalDiscard(M, h), h);
    /* freeing a discarded object needs no heap free                    */
    CHECK_EQ(d2r_LocalFree(M, h), 0);

    /* a zero-byte movable allocation is born discarded: discard is a
     * no-op success                                                    */
    h = d2r_LocalAlloc(M, D2R_LMEM_MOVEABLE, 0);
    CHECK(h != 0);
    CHECK_EQ(d2r_LocalDiscard(M, h), h);
    CHECK_EQ(d2r_LocalFree(M, h), 0);

    /* error paths: NULL and unknown movable tags are INVALID_HANDLE    */
    d2r_SetLastError(0);
    CHECK_EQ(d2r_LocalDiscard(M, 0), 0);
    CHECK_EQ(last_error(), 6);
    CHECK_EQ(d2r_LocalDiscard(M, D2R_LOCAL_HANDLE_BASE | 0xFFFFu), 0);
    CHECK_EQ(last_error(), 6);
    /* any other pointer-shaped handle is fixed: 87, object untouched   */
    CHECK_EQ(d2r_LocalDiscard(M, 0xDEADBEEFu), 0);
    CHECK_EQ(last_error(), 87);
}

/* ------------------------------------------------------------------ *
 * C. module registry + adapters                                        *
 * ------------------------------------------------------------------ */

static void write_guest_strings(void) {
    uint8_t *a  = d2r_mem_host_ptr(M, GSTR_A, 8);
    uint8_t *w  = d2r_mem_host_ptr(M, GSTR_W, 16);
    uint8_t *ty = d2r_mem_host_ptr(M, GSTR_T, 8);
    uint8_t *my = d2r_mem_host_ptr(M, GSTR_MY, 16);
    uint8_t *al = d2r_mem_host_ptr(M, GSTR_AL, 12);
    uint8_t *aa = d2r_mem_host_ptr(M, GSTR_AA, 8);
    uint8_t *ms = d2r_mem_host_ptr(M, GSTR_MS, 8);
    CHECK(a && w && ty && my && al && aa && ms);
    memcpy(a, "Table\0", 6);
    memcpy(w, "T\0a\0b\0l\0e\0\0\0", 12);
    memcpy(ty, "MYTYPE\0", 7);
    memcpy(my, "M\0Y\0T\0Y\0P\0E\0\0\0", 14);
    memcpy(al, "A\0l\0p\0h\0a\0\0\0", 12);
    memcpy(aa, "Alpha\0", 6);
    memcpy(ms, "NoType\0", 7);
}

static void test_find_load_size(void) {
    uint32_t h1, h2, hg;

    /* ordinal path (hModule NULL = the main image). Seed LastError 0:
     * a successful FindResource must NOT touch it (Win32 convention). */
    d2r_SetLastError(0);
    h1 = call3("FindResourceA", 0, 10, 7); /* (h, lpType, lpName) Win32 */
    CHECK((h1 & ~0xFFFFu) == D2R_RSRC_HRSRC_BASE);
    CHECK_EQ(d2r_GetLastError(), 0);
    /* same query -> the SAME handle (Win32 FindResource determinism)  */
    h2 = call3("FindResourceA", 0, 10, 7);
    CHECK_EQ(h2, h1);

    CHECK_EQ(call2("SizeofResource", 0, h1), 7);
    CHECK_EQ(call2("SizeofResource", D2R_MODULE_HANDLE, h1), 7);

    hg = call2("LoadResource", 0, h1);
    CHECK(hg != 0);
    {
        const uint8_t *v = d2r_mem_host_ptr(M, hg, 7);
        CHECK(v && memcmp(v, "ORD7-EN", 7) == 0); /* FIRST language     */
    }
    /* idempotent: same handle on re-load                              */
    CHECK_EQ(call2("LoadResource", 0, h1), hg);
    CHECK_EQ(call1("LockResource", hg), hg);

    /* FreeResource releases the copy; LoadResource re-copies          */
    CHECK_EQ(call1("FreeResource", hg), 1);
    CHECK_EQ(call1("FreeResource", hg), 0);
    CHECK_EQ(d2r_GetLastError(), 6);
    {
        uint32_t hg2 = call2("LoadResource", 0, h1);
        CHECK(hg2 != 0);
        CHECK_EQ(call1("FreeResource", hg2), 1);
    }

    /* named path: ANSI guest string, case-insensitive                 */
    h2 = call3("FindResourceA", 0, 10, GSTR_A);
    CHECK((h2 & ~0xFFFFu) == D2R_RSRC_HRSRC_BASE);
    CHECK_EQ(call2("SizeofResource", 0, h2), 7);
    {
        uint32_t hg2 = call2("LoadResource", 0, h2);
        const uint8_t *v = d2r_mem_host_ptr(M, hg2, 7);
        CHECK(v && memcmp(v, "TBLDATA", 7) == 0);
        CHECK_EQ(call1("FreeResource", hg2), 1);
    }
    {
        uint8_t *a = d2r_mem_host_ptr(M, GSTR_A, 8);
        memcpy(a, "tABLE\0", 6);
        CHECK_EQ(call3("FindResourceA", 0, 10, GSTR_A), h2);
    }

    /* FindResourceW: UTF-16 guest name resolves to the SAME handle    */
    CHECK_EQ(call3("FindResourceW", 0, 10, GSTR_W), h2);

    /* misses with Win32 error selection                               */
    CHECK_EQ(call3("FindResourceA", 0, 10, 999), 0); /* name missing    */
    CHECK_EQ(d2r_GetLastError(), 1814);
    CHECK_EQ(call3("FindResourceA", 0, 5, 7), 0);    /* type missing    */
    CHECK_EQ(d2r_GetLastError(), 1813);
    CHECK_EQ(call3("FindResourceA", 0, GSTR_T, 7), 0); /* unknown string */
    CHECK_EQ(d2r_GetLastError(), 1813); /* type: fixture 1 has no "MYTYPE" */
    CHECK_EQ(call3("FindResourceA", 0x00500001u, 10, 7), 0); /* module  */
    CHECK_EQ(d2r_GetLastError(), 1812);
    d2r_SetLastError(0); /* success below must NOT touch LastError       */
    CHECK_EQ(call3("FindResourceA", 0, 10, 7), h1);
    CHECK_EQ(d2r_GetLastError(), 0);
    (void)h1;
}

static void test_enum(void) {
    /* full enumeration: RT_RCDATA has two names                       */
    g_enum_n = 0;
    g_enum_stop_after = 0;
    CHECK_EQ(call4("EnumResourceNamesA", 0, 10, CB_ADDR, 0x77), 1);
    CHECK_EQ(g_enum_n, 2);
    CHECK_EQ(g_enum[0].is_id, 1);
    CHECK_EQ(g_enum[0].name_raw, 7);
    CHECK_EQ(g_enum[0].type_arg, 10);
    CHECK_EQ(g_enum[0].lparam, 0x77);
    CHECK_EQ(g_enum[1].is_id, 0);
    CHECK_STR(g_enum[1].ansi, "Table");

    /* RT_STRING: one name                                             */
    g_enum_n = 0;
    CHECK_EQ(call4("EnumResourceNamesA", 0, 6, CB_ADDR, 0), 1);
    CHECK_EQ(g_enum_n, 1);
    CHECK_EQ(g_enum[0].name_raw, 1);

    /* the guest can stop the enumeration; the adapter still succeeds  */
    g_enum_n = 0;
    g_enum_stop_after = 1;
    CHECK_EQ(call4("EnumResourceNamesA", 0, 10, CB_ADDR, 0), 1);
    CHECK_EQ(g_enum_n, 1);
    g_enum_stop_after = 0;

    /* W twin: the name arrives as UTF-16                              */
    g_enum_n = 0;
    CHECK_EQ(call4("EnumResourceNamesW", 0, 10, CB_ADDR, 0), 1);
    CHECK_EQ(g_enum_n, 2);
    CHECK(g_enum[1].wstr[0] == 'T' && g_enum[1].wstr[5] == 0);

    /* misses                                                          */
    g_enum_n = 0;
    CHECK_EQ(call4("EnumResourceNamesA", 0, 5, CB_ADDR, 0), 0);
    CHECK_EQ(d2r_GetLastError(), 1813);
    CHECK_EQ(call4("EnumResourceNamesA", 0x00500001u, 10, CB_ADDR, 0), 0);
    CHECK_EQ(d2r_GetLastError(), 1812);
    CHECK_EQ(g_enum_n, 0);
}

/* ------------------------------------------------------------------ *
 * D. FindResourceEx best-language + custom string TYPEs                *
 * ------------------------------------------------------------------ */

static void test_find_ex_core(void) {
    d2r_rsrc t, u;
    d2r_rsrc_query q;
    d2r_rsrc_entry e;

    /* fixture 1: RT_RCDATA ord 7 carries 0x409 then 0x407             */
    CHECK_EQ(d2r_rsrc_open(&t, pe, pe_len), D2R_RSRC_OK);
    memset(&q, 0, sizeof q);
    q.type_id   = 10;
    q.name_id   = 7;
    q.have_lang = 1;
    q.lang      = 0x409;
    CHECK_EQ(d2r_rsrc_find_q(&t, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "ORD7-EN", 7) == 0);
    q.lang = 0x407;                    /* the exact other language      */
    CHECK_EQ(d2r_rsrc_find_q(&t, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "ORD7-DE", 7) == 0);
    q.lang = 0x40c;                    /* no exact, no neutral: FIRST   */
    CHECK_EQ(d2r_rsrc_find_q(&t, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "ORD7-EN", 7) == 0);
    /* named name under the language filter ("Table" has only 0x409)   */
    q.name_id   = 0;
    q.name_ansi = "Table";
    q.lang      = 0x407;
    CHECK_EQ(d2r_rsrc_find_q(&t, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "TBLDATA", 7) == 0);
    q.lang = 0x409;
    CHECK_EQ(d2r_rsrc_find_q(&t, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "TBLDATA", 7) == 0);
    /* have_lang = 0 keeps FindResource's first-leaf rule              */
    memset(&q, 0, sizeof q);
    q.type_id = 10;
    q.name_id = 7;
    CHECK_EQ(d2r_rsrc_find_q(&t, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "ORD7-EN", 7) == 0);
    CHECK_EQ(d2r_rsrc_find_q(&t, NULL, &e), D2R_RSRC_ERR_ARG);
    CHECK_EQ(d2r_rsrc_find_q(NULL, &q, &e), D2R_RSRC_ERR_ARG);

    /* fixture 2: string TYPE "MYTYPE"; ord 42 has 0x409 + 0x407 (no
     * neutral); named "Alpha" has 0x409, NEUTRAL 0, 0x407             */
    CHECK_EQ(d2r_rsrc_open(&u, pe2, pe2_len), D2R_RSRC_OK);
    CHECK_EQ(d2r_rsrc_count(&u), 6);
    memset(&q, 0, sizeof q);
    q.type_ansi = "mytype";            /* case-folded TYPE match        */
    q.name_id   = 42;
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_OK);
    CHECK_EQ(e.type, 0);               /* named type: no ID             */
    CHECK(memcmp(e.data, "MYEN-1", 6) == 0);
    q.have_lang = 1;
    q.lang      = 0x407;
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "MYDE-1", 6) == 0);
    q.lang = 0x40c;                    /* no neutral on 42: FIRST       */
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "MYEN-1", 6) == 0);
    q.name_id   = 0;
    q.name_ansi = "ALPHA";             /* folded name match             */
    q.lang      = 0x407;
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "ALDE", 4) == 0);
    q.lang = 0x40c;                    /* the NEUTRAL step              */
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_OK);
    CHECK_EQ(e.lang, 0);
    CHECK(memcmp(e.data, "ALNEU", 5) == 0);
    q.lang = 0x409;
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_OK);
    CHECK(memcmp(e.data, "ALEN", 4) == 0);
    /* misses: name near-miss, type near-miss, string never matches ID */
    q.lang      = 0x409;
    q.name_ansi = "Alph";
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_ERR_NOT_FOUND);
    q.type_ansi = "MYTYPES";
    q.name_ansi = "Alpha";
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_ERR_NOT_FOUND);
    q.type_ansi = "10";
    CHECK_EQ(d2r_rsrc_find_q(&u, &q, &e), D2R_RSRC_ERR_NOT_FOUND);

    /* string-type name enumeration                                    */
    {
        d2r_rsrc_name nm[4];
        CHECK_EQ(d2r_rsrc_names_of_type_named(&u, "MyType", nm, 4), 2);
        CHECK_EQ(nm[0].id, 42);
        CHECK(nm[0].utf16 == NULL);
        CHECK(nm[1].id == 0 && nm[1].utf16 && nm[1].cch == 5 &&
              memcmp(nm[1].utf16, "A\0l\0p\0h\0a\0", 10) == 0);
        CHECK_EQ(d2r_rsrc_names_of_type_named(&u, "NoSuch", nm, 4), 0);
        CHECK_EQ(d2r_rsrc_names_of_type_named(&u, NULL, nm, 4), 0);
        CHECK_EQ(d2r_rsrc_name_at_named(&u, "mytype", 1, &nm[0]),
                 D2R_RSRC_OK);
        CHECK_EQ(nm[0].cch, 5);
        CHECK_EQ(d2r_rsrc_name_at_named(&u, "mytype", 2, &nm[0]),
                 D2R_RSRC_ERR_NOT_FOUND);
        CHECK_EQ(d2r_rsrc_name_at_named(&u, NULL, 0, &nm[0]),
                 D2R_RSRC_ERR_ARG);
    }

    /* fixture-2 truncation at every byte below its validity threshold */
    for (size_t cut = 1; cut < FIX2_MIN_OK; cut++) {
        int rc = d2r_rsrc_open(&u, pe2, cut);
        CHECK(rc != D2R_RSRC_OK);
    }
    CHECK_EQ(d2r_rsrc_open(&u, pe2, FIX2_MIN_OK), D2R_RSRC_OK);
}

static void test_ex_adapters(void) {
    uint32_t h, h2, hg;
    const uint8_t *v;

    /* FindResourceExA(HMODULE, TYPE, name, LANGID) on module 2        */
    d2r_SetLastError(0);
    h = call4("FindResourceExA", MOD2, 10, 7, 0x409);
    CHECK((h & ~0xFFFFu) == D2R_RSRC_HRSRC_BASE);
    CHECK_EQ(d2r_GetLastError(), 0);   /* success must not set an error */
    h2 = call4("FindResourceExA", MOD2, 10, 7, 0x409);
    CHECK_EQ(h2, h);                   /* same query -> ONE handle      */
    /* the first leaf IS the 0x409 leaf: FindResourceA lands on it too */
    CHECK_EQ(call3("FindResourceA", MOD2, 10, 7), h);
    hg = call2("LoadResource", MOD2, h);
    v  = d2r_mem_host_ptr(M, hg, 4);
    CHECK(v && memcmp(v, "RCD2", 4) == 0);
    CHECK_EQ(call2("SizeofResource", MOD2, h), 4);
    CHECK_EQ(call1("FreeResource", hg), 1);

    /* string TYPE through the A adapter + ID name + language pick     */
    h = call4("FindResourceExA", MOD2, GSTR_T, 42, 0x407);
    CHECK((h & ~0xFFFFu) == D2R_RSRC_HRSRC_BASE);
    hg = call2("LoadResource", MOD2, h);
    v  = d2r_mem_host_ptr(M, hg, 6);
    CHECK(v && memcmp(v, "MYDE-1", 6) == 0);
    CHECK_EQ(call1("FreeResource", hg), 1);
    /* no exact, no neutral on 42: the FIRST language leaf             */
    h2 = call4("FindResourceExA", MOD2, GSTR_T, 42, 0x40c);
    CHECK(h2 != h);
    hg = call2("LoadResource", MOD2, h2);
    v  = d2r_mem_host_ptr(M, hg, 6);
    CHECK(v && memcmp(v, "MYEN-1", 6) == 0);
    CHECK_EQ(call1("FreeResource", hg), 1);
    /* Ex 0x409 == the any-language handle (the first leaf is 0x409)   */
    CHECK_EQ(call4("FindResourceExA", MOD2, GSTR_T, 42, 0x409),
             call3("FindResourceA", MOD2, GSTR_T, 42));

    /* W adapter: string type + string NAME, UTF-16 guest strings      */
    h = call4("FindResourceExW", MOD2, GSTR_MY, GSTR_AL, 0x409);
    hg = call2("LoadResource", MOD2, h);
    v  = d2r_mem_host_ptr(M, hg, 4);
    CHECK(v && memcmp(v, "ALEN", 4) == 0);
    CHECK_EQ(call1("FreeResource", hg), 1);
    /* the neutral step through W                                      */
    h2 = call4("FindResourceExW", MOD2, GSTR_MY, GSTR_AL, 0x40c);
    CHECK(h2 != h);
    hg = call2("LoadResource", MOD2, h2);
    v  = d2r_mem_host_ptr(M, hg, 5);
    CHECK(v && memcmp(v, "ALNEU", 5) == 0);
    CHECK_EQ(call1("FreeResource", hg), 1);
    /* A and W of the same query resolve to ONE handle (folded keys)   */
    CHECK_EQ(call4("FindResourceExA", MOD2, GSTR_T, GSTR_AA, 0x409), h);
    CHECK_EQ(call3("FindResourceW", MOD2, GSTR_MY, GSTR_AL), h);

    /* misses keep the Win32 error selection                           */
    CHECK_EQ(call4("FindResourceExA", MOD2, GSTR_T, 4242, 0), 0);
    CHECK_EQ(d2r_GetLastError(), 1814);
    CHECK_EQ(call4("FindResourceExA", MOD2, GSTR_MS, 42, 0), 0);
    CHECK_EQ(d2r_GetLastError(), 1813);
    CHECK_EQ(call4("FindResourceExA", 0x00500009u, 10, 7, 0x409), 0);
    CHECK_EQ(d2r_GetLastError(), 1812);
    /* the main image (fixture 1) has no "MYTYPE": type miss           */
    CHECK_EQ(call4("FindResourceExA", 0, GSTR_T, 7, 0x409), 0);
    CHECK_EQ(d2r_GetLastError(), 1813);
}

static void test_enum_string_type(void) {
    /* EnumResourceNamesA over the string TYPE "MYTYPE"                */
    g_enum_n = 0;
    g_enum_stop_after = 0;
    CHECK_EQ(call4("EnumResourceNamesA", MOD2, GSTR_T, CB_ADDR, 0x21), 1);
    CHECK_EQ(g_enum_n, 2);
    CHECK_EQ(g_enum[0].is_id, 1);
    CHECK_EQ(g_enum[0].name_raw, 42);
    CHECK_EQ(g_enum[0].type_arg, GSTR_T); /* the string passes through  */
    CHECK_EQ(g_enum[0].lparam, 0x21);
    CHECK_EQ(g_enum[1].is_id, 0);
    CHECK_STR(g_enum[1].ansi, "Alpha");

    /* W twin over the UTF-16 type string                              */
    g_enum_n = 0;
    CHECK_EQ(call4("EnumResourceNamesW", MOD2, GSTR_MY, CB_ADDR, 0), 1);
    CHECK_EQ(g_enum_n, 2);
    CHECK(g_enum[0].is_id == 1 && g_enum[0].name_raw == 42);
    CHECK(g_enum[1].wstr[0] == 'A' && g_enum[1].wstr[5] == 0);
    CHECK_EQ(g_enum[1].type_arg, GSTR_MY);

    /* misses                                                          */
    g_enum_n = 0;
    CHECK_EQ(call4("EnumResourceNamesA", MOD2, GSTR_MS, CB_ADDR, 0), 0);
    CHECK_EQ(d2r_GetLastError(), 1813);
    CHECK_EQ(g_enum_n, 0);
}

/* ---- EnumResourceTypes: ROOT-level type enumeration ---------------- */

static void test_enum_types(void) {
    d2r_rsrc     t, t2;
    d2r_rsrc_type ty[4];

    /* core: fixture 1 root = RT_RCDATA(10) then RT_STRING(6) */
    CHECK_EQ(d2r_rsrc_open(&t, pe, pe_len), D2R_RSRC_OK);
    CHECK_EQ(d2r_rsrc_types(&t, NULL, 0), 2);
    memset(ty, 0xAA, sizeof ty);
    CHECK_EQ(d2r_rsrc_types(&t, ty, 4), 2);
    CHECK_EQ(ty[0].id, 10);
    CHECK(ty[0].utf16 == NULL && ty[0].cch == 0);
    CHECK_EQ(ty[1].id, 6);
    CHECK(ty[1].utf16 == NULL);
    /* cap 1: total is still 2, only slot 0 filled */
    CHECK_EQ(d2r_rsrc_types(&t, ty, 1), 2);
    CHECK_EQ(ty[0].id, 10);
    CHECK_EQ(d2r_rsrc_type_at(&t, 0, &ty[0]), D2R_RSRC_OK);
    CHECK_EQ(ty[0].id, 10);
    CHECK_EQ(d2r_rsrc_type_at(&t, 1, &ty[0]), D2R_RSRC_OK);
    CHECK_EQ(ty[0].id, 6);
    CHECK_EQ(d2r_rsrc_type_at(&t, 2, &ty[0]), D2R_RSRC_ERR_NOT_FOUND);
    CHECK_EQ(d2r_rsrc_type_at(NULL, 0, &ty[0]), D2R_RSRC_ERR_ARG);
    CHECK_EQ(d2r_rsrc_types(NULL, ty, 4), 0);

    /* core: fixture 2 root = RT_RCDATA(10) + named L"MYTYPE" */
    CHECK_EQ(d2r_rsrc_open(&t2, pe2, pe2_len), D2R_RSRC_OK);
    CHECK_EQ(d2r_rsrc_types(&t2, NULL, 0), 2);
    CHECK_EQ(d2r_rsrc_types(&t2, ty, 4), 2);
    CHECK_EQ(ty[0].id, 10);
    CHECK_EQ(ty[1].id, 0);
    CHECK(ty[1].utf16 && ty[1].cch == 6 &&
          memcmp(ty[1].utf16, "M\0Y\0T\0Y\0P\0E\0", 12) == 0);
    CHECK_EQ(d2r_rsrc_type_at(&t2, 1, &ty[0]), D2R_RSRC_OK);
    CHECK(ty[0].utf16 != NULL && ty[0].cch == 6);
    CHECK_EQ(d2r_rsrc_type_at(&t2, 2, &ty[0]), D2R_RSRC_ERR_NOT_FOUND);

    /* adapter A, main module: both ID types reach the callback in order */
    g_enum_n = 0;
    g_enum_stop_after = 0;
    CHECK_EQ(call3("EnumResourceTypesA", 0, CB3_ADDR, 0x33), 1);
    CHECK_EQ(g_enum_n, 2);
    CHECK_EQ(g_enum[0].is_id, 1);
    CHECK_EQ(g_enum[0].name_raw, 10);
    CHECK_EQ(g_enum[0].lparam, 0x33);
    CHECK_EQ(g_enum[1].is_id, 1);
    CHECK_EQ(g_enum[1].name_raw, 6);

    /* callback stop: the adapter still reports success (Win32 quirk) */
    g_enum_n = 0;
    g_enum_stop_after = 1;
    CHECK_EQ(call3("EnumResourceTypesA", 0, CB3_ADDR, 0), 1);
    CHECK_EQ(g_enum_n, 1);
    g_enum_stop_after = 0;

    /* W on the string-typed module: L"MYTYPE" passes through as UTF-16 */
    g_enum_n = 0;
    CHECK_EQ(call3("EnumResourceTypesW", MOD2, CB3_ADDR, 0x44), 1);
    CHECK_EQ(g_enum_n, 2);
    CHECK_EQ(g_enum[0].is_id, 1);
    CHECK_EQ(g_enum[0].name_raw, 10);
    CHECK_EQ(g_enum[1].is_id, 0);
    CHECK(g_enum[1].wstr[0] == 'M' && g_enum[1].wstr[5] == 'E' &&
          g_enum[1].wstr[6] == 0);
    CHECK_EQ(g_enum[1].lparam, 0x44);

    /* A on the string-typed module: the Latin-1 fold reaches the guest */
    g_enum_n = 0;
    CHECK_EQ(call3("EnumResourceTypesA", MOD2, CB3_ADDR, 0), 1);
    CHECK_EQ(g_enum_n, 2);
    CHECK_EQ(g_enum[1].is_id, 0);
    CHECK_STR(g_enum[1].ansi, "MYTYPE");

    /* unknown module: 0 + ERROR_RESOURCE_DATA_NOT_FOUND, no callbacks */
    g_enum_n = 0;
    CHECK_EQ(call3("EnumResourceTypesA", 0xDEAD001u, CB3_ADDR, 0), 0);
    CHECK_EQ(d2r_GetLastError(), 1812);
    CHECK_EQ(g_enum_n, 0);
    CHECK_EQ(call3("EnumResourceTypesW", 0xDEAD002u, CB3_ADDR, 0), 0);
    CHECK_EQ(d2r_GetLastError(), 1812);
}

static void test_registration_and_reset(void) {
    uint32_t n = 0;
    const d2r_rsrc_adapter *t;
    struct { const char *name; uint32_t nargs; } want[] = {
        {"FindResourceA", 3},      {"LoadResource", 2},
        {"LockResource", 1},       {"SizeofResource", 2},
        {"FreeResource", 1},       {"FindResourceW", 3},
        {"FindResourceExA", 4},    {"FindResourceExW", 4},
        {"EnumResourceNamesA", 4}, {"EnumResourceNamesW", 4},
        {"EnumResourceTypesA", 3}, {"EnumResourceTypesW", 3},
        {"LocalAlloc", 2},         {"LocalFree", 1},
        {"LocalReAlloc", 3},       {"LocalSize", 1},
        {"LocalLock", 1},          {"LocalUnlock", 1},
        {"LocalDiscard", 1},
    };

    t = d2r_kernel32_rsrc_table(&n);
    CHECK_EQ(n, 19);
    for (uint32_t i = 0; i < n; i++) {
        CHECK(t[i].fn != NULL);
        CHECK_STR(t[i].dll, "KERNEL32.dll");
        CHECK_EQ(t[i].conv, D2R_CONV_STDCALL);
        CHECK_EQ(t[i].nargs, want[i].nargs);
        CHECK_STR(t[i].name, want[i].name);
    }
    CHECK_EQ(d2r_register_kernel32_rsrc(), 0);
    /* the Local adapters drive the same family bodies                 */
    {
        uint32_t p = call2("LocalAlloc", D2R_LMEM_ZEROINIT, 24);
        CHECK(p != 0);
        CHECK_EQ(call1("LocalSize", p) >= 24, 1);
        CHECK_EQ(call1("LocalFree", p), 0);
        /* LocalDiscard marshals like the other one-arg adapters       */
        p = call2("LocalAlloc", D2R_LMEM_MOVEABLE, 24);
        CHECK(p != 0);
        CHECK_EQ(call1("LocalDiscard", p), p);
        CHECK_EQ(call1("LocalSize", p), 0);
        CHECK_EQ(call1("LocalFree", p), 0);
    }
    d2r_shim_reset();

    /* module registry forget: resources are gone after the reset      */
    d2r_rsrc_reset();
    CHECK_EQ(call3("FindResourceA", 0, 10, 7), 0);
    CHECK_EQ(d2r_GetLastError(), 1812);
    CHECK_EQ(call2("SizeofResource", 0, D2R_RSRC_HRSRC_BASE), 0);
    CHECK_EQ(d2r_GetLastError(), 6);
}

/* ------------------------------------------------------------------ */

int main(void) {
    static uint8_t fixture[FIX_LEN];
    static uint8_t fixture2[FIX2_LEN];

    pe = fixture;
    pe_len = build_resource_pe(pe, sizeof fixture);
    CHECK_EQ(pe_len, FIX_LEN);
    pe2 = fixture2;
    pe2_len = build_strtype_pe(pe2, sizeof fixture2);
    CHECK_EQ(pe2_len, FIX2_LEN);

    /* production-style arena: reserved, pages mapped on demand        */
    M = d2r_mem_reserve();
    CHECK(M != NULL);
    CHECK_EQ(d2r_mem_map(M, GSTR_A & ~0xFFFu, 0x1000,
                         D2R_PROT_READ | D2R_PROT_WRITE), 0);
    CHECK_EQ(d2r_thread_setup_main(&C, M), 0);
    d2r_cpu_set_trap(on_cpu_trap, NULL);
    d2r_mem_set_trap(M, on_mem_trap, NULL);
    d2r_dispatch_init(M, g_cb2_targets, 0);
    {
        static d2r_target sorted[2];
        memcpy(sorted, g_cb2_targets, sizeof sorted);
        d2r_set_targets(sorted, 2);
    }
    CHECK_EQ(d2r_rsrc_set_module(D2R_MODULE_HANDLE, pe, pe_len), 0);
    CHECK_EQ(d2r_rsrc_set_module(MOD2, pe2, pe2_len), 0);
    CHECK_EQ(d2r_rsrc_set_module(0, pe, pe_len), -1); /* NULL module     */
    write_guest_strings();

    test_walker();
    test_local_fixed();
    test_local_movable();
    test_local_modify_and_errors();
    test_local_discard();
    test_find_load_size();
    test_enum();
    test_find_ex_core();
    test_ex_adapters();
    test_enum_string_type();
    test_enum_types();
    test_registration_and_reset();

    CHECK_EQ(g_cpu_traps, 0);
    CHECK_EQ(g_mem_traps, 0);

    printf("kernel32_rsrc_adapters: %u checks, %u failed\n", checks, failed);
    d2r_mem_destroy(M);
    return failed ? 1 : 0;
}
