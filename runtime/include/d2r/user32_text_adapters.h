/* d2r/user32_text_adapters.h — USER32/GDI32-shaped TEXT adapters over the
 * landed text stack (tbl -> font_tbl -> font_raster -> raster).
 *
 * Census facts this module is scoped to (tools/import_census.py, both the
 * 1.14b and 1.14d Game.exe import tables, checked 2026-10-08):
 *   * USER32 is 61/61 bound (1.14b: 62/62), GDI32 23/23 — but NEITHER
 *     image imports TextOutA / ExtTextOutA / GetTextExtentPoint32A. The
 *     only text-output import with a body is DrawTextA (user32.dll,
 *     catalogue-verified stdcall 20 bytes), currently a no-render body in
 *     user32shim.c that counts '\n'-separated lines and returns lines*16
 *     with the guest rect untouched.
 *   * Everything D2 actually renders goes through D2Win's own fonts — the
 *     landed font_tbl/font_raster/raster stack — not through GDI text.
 *
 * This module therefore provides, as NEW files with zero edits to
 * actively-owned production code:
 *   1. A native core: TextOutA-class draw + GetTextExtentPoint32-class
 *      measure + TBL-key-addressed draw, rendering guest/authored byte
 *      strings through d2r_font_raster onto a palette-indexed
 *      d2r_surface, with DrawTextA-style rect clip boxes.
 *   2. Guest-shaped Win32 bodies (d2r_memory arena + 32-bit linear
 *      addresses, user32shim.c conventions) for TextOutA, ExtTextOutA,
 *      GetTextExtentPoint32A and DrawTextA.
 *   3. An OPT-IN registrar (d2r_register_user32_text) in the house
 *      d2r_register_shim row shape. Because d2r_register_shim is
 *      last-wins per (dll, name), calling it AFTER d2r_register_user32()
 *      replaces the DrawTextA stub with the real body while TextOutA-class
 *      rows sit ready for any future image that imports them (the
 *      dispatcher traps on uncatalogued imports, so registering them never
 *      silently guesses an ABI — same argument as user32_adapters.h
 *      extras). PRODUCTION WIRING IS A PROPOSAL: user32_adapters.c /
 *      user32shim.c are read-only for this lane.
 *
 * Honesty contract (documented deviations, no silent guesses):
 *   * Win32-shaped names render RAW guest bytes (the Win32 semantics of
 *     TextOutA/DrawTextA: lpString IS the text). Key-addressed drawing —
 *     the D2Lang shape where the guest names a string-TBL record — is the
 *     separate d2r_user32_text_out_key/extent_key pair and requires a
 *     string TBL attached to the context.
 *   * Monochrome/8-bit indexed blit at guest surface resolution, kerning-
 *     free, glyphs top-aligned whole-frame (the font_raster contract).
 *     No unicode (bytes are widened unsigned: the stock Latin identity),
 *     no word wrap, no tab expansion, no '&' prefix stripping (DrawTextA
 *     behaves as if DT_NOPREFIX were always set), no ETO_OPAQUE fill and
 *     lpDx advances are ignored. Each of these is a documented PROPOSAL.
 *   * DrawTextA on an HDC WITHOUT an attached context delegates to
 *     d2r_DrawTextA — the exact current stub behavior — so wiring the
 *     registrar can never change a text-less boot path. Every other
 *     function fails Win32-style (0) without touching guest memory.
 *   * The context table is process-global and mutex-guarded; draws copy
 *     the context out under the lock and render without it. No allocation
 *     anywhere: every buffer (surface, scratch, font, sheet, table) is
 *     borrowed from the attacher. Deterministic and reentrant.
 *
 * Test coverage: tests/glm_wave2/user32_text_adapters_test.c (authored
 * fixtures only; hand-derived pixel expectations). See
 * docs/fleet/USER32_TEXT.md for the census acceptance view.
 */
#ifndef D2R_USER32_TEXT_ADAPTERS_H
#define D2R_USER32_TEXT_ADAPTERS_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/dc6.h"
#include "d2r/dispatch.h"
#include "d2r/font_raster.h"
#include "d2r/font_tbl.h"
#include "d2r/raster.h"
#include "d2r/tbl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Real Win32 constants (D2R_ prefix) — only what the bodies consume.  */
/* ------------------------------------------------------------------ */

/* DrawTextA uFormat flags (winuser.h values). Honored: CALCRECT,
 * SINGLELINE, CENTER/RIGHT/VCENTER/BOTTOM (VCENTER/BOTTOM single-line
 * only), NOCLIP (clip box widens to the whole surface). Accepted but
 * without effect: NOPREFIX (prefixes are never stripped), the tab flags.
 * Unsupported, treated as absent: WORDBREAK (no wrap). */
#define D2R_DT_TOP              0x00000000u
#define D2R_DT_LEFT             0x00000000u
#define D2R_DT_CENTER           0x00000001u
#define D2R_DT_RIGHT            0x00000002u
#define D2R_DT_VCENTER          0x00000004u
#define D2R_DT_BOTTOM           0x00000008u
#define D2R_DT_WORDBREAK        0x00000010u
#define D2R_DT_SINGLELINE       0x00000020u
#define D2R_DT_EXPANDTABS       0x00000040u
#define D2R_DT_TABSTOP          0x00000080u
#define D2R_DT_NOCLIP           0x00000100u
#define D2R_DT_EXTERNALLEADING  0x00000200u
#define D2R_DT_CALCRECT         0x00000400u
#define D2R_DT_NOPREFIX         0x00000800u
#define D2R_DT_INTERNAL         0x00001000u

/* ExtTextOutA fuOptions (wingdi.h values). Honored: CLIPPED (lprc is the
 * clip box). OPAQUE/GRAYED are ignored — no background fill without a
 * resolved GDI BkColor; lpDx per-char advances are ignored (the font
 * advance contract is kerning-free). */
#define D2R_ETO_OPAQUE          0x0002u
#define D2R_ETO_CLIPPED         0x0004u

/* Module string cap (the wsprintfA house limit): the guest-shaped bodies
 * refuse longer strings with a documented Win32 failure instead of
 * rendering a truncated one. */
#define D2R_USER32_TEXT_MAX 1024u

/* Fixed context slots (no allocation, no growth). */
#define D2R_USER32_TEXT_MAX_DC 8u

/* ------------------------------------------------------------------ */
/* Errors (house sequential enum, OK = 0). Downstream font_raster /    */
/* raster failures collapse to ERR_RASTER — the stage, not the code,   */
/* is the contract here; font_raster_test.c owns the fine codes.       */
/* ------------------------------------------------------------------ */
typedef enum d2r_user32_text_err {
    D2R_USER32_TEXT_OK = 0,
    D2R_USER32_TEXT_ERR_ARG,        /* NULL/invalid arguments              */
    D2R_USER32_TEXT_ERR_SLOTS,      /* context table full                  */
    D2R_USER32_TEXT_ERR_NO_CONTEXT, /* hdc has no attached context         */
    D2R_USER32_TEXT_ERR_NO_FONT,    /* context lacks font or sheet         */
    D2R_USER32_TEXT_ERR_GUEST,      /* guest string/rect/size unmapped     */
    D2R_USER32_TEXT_ERR_TOO_LONG,   /* text exceeds D2R_USER32_TEXT_MAX    */
    D2R_USER32_TEXT_ERR_KEY,        /* string TBL missing or lookup missed */
    D2R_USER32_TEXT_ERR_RASTER,     /* font_raster/raster stage failed     */
} d2r_user32_text_err;

/* Error-code -> stable string ("ok", "bad argument", ...). */
const char *d2r_user32_text_errstr(int err);

/* ------------------------------------------------------------------ */
/* Text context: everything a draw needs, all borrowed, no ownership.  */
/* ------------------------------------------------------------------ */
typedef struct d2r_user32_text_ctx {
    const d2r_font_tbl *font;   /* REQUIRED glyph table                  */
    const d2r_dc6      *sheet;  /* REQUIRED paired glyph sheet           */
    const d2r_tbl      *strings;/* OPTIONAL string TBL for the _key pair */
    d2r_surface        *surface;/* REQUIRED destination (palette indices)*/
    size_t              surface_bytes; /* truthful allocation size        */
    uint8_t            *scratch;/* REQUIRED one-frame decode canvas      */
    size_t              scratch_len;   /* measure().scratch_bytes bound   */
    /* Render options (font_raster contract; NULL remap = identity).    */
    const uint8_t      *remap;
    uint8_t             transparent;       /* default 1                  */
    uint8_t             transparent_index; /* default 0 (DC6)            */
    uint8_t             miss_policy;       /* d2r_font_raster_miss value */
    /* DrawTextA line advance in pixels; 0 selects font->height.        */
    uint32_t            line_height;
} d2r_user32_text_ctx;

/* Fill ctx with the house defaults for the required handles: identity
 * colors, DC6 transparency honored, MISS_SKIP, line advance = the font
 * header height. Nothing is copied — the pointed-to objects must outlive
 * every draw made through contexts attached with this content. */
void d2r_user32_text_ctx_init(d2r_user32_text_ctx *ctx,
                              const d2r_font_tbl *font,
                              const d2r_dc6 *sheet,
                              d2r_surface *surface,
                              size_t surface_bytes,
                              uint8_t *scratch, size_t scratch_len);

/* ------------------------------------------------------------------ */
/* Context table (the HDC is whatever key the attacher uses — for the   */
/* guest path, the user32shim DC handle space 0x00020000 + 4n).         */
/* ------------------------------------------------------------------ */

/* Attach (copy of *ctx) under `hdc`, replacing any previous context.
 * D2R_USER32_TEXT_ERR_ARG when ctx is NULL or lacks font/sheet/surface/
 * scratch; ERR_SLOTS when all D2R_USER32_TEXT_MAX_DC are taken. */
int      d2r_user32_text_attach(uint32_t hdc, const d2r_user32_text_ctx *ctx);

/* Drop the context under `hdc` (0 = absent). */
int      d2r_user32_text_detach(uint32_t hdc);

/* Test/bring-up hygiene: drop every context. */
void     d2r_user32_text_reset(void);

/* Number of live contexts. */
uint32_t d2r_user32_text_attached(void);

/* ------------------------------------------------------------------ */
/* Native core (host pointers; the Win32-shaped layer is a thin        */
/* guest-memory wrapper over exactly these calls).                     */
/* ------------------------------------------------------------------ */

/* TextOutA-class: draw `count` bytes of `text` (count -1 = NUL-terminated,
 * 0 = nothing, a documented Win32-parity success) at (x, y), clipped by
 * the surface. metrics_out may be NULL; on success it receives the
 * font_raster numbers (width = advance sum, NOT the ink box). */
int d2r_user32_text_out(const d2r_user32_text_ctx *ctx,
                        int32_t x, int32_t y,
                        const char *text, int32_t count,
                        d2r_font_raster_metrics *metrics_out);

/* GetTextExtentPoint32-class: layout-only measure; the out params
 * receive the advance width and the max frame height (either may be
 * NULL). Errors leave them untouched. */
int d2r_user32_text_extent(const d2r_user32_text_ctx *ctx,
                           const char *text, int32_t count,
                           int32_t *cx, int32_t *cy);

/* Key-addressed draw: resolve `key` through ctx->strings
 * (d2r_tbl_lookup: hash key or "#N" record form) and render the value's
 * bytes. A NULL strings table or a missed key is ERR_KEY — no fallback
 * to raw-byte rendering (the key path never guesses). */
int d2r_user32_text_out_key(const d2r_user32_text_ctx *ctx,
                            int32_t x, int32_t y, const char *key,
                            d2r_font_raster_metrics *metrics_out);
int d2r_user32_text_extent_key(const d2r_user32_text_ctx *ctx,
                               const char *key, int32_t *cx, int32_t *cy);

/* Explicit table-set key consumer. Each member is optional. Named keys
 * search patch > expansion > base; the first hit wins even when empty or
 * too long to render. Missing names/NULL key/NULL set return ERR_KEY.
 * A leading '#' uses the existing strict #N policy on base ONLY (no ID
 * offsets or fallback to expansion/patch). Empty keys use normal lookup.
 * ctx->strings is ignored by these APIs; the legacy pair above is unchanged.
 *
 * The set, opened table handles and their backing bytes are borrowed and
 * must remain alive and immutable throughout each call. No pointer is
 * retained, copied into an attached context, or freed. Errors preserve
 * extent outputs; draw metrics are zeroed before lookup. No loader or
 * original-engine diagnostic missing-name fallback is provided. */
typedef struct d2r_user32_text_tables {
    const d2r_tbl *base;
    const d2r_tbl *expansion;
    const d2r_tbl *patch;
} d2r_user32_text_tables;

int d2r_user32_text_out_key_tables(const d2r_user32_text_ctx *ctx,
                                    const d2r_user32_text_tables *tables,
                                    int32_t x, int32_t y, const char *key,
                                    d2r_font_raster_metrics *metrics_out);
int d2r_user32_text_extent_key_tables(const d2r_user32_text_ctx *ctx,
                                       const d2r_user32_text_tables *tables,
                                       const char *key, int32_t *cx, int32_t *cy);

/* ------------------------------------------------------------------ */
/* Guest-shaped Win32 bodies (user32shim.c conventions: guest pointers */
/* are 32-bit linear addresses accessed only through d2r_load/store;   */
/* results are the Win32 return: 0/1 BOOL, height int, SIZE written    */
/* as two guest i32 dwords). Every failure returns before touching     */
/* pixels; guest memory is validated before any draw starts.           */
/* ------------------------------------------------------------------ */

/* BOOL TextOutA(hdc, x, y, lpsz, c): 5 stack dwords stdcall. */
int d2r_user32_text_textout_a(d2r_memory *mem, uint32_t hdc,
                              int32_t x, int32_t y,
                              uint32_t str, int32_t count);

/* BOOL GetTextExtentPoint32A(hdc, lpsz, c, LPSIZE out): 4 dwords. */
int d2r_user32_text_gettextextentpoint32_a(d2r_memory *mem, uint32_t hdc,
                                           uint32_t str, int32_t count,
                                           uint32_t size_out);

/* BOOL ExtTextOutA(hdc, x, y, options, lprc, lpsz, c, lpDx): 8 dwords;
 * lpDx ignored (kerning-free contract), ETO_CLIPPED honored. */
int d2r_user32_text_exttextout_a(d2r_memory *mem, uint32_t hdc,
                                 int32_t x, int32_t y, uint32_t options,
                                 uint32_t rect, uint32_t str,
                                 uint32_t count, uint32_t dx);

/* int DrawTextA(hdc, lpsz, c, lprc, format): 5 dwords; returns the text
 * height (lines * line advance) or 0 on failure. DT_CALCRECT writes
 * right = left + max advance and bottom = top + height into the guest
 * rect and draws nothing. An hdc WITHOUT a context delegates to
 * d2r_DrawTextA (the exact user32shim stub behavior, including its
 * NULL/zero/unmapped failure modes); WITH a context an empty string
 * still fails 0 for the same stub parity, and a zero count fails (the
 * stub treats n == 0 as failure — documented deviation from TextOutA,
 * whose cb == 0 is a successful no-draw). */
int d2r_user32_text_draw_text_a(d2r_memory *mem, uint32_t hdc,
                                uint32_t str, int32_t count,
                                uint32_t rect, uint32_t format);

/* ------------------------------------------------------------------ */
/* Opt-in registrar (USER32.dll rows, stdcall stack dwords). None of   */
/* these names is imported by the observed 1.14b/1.14d Game.exe images */
/* except DrawTextA (catalogue-verified: user32.dll, 20 bytes);        */
/* registering is therefore census-neutral for these guests and ready  */
/* for any image that does import them. Returns the number registered  */
/* or -1. Last-wins per name: call AFTER d2r_register_user32() to      */
/* activate the real DrawTextA body (PROPOSAL — see the module header).*/
/* ------------------------------------------------------------------ */
typedef struct d2r_user32_text_adapter {
    const char *name;   /* exact import name; DLL is "USER32.dll"      */
    d2r_shim_fn fn;
    uint8_t     nargs;  /* stdcall stack dwords                        */
    uint8_t     conv;   /* d2r_conv                                    */
} d2r_user32_text_adapter;

const d2r_user32_text_adapter *d2r_user32_text_adapter_table(uint32_t *count);
int d2r_register_user32_text(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_USER32_TEXT_ADAPTERS_H */
