/* gdi32_adapters.c — x86 __stdcall adapters from dispatcher shim calls to the
 * headless GDI model in user32shim.c. See d2r/gdi32_adapters.h.
 *
 * Each adapter reads exactly the dwords its catalogue contract declares
 * (stack_bytes / 4), reinterprets signed parameters through int32_t, and
 * passes pointer parameters through as 32-bit guest addresses together with
 * the calling context's arena. Nothing here casts a guest address to a host
 * pointer; the raw functions do their own guarded access. */
#include "d2r/gdi32_adapters.h"

#include <stddef.h>

#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/user32shim.h"

#define GDI_DLL "GDI32.dll"

static uint32_t a_CreateBitmap(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_CreateBitmap((int32_t)a[0], (int32_t)a[1], a[2], a[3], a[4]);
}

static uint32_t a_CreateCompatibleBitmap(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_CreateCompatibleBitmap(a[0], (int32_t)a[1], (int32_t)a[2]);
}

static uint32_t a_CreateCompatibleDC(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_CreateCompatibleDC(a[0]);
}

static uint32_t a_CreateDCA(d2r_cpu *c, const uint32_t *a) {
    return d2r_CreateDCA(c->mem, a[0], a[1], a[2], a[3]);
}

static uint32_t a_CreateDIBSection(d2r_cpu *c, const uint32_t *a) {
    /* hdc, pbmi, usage, ppvBits, hSection, offset */
    return d2r_CreateDIBSection(c->mem, a[0], a[1], a[2], a[3], a[4], a[5]);
}

static uint32_t a_CreateFontA(d2r_cpu *c, const uint32_t *a) {
    return d2r_CreateFontA(c->mem, (int32_t)a[0], (int32_t)a[1],
                           (int32_t)a[2], (int32_t)a[3], (int32_t)a[4],
                           a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12],
                           a[13]);
}

static uint32_t a_CreatePalette(d2r_cpu *c, const uint32_t *a) {
    return d2r_CreatePalette(c->mem, a[0]);
}

static uint32_t a_DeleteDC(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_DeleteDC(a[0]);
}

static uint32_t a_DeleteObject(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_DeleteObject(a[0]);
}

static uint32_t a_GdiFlush(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a;
    return (uint32_t)d2r_GdiFlush();
}

static uint32_t a_GdiSetBatchLimit(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_GdiSetBatchLimit(a[0]);
}

static uint32_t a_GetCharWidthA(d2r_cpu *c, const uint32_t *a) {
    /* hdc, iFirst, iLast, lpBuffer (LPINT: 32-bit INT elements) */
    return (uint32_t)d2r_GetCharWidthA(c->mem, a[0], a[1], a[2], a[3]);
}

static uint32_t a_GetPixel(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_GetPixel(a[0], (int32_t)a[1], (int32_t)a[2]);
}

static uint32_t a_GetStockObject(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_GetStockObject((int32_t)a[0]);
}

static uint32_t a_RealizePalette(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_RealizePalette(a[0]);
}

static uint32_t a_SelectObject(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_SelectObject(a[0], a[1]);
}

static uint32_t a_SelectPalette(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_SelectPalette(a[0], a[1], a[2] != 0);
}

static uint32_t a_SetBkColor(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_SetBkColor(a[0], a[1]);
}

static uint32_t a_SetBkMode(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return (uint32_t)d2r_SetBkMode(a[0], (int)(int32_t)a[1]);
}

static uint32_t a_SetDIBColorTable(d2r_cpu *c, const uint32_t *a) {
    /* hdc, iStart, cEntries, prgbq */
    return d2r_SetDIBColorTable(c->mem, a[0], a[1], a[2], a[3]);
}

static uint32_t a_SetPaletteEntries(d2r_cpu *c, const uint32_t *a) {
    /* hpal, iStart, cEntries, pPalEntries */
    return d2r_SetPaletteEntries(c->mem, a[0], a[1], a[2], a[3]);
}

static uint32_t a_SetTextColor(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    return d2r_SetTextColor(a[0], a[1]);
}

static uint32_t a_StretchBlt(d2r_cpu *c, const uint32_t *a) {
    (void)c;
    /* hdcDest, xDest, yDest, wDest, hDest, hdcSrc, xSrc, ySrc, wSrc, hSrc,
     * rop */
    return (uint32_t)d2r_StretchBlt(a[0], (int32_t)a[1], (int32_t)a[2],
                                    (int32_t)a[3], (int32_t)a[4], a[5],
                                    (int32_t)a[6], (int32_t)a[7],
                                    (int32_t)a[8], (int32_t)a[9], a[10]);
}

typedef struct gdi_entry {
    d2r_gdi32_adapter_info info;
    d2r_shim_fn            fn;
} gdi_entry;

/* nargs = stack_bytes / 4 from metadata/win32-import-contracts.json. */
static const gdi_entry g_gdi[] = {
    {{GDI_DLL, "CreateBitmap",           5},  a_CreateBitmap},
    {{GDI_DLL, "CreateCompatibleBitmap", 3},  a_CreateCompatibleBitmap},
    {{GDI_DLL, "CreateCompatibleDC",     1},  a_CreateCompatibleDC},
    {{GDI_DLL, "CreateDCA",              4},  a_CreateDCA},
    {{GDI_DLL, "CreateDIBSection",       6},  a_CreateDIBSection},
    {{GDI_DLL, "CreateFontA",            14}, a_CreateFontA},
    {{GDI_DLL, "CreatePalette",          1},  a_CreatePalette},
    {{GDI_DLL, "DeleteDC",               1},  a_DeleteDC},
    {{GDI_DLL, "DeleteObject",           1},  a_DeleteObject},
    {{GDI_DLL, "GdiFlush",               0},  a_GdiFlush},
    {{GDI_DLL, "GdiSetBatchLimit",       1},  a_GdiSetBatchLimit},
    {{GDI_DLL, "GetCharWidthA",          4},  a_GetCharWidthA},
    {{GDI_DLL, "GetPixel",               3},  a_GetPixel},
    {{GDI_DLL, "GetStockObject",         1},  a_GetStockObject},
    {{GDI_DLL, "RealizePalette",         1},  a_RealizePalette},
    {{GDI_DLL, "SelectObject",           2},  a_SelectObject},
    {{GDI_DLL, "SelectPalette",          3},  a_SelectPalette},
    {{GDI_DLL, "SetBkColor",             2},  a_SetBkColor},
    {{GDI_DLL, "SetBkMode",              2},  a_SetBkMode},
    {{GDI_DLL, "SetDIBColorTable",       4},  a_SetDIBColorTable},
    {{GDI_DLL, "SetPaletteEntries",      4},  a_SetPaletteEntries},
    {{GDI_DLL, "SetTextColor",           2},  a_SetTextColor},
    {{GDI_DLL, "StretchBlt",             11}, a_StretchBlt},
};

#define GDI_COUNT ((uint32_t)(sizeof g_gdi / sizeof g_gdi[0]))

uint32_t d2r_gdi32_adapter_count(void) { return GDI_COUNT; }

const d2r_gdi32_adapter_info *d2r_gdi32_adapter_at(uint32_t i) {
    return i < GDI_COUNT ? &g_gdi[i].info : NULL;
}

int d2r_register_gdi32(void) {
    d2r_memory *mem = d2r_dispatch_memory();
    if (!mem) return -1;
    d2r_user32_set_memory(mem);
    for (uint32_t i = 0; i < GDI_COUNT; i++) {
        if (d2r_register_shim_ex(g_gdi[i].info.dll, g_gdi[i].info.name,
                                 g_gdi[i].fn, g_gdi[i].info.nargs,
                                 D2R_CONV_STDCALL, "gdi32",
                                 "x86 stdcall argument decode onto the "
                                 "user32shim GDI model; StretchBlt doubles "
                                 "as the frame-capture present",
                                 D2R_SHIM_FULL) != 0)
            return -1;
    }
    return 0;
}
