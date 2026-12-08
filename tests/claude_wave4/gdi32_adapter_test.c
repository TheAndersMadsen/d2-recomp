/* gdi32_adapter_test.c — synthetic guest-ABI test for d2r_register_gdi32().
 *
 * A tiny in-memory PE32 imports the 23 GDI32 names observed in 1.14b
 * Game.exe. A hand-written "lifted function" (one generic trampoline, the
 * shape pcodelift emits: push args right-to-left, push return address,
 * CALLIND through the IAT slot) calls each import through the real
 * dispatcher with the real user32shim GDI model behind it. Checked:
 *   - registration order contract and a contract table installed from an
 *     INDEPENDENT stack_bytes list (any adapter/contract mismatch traps);
 *   - every call returns with ESP exactly where it started (stdcall pop);
 *   - EAX results, guest out-pointers, 32-bit INT character widths, DIB
 *     stride/top_down metadata, palette clamps, StretchBlt pixels,
 *     compatible-DC object restore and failure paths, with zero traps.
 * All pixel data and structures are invented here; no game bytes.
 *
 * Build (from the repo root):
 *   cc -std=c11 -O2 -g -Wall -Wextra -Werror -Iruntime/include -pthread \
 *      tests/claude_wave4/gdi32_adapter_test.c runtime/src/gdi32_adapters.c \
 *      runtime/src/user32shim.c runtime/src/dispatch.c runtime/src/cpu.c \
 *      runtime/src/pe_image.c runtime/src/address_space.c -o <out>
 * `<out> --dump` prints "<name> <stack_bytes>" for every registered adapter
 * (used to diff against metadata/win32-import-contracts.json). */
#if defined(__unix__) || defined(__unix) || defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/gdi32_adapters.h"
#include "d2r/pe_image.h"
#include "d2r/teb.h"
#include "d2r/user32shim.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- fakes for winshim's TEB accessors (dispatch.c needs them) ---------- */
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

static unsigned cpu_traps, mem_traps;
static void count_cpu_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    cpu_traps++;
    fprintf(stderr, "unexpected cpu trap at %08x: %s\n", pc, what);
}
static void count_mem_trap(const d2r_trap_info *i, void *user) {
    (void)user;
    mem_traps++;
    fprintf(stderr, "unexpected guest memory trap at %08x pc %08x\n", i->addr,
            i->pc);
}

/* ---- independent import list: name, stack_bytes (from the catalogue) ---- */
typedef struct { const char *name; uint32_t stack_bytes; } want_t;
static const want_t WANT[] = {
    {"CreateBitmap", 20}, {"CreateCompatibleBitmap", 12},
    {"CreateCompatibleDC", 4}, {"CreateDCA", 16}, {"CreateDIBSection", 24},
    {"CreateFontA", 56}, {"CreatePalette", 4}, {"DeleteDC", 4},
    {"DeleteObject", 4}, {"GdiFlush", 0}, {"GdiSetBatchLimit", 4},
    {"GetCharWidthA", 16}, {"GetPixel", 12}, {"GetStockObject", 4},
    {"RealizePalette", 4}, {"SelectObject", 8}, {"SelectPalette", 12},
    {"SetBkColor", 8}, {"SetBkMode", 8}, {"SetDIBColorTable", 16},
    {"SetPaletteEntries", 16}, {"SetTextColor", 8}, {"StretchBlt", 44},
};
#define NWANT ((uint32_t)(sizeof WANT / sizeof WANT[0]))
static int called[NWANT];

/* ---- synthetic PE: .text @0x1000 (ret), .rdata @0x2000 (imports) -------- */
#define BASE   0x00400000u
#define RDATA  0x2000u
#define IAT_OFF 0x100u
#define IAT_VA (BASE + RDATA + IAT_OFF)
#define PE_FILE 0x1600u

static uint8_t pe[PE_FILE];
static void p16(uint32_t o, uint32_t v) { pe[o] = (uint8_t)v; pe[o + 1] = (uint8_t)(v >> 8); }
static void p32(uint32_t o, uint32_t v) { p16(o, v & 0xFFFF); p16(o + 2, v >> 16); }

static void build_pe(void) {
    memset(pe, 0, sizeof pe);
    pe[0] = 'M'; pe[1] = 'Z'; p32(0x3C, 0x40);
    memcpy(pe + 0x40, "PE\0\0", 4);
    uint32_t coff = 0x44, opt = coff + 20, sect = opt + 224;
    p16(coff, 0x014C); p16(coff + 2, 2); p16(coff + 16, 224); p16(coff + 18, 0x0102);
    p16(opt, 0x010B); p32(opt + 16, 0x1000); p32(opt + 28, BASE);
    p32(opt + 32, 0x1000); p32(opt + 36, 0x200); p16(opt + 40, 4); p16(opt + 48, 4);
    p32(opt + 56, 0x3000); p32(opt + 60, 0x400); p16(opt + 68, 3); p32(opt + 92, 16);
    p32(opt + 96 + 8, RDATA); p32(opt + 96 + 12, 0x28);          /* import dir */
    static const struct { const char *n; uint32_t va, rawsz, raw, chars; } s[2] = {
        {".text", 0x1000, 0x200, 0x400, 0x60000020u},
        {".rdata", RDATA, 0x1000, 0x600, 0x40000040u}};
    for (int i = 0; i < 2; i++) {
        uint32_t o = sect + 40u * (uint32_t)i;
        memcpy(pe + o, s[i].n, strlen(s[i].n));
        p32(o + 8, 0x1000); p32(o + 12, s[i].va); p32(o + 16, s[i].rawsz);
        p32(o + 20, s[i].raw); p32(o + 36, s[i].chars);
    }
    pe[0x400] = 0xC3;
    uint32_t r = 0x600;                       /* file offset of .rdata */
    /* one descriptor {OFT, 0, 0, Name, FT} + zero terminator */
    p32(r + 0, RDATA + 0x40);                 /* OriginalFirstThunk */
    p32(r + 12, RDATA + 0x180);               /* "GDI32.dll"        */
    p32(r + 16, RDATA + IAT_OFF);             /* FirstThunk         */
    memcpy(pe + r + 0x180, "GDI32.dll", 10);
    uint32_t name_rva = 0x200;
    for (uint32_t i = 0; i < NWANT; i++) {
        p32(r + 0x40 + 4 * i, RDATA + name_rva);
        p32(r + IAT_OFF + 4 * i, RDATA + name_rva);
        memcpy(pe + r + name_rva + 2, WANT[i].name, strlen(WANT[i].name) + 1);
        name_rva += (2 + (uint32_t)strlen(WANT[i].name) + 1 + 1) & ~1u;
    }
}

/* ---- the lifted trampoline ---------------------------------------------- */
static uint32_t esp_of(d2r_cpu *c) { return (uint32_t)d2r_reg_get(c, D2R_REG_ESP, 4); }
static void push(d2r_cpu *c, uint32_t v) {
    uint32_t esp = esp_of(c) - 4u;
    d2r_reg_put(c, D2R_REG_ESP, 4, esp);
    d2r_store(c->mem, esp, 4, v, 0);
}
static void call_iat(d2r_cpu *c, uint32_t slot, uint32_t pc) {
    push(c, pc + 6u);                                      /* call [slot] */
    d2r_dispatch(c, (uint32_t)d2r_load(c->mem, slot, 4, pc), pc);
}
static void ret_n(d2r_cpu *c, uint32_t n) {                /* ret imm16 */
    uint32_t esp = esp_of(c);
    d2r_reg_put(c, D2R_REG_EIP, 4, d2r_load(c->mem, esp, 4, 0));
    d2r_reg_put(c, D2R_REG_ESP, 4, esp + 4u + n);
}

static uint32_t g_esp_before, g_esp_after;
/* 0x401000: cdecl-style helper f(slot_index, nargs, guest_ptr_to_args):
 * pushes the args right to left, calls [IAT + 4*slot], returns its EAX. */
static void f_trampoline(d2r_cpu *c) {
    uint32_t esp = esp_of(c);
    uint32_t slot = (uint32_t)d2r_load(c->mem, esp + 4, 4, 0);
    uint32_t n = (uint32_t)d2r_load(c->mem, esp + 8, 4, 0);
    uint32_t argp = (uint32_t)d2r_load(c->mem, esp + 12, 4, 0);
    g_esp_before = esp_of(c);
    for (uint32_t i = n; i-- > 0;)
        push(c, (uint32_t)d2r_load(c->mem, argp + 4u * i, 4, 0));
    call_iat(c, IAT_VA + 4u * slot, 0x401000);
    g_esp_after = esp_of(c);
    ret_n(c, 0);
}
static const d2r_target targets[] = {{0x00401000u, f_trampoline}};

/* ---- guest memory --------------------------------------------------------- */
#define GUEST_BASE 0x01000000u
#define GUEST_SPAN 0x00010000u
#define GEND (GUEST_BASE + GUEST_SPAN)
#define GS(x) (GUEST_BASE + (x))
#define ARGS GS(0x0000)
#define SRCCOPY 0x00CC0020u

static d2r_memory *g_mem;
static d2r_cpu g_cpu;
static uint64_t g_calls;

static uint32_t m32(uint32_t a) { return d2r_load32(g_mem, a, 0); }
static void w32(uint32_t a, uint32_t v) { d2r_store32(g_mem, a, v, 0); }
static void w16(uint32_t a, uint32_t v) { d2r_store16(g_mem, a, (uint16_t)v, 0); }
static void w8(uint32_t a, uint32_t v) { d2r_store8(g_mem, a, (uint8_t)v, 0); }

/* Call GDI32!name with `n` dwords. Verifies the stdcall pop (ESP identical
 * before/after) and that the dword count is the contract's. */
static uint32_t gcall(const char *name, uint32_t n, ...) {
    uint32_t slot = NWANT;
    for (uint32_t i = 0; i < NWANT; i++)
        if (strcmp(WANT[i].name, name) == 0) slot = i;
    CHECK(slot < NWANT);
    if (slot >= NWANT) return 0;
    CHECK(WANT[slot].stack_bytes == 4 * n);
    called[slot] = 1;
    va_list ap;
    va_start(ap, n);
    for (uint32_t i = 0; i < n; i++) w32(ARGS + 4u * i, va_arg(ap, uint32_t));
    va_end(ap);
    uint32_t targs[3] = {slot, n, ARGS};
    g_esp_before = g_esp_after = 0;
    uint32_t r = d2r_call_guest(&g_cpu, 0x00401000u, targs, 3);
    CHECK(g_esp_before != 0 && g_esp_after == g_esp_before);
    g_calls++;
    return r;
}

static void bmih(uint32_t a, int32_t w, int32_t h, uint32_t bpp,
                 uint32_t comp, uint32_t clr_used) {
    for (uint32_t i = 0; i < 40; i += 4) w32(a + i, 0);
    w32(a, 40); w32(a + 4, (uint32_t)w); w32(a + 8, (uint32_t)h);
    w16(a + 12, 1); w16(a + 14, bpp); w32(a + 16, comp); w32(a + 32, clr_used);
}

/* ---- tests ---------------------------------------------------------------- */
static void test_dc_state_and_stock(void) {
    d2r_user32_reset();
    CHECK(gcall("GetStockObject", 1, 13u) == 0x8000000Du);          /* SYSTEM_FONT */
    CHECK(gcall("GetStockObject", 1, 17u) == 0x80000011u);
    CHECK(gcall("GetStockObject", 1, 99u) == 0);
    CHECK(gcall("GetStockObject", 1, 0xFFFFFFFFu) == 0);            /* -1 */

    uint32_t dc = gcall("CreateCompatibleDC", 1, 0u);
    CHECK(dc != 0);
    CHECK(gcall("CreateCompatibleDC", 1, 0x12345678u) == 0);        /* bad DC */
    CHECK(gcall("SetTextColor", 2, dc, 0x00112233u) == 0);          /* black */
    CHECK(gcall("SetTextColor", 2, dc, 0x00445566u) == 0x00112233u);
    CHECK(gcall("SetBkColor", 2, dc, 0x00A1B2C3u) == 0x00FFFFFFu);  /* white */
    CHECK(gcall("SetBkColor", 2, dc, 0u) == 0x00A1B2C3u);
    CHECK(gcall("SetTextColor", 2, 0u, 1u) == 0xFFFFFFFFu);         /* CLR_INVALID */
    CHECK(gcall("SetBkMode", 2, dc, 1u) == 2u);                     /* OPAQUE */
    CHECK(gcall("SetBkMode", 2, dc, 2u) == 1u);
    CHECK(gcall("SetBkMode", 2, 0u, 1u) == 0u);
    CHECK(gcall("GetPixel", 3, dc, 3u, 4u) == 0u);
    CHECK(gcall("GdiFlush", 0) == 1u);
    CHECK(gcall("GdiSetBatchLimit", 1, 0u) == 10u);                 /* default */
    CHECK(gcall("GdiSetBatchLimit", 1, 5u) == 1u);                  /* 0 -> 1 */
    CHECK(gcall("GdiSetBatchLimit", 1, 7u) == 5u);

    uint32_t dca = gcall("CreateDCA", 4, 0u, 0u, 0u, 0u);
    CHECK(dca != 0 && dca != dc);
    CHECK(gcall("DeleteDC", 1, dca) == 1u);
    CHECK(gcall("DeleteDC", 1, dca) == 0u);
    CHECK(gcall("DeleteDC", 1, dc) == 1u);
}

static void test_compatible_dc_restore(void) {
    d2r_user32_reset();
    uint32_t screen = d2r_GetDC(0); /* USER32 import: fixture, not under test */
    CHECK(screen != 0);
    uint32_t dc1 = gcall("CreateCompatibleDC", 1, screen);
    uint32_t dc2 = gcall("CreateCompatibleDC", 1, dc1);
    CHECK(dc1 && dc2 && dc1 != dc2);
    uint32_t font = gcall("CreateFontA", 14, (uint32_t)-12, 0u, 0u, 0u, 400u,
                          0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
    uint32_t bmp = gcall("CreateBitmap", 5, 8u, 8u, 1u, 1u, 0u);
    CHECK(font && bmp && font != bmp);
    CHECK(gcall("CreateBitmap", 5, 0u, 8u, 1u, 1u, 0u) == 0);
    CHECK(gcall("CreateBitmap", 5, (uint32_t)-8, 8u, 1u, 1u, 0u) == 0);
    uint32_t cbmp = gcall("CreateCompatibleBitmap", 3, screen, 10u, 20u);
    CHECK(cbmp && cbmp != bmp);
    CHECK(gcall("CreateCompatibleBitmap", 3, screen, 0u, 20u) == 0);
    CHECK(gcall("CreateCompatibleBitmap", 3, screen, (uint32_t)-1, 20u) == 0);
    CHECK(gcall("CreateCompatibleBitmap", 3, 0x777u, 10u, 20u) == 0);

    /* objects replace the stock selections and report them back */
    CHECK(gcall("SelectObject", 2, dc1, font) == 0x8000000Du);
    CHECK(gcall("SelectObject", 2, dc1, bmp) == 0x80000100u);
    CHECK(gcall("DeleteObject", 1, font) == 0u);         /* selected */
    CHECK(gcall("DeleteObject", 1, bmp) == 0u);
    CHECK(gcall("SelectObject", 2, dc2, bmp) == 0u);     /* one memDC only */
    CHECK(gcall("SelectObject", 2, screen, cbmp) == 0u); /* bitmaps: memDC */
    CHECK(gcall("DeleteObject", 1, 0x8000000Du) == 0u);  /* stock lives */
    CHECK(gcall("DeleteObject", 1, 0x41414141u) == 0u);

    /* restore the originals in the compatible DC, then delete */
    CHECK(gcall("SelectObject", 2, dc1, 0x8000000Du) == font);
    CHECK(gcall("SelectObject", 2, dc1, 0x80000100u) == bmp);
    CHECK(gcall("DeleteObject", 1, font) == 1u);
    CHECK(gcall("DeleteObject", 1, bmp) == 1u);
    CHECK(gcall("DeleteObject", 1, bmp) == 0u);          /* already gone */
    /* a bitmap left selected in a DC that is then deleted is released */
    CHECK(gcall("SelectObject", 2, dc2, cbmp) == 0x80000100u);
    CHECK(gcall("DeleteObject", 1, cbmp) == 0u);
    CHECK(gcall("DeleteDC", 1, dc2) == 1u);
    CHECK(gcall("DeleteObject", 1, cbmp) == 1u);
    CHECK(gcall("DeleteDC", 1, dc1) == 1u);
    CHECK(d2r_ReleaseDC(0, screen) == 1);
}

static void test_palette(void) {
    d2r_user32_reset();
    uint32_t dc = gcall("CreateCompatibleDC", 1, 0u);
    uint32_t lp = GS(0x700);
    w16(lp, 0x0300); w16(lp + 2, 3);
    for (uint32_t i = 0; i < 4 * 8; i++) w8(lp + 4 + i, 0x10u + i);
    uint32_t pal = gcall("CreatePalette", 1, lp);
    CHECK(pal != 0);
    w16(lp + 2, 0);
    CHECK(gcall("CreatePalette", 1, lp) == 0);          /* zero entries */
    w16(lp + 2, 257);
    CHECK(gcall("CreatePalette", 1, lp) == 0);
    w16(lp + 2, 3); w16(lp, 0x0200);
    CHECK(gcall("CreatePalette", 1, lp) == 0);          /* bad version */
    CHECK(gcall("CreatePalette", 1, 0u) == 0);
    CHECK(gcall("CreatePalette", 1, 0x30000000u) == 0); /* unmapped */

    /* count clamps to the 2 entries after index 1, BEFORE the guest read:
     * the 8 readable bytes end exactly at the mapped region's end. */
    for (uint32_t i = 0; i < 8; i++) w8(GEND - 8 + i, 0xA0u + i);
    CHECK(gcall("SetPaletteEntries", 4, pal, 1u, 5u, GEND - 8) == 2u);
    CHECK(gcall("SetPaletteEntries", 4, pal, 0u, 3u, GEND - 8) == 0u); /* needs 12 */
    CHECK(gcall("SetPaletteEntries", 4, pal, 3u, 1u, GEND - 8) == 0u); /* past end */
    CHECK(gcall("SetPaletteEntries", 4, pal, 0xFFFFFFFFu, 1u, GEND - 8) == 0u);
    CHECK(gcall("SetPaletteEntries", 4, pal, 0u, 0u, GEND - 8) == 0u);
    CHECK(gcall("SetPaletteEntries", 4, pal, 0u, 1u, 0u) == 0u);
    CHECK(gcall("SetPaletteEntries", 4, 0x31337u, 0u, 1u, GEND - 8) == 0u);

    CHECK(gcall("SelectPalette", 3, dc, pal, 0u) == 0x8000000Fu);   /* DEFAULT */
    CHECK(gcall("SelectPalette", 3, dc, pal, 1u) == pal);
    CHECK(gcall("RealizePalette", 1, dc) == 0u);        /* no system palette */
    CHECK(gcall("SelectObject", 2, dc, pal) == 0u);     /* needs SelectPalette */
    CHECK(gcall("DeleteObject", 1, pal) == 0u);         /* selected */
    CHECK(gcall("SelectPalette", 3, 0x999u, pal, 0u) == 0u);
    CHECK(gcall("SelectPalette", 3, dc, 0x999u, 0u) == 0u);
    CHECK(gcall("SelectPalette", 3, dc, 0x8000000Fu, 0u) == pal);
    CHECK(gcall("DeleteObject", 1, pal) == 1u);
    CHECK(gcall("DeleteObject", 1, pal) == 0u);
    CHECK(gcall("DeleteDC", 1, dc) == 1u);
}

static void test_char_widths(void) {
    d2r_user32_reset();
    uint32_t dc = gcall("CreateCompatibleDC", 1, 0u);
    uint32_t buf = GS(0x900);
    for (uint32_t i = 0; i < 16; i++) w32(buf + 4 * i, 0xDEADBEEFu);
    CHECK(gcall("GetCharWidthA", 4, dc, 'A', 'E', buf) == 1u);
    for (uint32_t i = 0; i < 5; i++) {
        CHECK(m32(buf + 4 * i) == 8u);   /* full 32-bit INT, not a WORD */
        CHECK(d2r_load8(g_mem, buf + 4 * i + 1, 0) == 0 &&
              d2r_load8(g_mem, buf + 4 * i + 2, 0) == 0 &&
              d2r_load8(g_mem, buf + 4 * i + 3, 0) == 0);
    }
    CHECK(m32(buf + 20) == 0xDEADBEEFu);                         /* no overrun */
    CHECK(gcall("GetCharWidthA", 4, dc, 'E', 'A', buf) == 0u);   /* first>last */
    CHECK(gcall("GetCharWidthA", 4, 0x55u, 'A', 'B', buf) == 0u);
    CHECK(gcall("GetCharWidthA", 4, dc, 'A', 'B', 0u) == 0u);
    CHECK(gcall("GetCharWidthA", 4, dc, 0u, 4096u, buf) == 0u);  /* too many */
    /* buffer whose last element would cross the mapping end */
    CHECK(gcall("GetCharWidthA", 4, dc, 0u, 3u, GEND - 12) == 0u);
    CHECK(gcall("GetCharWidthA", 4, dc, 0u, 2u, GEND - 12) == 1u);
    CHECK(m32(GEND - 4) == 8u);
    CHECK(gcall("DeleteDC", 1, dc) == 1u);
}

static void test_dib_8bpp_and_present(void) {
    d2r_user32_reset();
    uint32_t screen = d2r_GetDC(0);
    uint32_t bmi = GS(0x100), out = GS(0x600);
    /* 5x3 top-down 8bpp, 4 palette entries (B,G,R,0) */
    bmih(bmi, 5, -3, 8, 0, 4);
    static const uint8_t qd[16] = {0,0,0,0, 0x10,0x20,0x30,0, 0x11,0x22,0x33,0,
                                   0xFF,0x80,0x00,0};
    for (uint32_t i = 0; i < 16; i++) w8(bmi + 40 + i, qd[i]);
    w32(out, 0x55555555u);
    uint32_t dib = gcall("CreateDIBSection", 6, screen, bmi, 0u, out, 0u, 0u);
    CHECK(dib != 0);
    uint32_t bits = m32(out);
    CHECK(bits >= 0x7C000000u && bits + 24 <= 0x7D000000u);
    for (uint32_t i = 0; i < 24; i++) CHECK(d2r_load8(g_mem, bits + i, 0) == 0);
    for (uint32_t r = 0; r < 3; r++)
        for (uint32_t c = 0; c < 5; c++) w8(bits + r * 8 + c, (r * 5 + c) % 4);

    uint32_t mdc = gcall("CreateCompatibleDC", 1, screen);
    CHECK(gcall("SelectObject", 2, mdc, dib) == 0x80000100u);

    /* partial table update, then the clamp: 10 requested at index 250, only
     * 6 remain; the 24 readable bytes end at the mapped region's end. */
    uint32_t pt = GS(0x2000);
    static const uint8_t newq[8] = {0x01,0x02,0x03,0, 0xAA,0xBB,0xCC,0};
    for (uint32_t i = 0; i < 8; i++) w8(pt + i, newq[i]);
    uint32_t v0 = d2r_gdi_last_present()->palette_version;
    CHECK(gcall("SetDIBColorTable", 4, mdc, 1u, 2u, pt) == 2u);
    const d2r_gdi_present_info *pi = d2r_gdi_last_present();
    CHECK(pi->dib == dib && pi->bits_addr == bits);
    CHECK(pi->width == 5 && pi->height == 3 && pi->stride == 8);
    CHECK(pi->top_down == 1);
    CHECK(pi->palette_version == v0 + 1);
    CHECK(pi->palette && memcmp(pi->palette + 4, newq, 8) == 0);
    CHECK(pi->palette[0] == 0 && pi->palette[12] == 0xFF && pi->palette[13] == 0x80);

    for (uint32_t i = 0; i < 24; i++) w8(GEND - 24 + i, 0x40u + i);
    CHECK(gcall("SetDIBColorTable", 4, mdc, 250u, 10u, GEND - 24) == 6u);
    pi = d2r_gdi_last_present();
    CHECK(pi->palette_version == v0 + 2);
    CHECK(pi->palette[250 * 4] == 0x40 && pi->palette[255 * 4 + 3] == 0x40 + 23);
    CHECK(gcall("SetDIBColorTable", 4, mdc, 256u, 1u, pt) == 0u);
    CHECK(gcall("SetDIBColorTable", 4, mdc, 300u, 1u, pt) == 0u);
    CHECK(gcall("SetDIBColorTable", 4, mdc, 0u, 0u, pt) == 0u);
    CHECK(gcall("SetDIBColorTable", 4, mdc, 0u, 4u, 0u) == 0u);
    CHECK(gcall("SetDIBColorTable", 4, mdc, 0u, 4u, 0x30000000u) == 0u);
    CHECK(gcall("SetDIBColorTable", 4, 0x1234u, 0u, 1u, pt) == 0u);
    CHECK(d2r_gdi_last_present()->palette_version == v0 + 2);
    /* a DC with only the stock bitmap has no table */
    uint32_t plain = gcall("CreateCompatibleDC", 1, screen);
    CHECK(gcall("SetDIBColorTable", 4, plain, 0u, 1u, pt) == 0u);
    /* an oversized request clamps to all 256 entries */
    CHECK(gcall("SetDIBColorTable", 4, mdc, 0u, 0xFFFFFFFFu, GS(0x2000)) == 256u);

    /* restore the 4-entry table we reason about below */
    for (uint32_t i = 0; i < 16; i++) w8(GS(0x2400) + i, qd[i]);
    static const uint8_t p1[4] = {0x01, 0x02, 0x03, 0};
    static const uint8_t p2[4] = {0xAA, 0xBB, 0xCC, 0};
    for (uint32_t i = 0; i < 4; i++) { w8(GS(0x2404) + i, p1[i]); w8(GS(0x2408) + i, p2[i]); }
    CHECK(gcall("SetDIBColorTable", 4, mdc, 0u, 4u, GS(0x2400)) == 4u);
    const uint32_t PAL[4] = {0x000000u, 0x030201u, 0xCCBBAAu, 0x0080FFu}; /* 0x00RRGGBB */

    /* --- StretchBlt 8bpp top-down -> 32bpp bottom-up, 1:1 with offsets --- */
    uint32_t bmi2 = GS(0x300), out2 = GS(0x680);
    bmih(bmi2, 4, 2, 32, 0, 0);
    uint32_t dst = gcall("CreateDIBSection", 6, screen, bmi2, 0u, out2, 0u, 0u);
    CHECK(dst != 0);
    uint32_t dbits = m32(out2);
    uint32_t ddc = gcall("CreateCompatibleDC", 1, screen);
    CHECK(gcall("SelectObject", 2, ddc, dst) == 0x80000100u);
    CHECK(gcall("StretchBlt", 11, ddc, 1u, 0u, 2u, 2u, mdc, 2u, 1u, 2u, 2u,
                SRCCOPY) == 1u);
    /* src(r,c) index = (5r+c)%4: (1,2)=3 (1,3)=0 (2,2)=0 (2,3)=1. Dest
     * logical rows are bottom-up: row 0 is the LAST storage row. */
    CHECK(m32(dbits + 1 * 16 + 1 * 4) == PAL[3]);
    CHECK(m32(dbits + 1 * 16 + 2 * 4) == PAL[0]);
    CHECK(m32(dbits + 0 * 16 + 1 * 4) == PAL[0]);
    CHECK(m32(dbits + 0 * 16 + 2 * 4) == PAL[1]);
    CHECK(m32(dbits + 1 * 16 + 0) == 0 && m32(dbits + 1 * 16 + 12) == 0);
    CHECK(m32(dbits + 0 * 16 + 0) == 0 && m32(dbits + 0 * 16 + 12) == 0);

    /* --- scaled + clipped blit into a 4x4 top-down 32bpp DIB --- */
    uint32_t bmi3 = GS(0x380), out3 = GS(0x6C0);
    bmih(bmi3, 4, -4, 32, 0, 0);
    uint32_t dst2 = gcall("CreateDIBSection", 6, screen, bmi3, 0u, out3, 0u, 0u);
    uint32_t d2bits = m32(out3);
    uint32_t d2dc = gcall("CreateCompatibleDC", 1, screen);
    CHECK(dst2 && gcall("SelectObject", 2, d2dc, dst2) == 0x80000100u);
    CHECK(gcall("StretchBlt", 11, d2dc, (uint32_t)-2, 1u, 8u, 4u, mdc, 0u, 0u,
                4u, 2u, SRCCOPY) == 1u);
    /* x clipped to dest 0..3 <- src cols 1,1,2,2; y 1..3 <- src rows 0,0,1 */
    const uint32_t row0[4] = {PAL[1], PAL[1], PAL[2], PAL[2]}; /* src row 0 c1,c2 */
    const uint32_t row1[4] = {PAL[2], PAL[2], PAL[3], PAL[3]}; /* src row 1 c1,c2 */
    for (uint32_t x = 0; x < 4; x++) {
        CHECK(m32(d2bits + 0 * 16 + x * 4) == 0);
        CHECK(m32(d2bits + 1 * 16 + x * 4) == row0[x]);
        CHECK(m32(d2bits + 2 * 16 + x * 4) == row0[x]);
        CHECK(m32(d2bits + 3 * 16 + x * 4) == row1[x]);
    }

    /* --- present facts from a screen-DC blit of the 8bpp top-down DIB --- */
    uint32_t seq = d2r_gdi_last_present()->present_seq;
    uint32_t cnt = d2r_gdi_last_present()->present_count;
    CHECK(gcall("StretchBlt", 11, screen, 0u, 0u, 5u, 3u, mdc, 0u, 0u, 5u, 3u,
                SRCCOPY) == 1u);
    pi = d2r_gdi_last_present();
    CHECK(pi->present_seq == seq + 1 && pi->present_count == cnt + 1);
    CHECK(pi->dib == dib && pi->stride == 8 && pi->top_down == 1);
    CHECK(pi->width == 5 && pi->height == 3 && pi->bits_addr == bits);
    CHECK(pi->palette[4] == 0x01 && pi->palette[8] == 0xAA);
    /* A 32bpp screen blit leaves the last palette present intact. */
    CHECK(gcall("StretchBlt", 11, screen, 0u, 0u, 4u, 2u, ddc, 0u, 0u, 4u, 2u,
                SRCCOPY) == 1u);
    pi = d2r_gdi_last_present();
    CHECK(pi->present_seq == seq + 1 && pi->present_count == cnt + 1);
    CHECK(pi->dib == dib && pi->bpp == 8 && pi->stride == 8 && pi->top_down == 1);
    CHECK(pi->width == 5 && pi->height == 3 && pi->bits_addr == bits);

    /* unsupported / invalid blits report FALSE and publish nothing */
    cnt = d2r_gdi_last_present()->present_count;
    CHECK(gcall("StretchBlt", 11, screen, 0u, 0u, 4u, 2u, ddc, 0u, 0u, 4u, 2u,
                0x00EE0086u) == 0u);                          /* SRCPAINT */
    CHECK(gcall("StretchBlt", 11, screen, 0u, 0u, 0u, 2u, ddc, 0u, 0u, 4u, 2u,
                SRCCOPY) == 0u);
    CHECK(gcall("StretchBlt", 11, screen, 0u, 0u, (uint32_t)-4, 2u, ddc, 0u,
                0u, 4u, 2u, SRCCOPY) == 0u);                  /* mirrored */
    CHECK(gcall("StretchBlt", 11, 0x4444u, 0u, 0u, 4u, 2u, ddc, 0u, 0u, 4u,
                2u, SRCCOPY) == 0u);
    CHECK(d2r_gdi_last_present()->present_count == cnt);

    /* cleanup: selected DIBs cannot go until restored */
    CHECK(gcall("DeleteObject", 1, dib) == 0u);
    CHECK(gcall("SelectObject", 2, mdc, 0x80000100u) == dib);
    CHECK(gcall("DeleteObject", 1, dib) == 1u);
    CHECK(d2r_gdi_last_present()->dib == 0);   /* the presented DIB is gone */
    CHECK(gcall("DeleteDC", 1, mdc) == 1u);
    CHECK(gcall("DeleteDC", 1, ddc) == 1u);
    CHECK(gcall("DeleteObject", 1, dst) == 1u);
    CHECK(d2r_gdi_last_present()->dib == 0);             /* bits are gone */
    CHECK(gcall("DeleteDC", 1, d2dc) == 1u);
    CHECK(gcall("DeleteDC", 1, plain) == 1u);
    CHECK(d2r_ReleaseDC(0, screen) == 1);
}

static void test_dib_strides_and_failures(void) {
    d2r_user32_reset();
    uint32_t screen = d2r_GetDC(0);
    uint32_t bmi = GS(0x100), out = GS(0x600);
    uint32_t sdc = gcall("CreateCompatibleDC", 1, screen);
    struct { int32_t w, h; uint32_t bpp, stride; } ok[] = {
        {5, 2, 24, 16}, {3, 2, 16, 8}, {5, -2, 8, 8}, {1, 1, 32, 4},
        {33, 1, 8, 36}};
    for (uint32_t i = 0; i < sizeof ok / sizeof ok[0]; i++) {
        bmih(bmi, ok[i].w, ok[i].h, ok[i].bpp, 0, 0);
        w32(out, 0);
        uint32_t d = gcall("CreateDIBSection", 6, screen, bmi, 0u, out, 0u, 0u);
        CHECK(d != 0 && m32(out) != 0);
        CHECK(gcall("SelectObject", 2, sdc, d) == 0x80000100u);
        uint32_t seq = d2r_gdi_last_present()->present_seq;
        CHECK(gcall("StretchBlt", 11, screen, 0u, 0u, 1u, 1u, sdc, 0u, 0u, 1u,
                    1u, SRCCOPY) == 1u);
        const d2r_gdi_present_info *pi = d2r_gdi_last_present();
        if (ok[i].bpp == 8) {
            CHECK(pi->present_seq == seq + 1 && pi->stride == ok[i].stride);
            CHECK(pi->top_down == (ok[i].h < 0) && pi->width == ok[i].w);
            CHECK(pi->height == (ok[i].h < 0 ? -ok[i].h : ok[i].h));
        } else {
            CHECK(pi->present_seq == seq);
        }
        CHECK(gcall("SelectObject", 2, sdc, 0x80000100u) == d);
        CHECK(gcall("DeleteObject", 1, d) == 1u);
    }

    /* every failure returns 0 and clears a writable ppvBits */
    struct { int32_t w, h; uint32_t bpp, comp, clr, size, planes, usage, sec; }
    bad[] = {
        {5, 2, 8, 0, 257, 40, 1, 0, 0},          /* 8bpp table too big */
        {5, 2, 8, 0, 0, 12, 1, 0, 0},            /* BITMAPCOREHEADER   */
        {5, 2, 8, 0, 0, 40, 2, 0, 0},            /* two planes         */
        {5, 2, 32, 3, 0, 40, 1, 0, 0},           /* BI_BITFIELDS       */
        {0, 2, 8, 0, 0, 40, 1, 0, 0},            /* zero width         */
        {-5, 2, 8, 0, 0, 40, 1, 0, 0},           /* negative width     */
        {5, 0, 8, 0, 0, 40, 1, 0, 0},            /* zero height        */
        {5, INT32_MIN, 8, 0, 0, 40, 1, 0, 0},
        {5, 2, 4, 0, 0, 40, 1, 0, 0},            /* 4bpp unsupported   */
        {0x7FFFFFFF, 0x7FFFFFFF, 32, 0, 0, 40, 1, 0, 0}, /* size overflow */
        {5, 2, 24, 0, 0, 40, 1, 1, 0},           /* DIB_PAL_COLORS     */
        {5, 2, 24, 0, 0, 40, 1, 0, 0x99},        /* file mapping       */
    };
    for (uint32_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        bmih(bmi, bad[i].w, bad[i].h, bad[i].bpp, bad[i].comp, bad[i].clr);
        w32(bmi, bad[i].size);
        w16(bmi + 12, bad[i].planes);
        w32(out, 0x55555555u);
        uint32_t sec = bad[i].sec;
        CHECK(gcall("CreateDIBSection", 6, screen, bmi, bad[i].usage, out, sec,
                    0u) == 0u);
        CHECK(m32(out) == 0);
    }
    bmih(bmi, 5, 2, 24, 0, 0);
    w32(out, 0x55555555u);
    CHECK(gcall("CreateDIBSection", 6, screen, bmi, 0u, out, 0u, 4u) == 0u);
    CHECK(m32(out) == 0);                                /* section offset */
    CHECK(gcall("CreateDIBSection", 6, screen, 0u, 0u, out, 0u, 0u) == 0u);
    CHECK(gcall("CreateDIBSection", 6, screen, bmi, 0u, 0u, 0u, 0u) == 0u);
    CHECK(gcall("CreateDIBSection", 6, screen, bmi, 0u, 0x30000000u, 0u, 0u) == 0u);
    CHECK(gcall("CreateDIBSection", 6, screen, 0x30000000u, 0u, out, 0u, 0u) == 0u);
    /* header at the very end of the mapping; 8bpp needs 256 quads after it */
    uint32_t tail = GEND - 100;
    bmih(tail, 4, 4, 8, 0, 0);
    w32(out, 0x55555555u);
    CHECK(gcall("CreateDIBSection", 6, screen, tail, 0u, out, 0u, 0u) == 0u);
    CHECK(m32(out) == 0);
    CHECK(gcall("DeleteDC", 1, sdc) == 1u);
    CHECK(d2r_ReleaseDC(0, screen) == 1);
}

/* ---- registration + driver ------------------------------------------------ */
static int ntraps_before_run;
static d2r_import_contract contracts[NWANT];

static void test_adapter_table(void) {
    CHECK(d2r_gdi32_adapter_count() == NWANT);
    CHECK(d2r_gdi32_adapter_at(NWANT) == NULL);
    for (uint32_t i = 0; i < NWANT; i++) {
        const d2r_gdi32_adapter_info *a = d2r_gdi32_adapter_at(i);
        int found = 0;
        CHECK(a && strcmp(a->dll, "GDI32.dll") == 0);
        for (uint32_t j = 0; a && j < NWANT; j++)
            if (strcmp(WANT[j].name, a->name) == 0) {
                found++;
                CHECK(4 * a->nargs == WANT[j].stack_bytes);
            }
        CHECK(found == 1);
    }
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--dump") == 0) {
        for (uint32_t i = 0; i < d2r_gdi32_adapter_count(); i++)
            printf("%s %u\n", d2r_gdi32_adapter_at(i)->name,
                   4u * d2r_gdi32_adapter_at(i)->nargs);
        return 0;
    }
    d2r_cpu_set_trap(count_cpu_trap, NULL);
    test_adapter_table();

    /* registering before the dispatcher has an arena must refuse */
    d2r_shim_reset();
    CHECK(d2r_dispatch_memory() == NULL);
    CHECK(d2r_register_gdi32() == -1);

    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve();
    CHECK(g_mem != NULL);
    if (!g_mem) return 1;
    d2r_mem_set_trap(g_mem, count_mem_trap, NULL);
    CHECK(d2r_mem_map(g_mem, GUEST_BASE, GUEST_SPAN,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    d2r_pe_image *img = NULL;
    build_pe();
    int lrc = d2r_pe_load(g_mem, pe, sizeof pe, 0, &img);
    if (lrc != 0) fprintf(stderr, "pe load: %s\n", d2r_pe_last_error());
    CHECK(lrc == 0 && img);
    if (!img) return 1;
    CHECK(d2r_pe_thunk_count(img) == NWANT);

    d2r_dispatch_init(g_mem, targets, 1);
    CHECK(d2r_dispatch_memory() == g_mem);
    CHECK(d2r_dispatch_add_image(img) == 0);
    {
        char buf[200];
        d2r_dispatch_describe(d2r_load32(g_mem, IAT_VA, 0), buf, sizeof buf);
        CHECK(strstr(buf, "GDI32.dll!CreateBitmap [NO SHIM]") != NULL);
    }
    CHECK(d2r_register_gdi32() == 0);
    CHECK(d2r_register_gdi32() == 0);                    /* idempotent */
    for (uint32_t i = 0; i < NWANT; i++) {
        char buf[200];
        d2r_dispatch_describe(d2r_load32(g_mem, IAT_VA + 4 * i, 0), buf,
                              sizeof buf);
        CHECK(strstr(buf, WANT[i].name) && strstr(buf, "[shim]"));
        contracts[i] = (d2r_import_contract){"gdi32.dll", WANT[i].name, 0,
                                             D2R_CONTRACT_STDCALL,
                                             (int16_t)WANT[i].stack_bytes};
    }
    d2r_dispatch_set_contracts(contracts, NWANT);

    CHECK(d2r_thread_setup_main(&g_cpu, g_mem) == 0);
    d2r_mem_set_trap(g_mem, count_mem_trap, NULL); /* thread setup keeps it */
    ntraps_before_run = (int)(cpu_traps + mem_traps);
    uint64_t sc0 = d2r_dispatch_get_stats().shim_calls;

    test_dc_state_and_stock();
    test_compatible_dc_restore();
    test_palette();
    test_char_widths();
    test_dib_8bpp_and_present();
    test_dib_strides_and_failures();

    for (uint32_t i = 0; i < NWANT; i++) {
        if (!called[i]) fprintf(stderr, "never called: %s\n", WANT[i].name);
        CHECK(called[i]);
    }
    d2r_dispatch_stats st = d2r_dispatch_get_stats();
    CHECK(st.shim_calls - sc0 == g_calls);
    CHECK(st.unresolved == 0);
    CHECK((int)(cpu_traps + mem_traps) == ntraps_before_run);
    CHECK(cpu_traps == 0 && mem_traps == 0);
    CHECK(d2r_reg_get(&g_cpu, D2R_REG_ESP, 4) == D2R_MAIN_ESP);

    d2r_dispatch_set_contracts(NULL, 0);
    d2r_shim_reset();
    d2r_user32_reset();
    d2r_user32_set_memory(NULL);
    d2r_pe_destroy(img);
    d2r_mem_destroy(g_mem);

    if (failures == 0) {
        printf("gdi32_adapter_test: all checks passed (%llu guest GDI32 calls, "
               "%u/%u imports)\n", (unsigned long long)g_calls, NWANT, NWANT);
        return 0;
    }
    printf("gdi32_adapter_test: %d FAILURES\n", failures);
    return 1;
}
