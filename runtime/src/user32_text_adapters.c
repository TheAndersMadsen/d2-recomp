/* d2r/user32_text_adapters.c — USER32-shaped text adapters over the landed
 * text stack. See d2r/user32_text_adapters.h for the census scoping, the
 * honesty contract and the opt-in registration story; the short version:
 *
 *     guest bytes (d2r_load8)  or  TBL value (d2r_tbl_lookup)
 *       -> widen unsigned (stock Latin identity)
 *       -> d2r_font_raster_measure          (GetTextExtentPoint32-class)
 *       -> d2r_font_raster_text             (TextOutA-class blit)
 *            -> d2r_dc6 frames -> d2r_raster blit (clipped, transparent,
 *               optional remap) onto the caller's d2r_surface
 *
 * DrawTextA rect clip boxes and ETO_CLIPPED are implemented by drawing
 * through a clipped sub-surface VIEW of the attached surface (same pitch,
 * origin advanced into the allocation, truthful remaining-byte count) so
 * all clipping stays inside the tested raster contract. No allocation, no
 * globals beyond the context table (mutex-guarded, contexts copied out
 * under the lock and rendered lock-free), C11, deterministic.
 */
#define _POSIX_C_SOURCE 200809L
#include "d2r/user32_text_adapters.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define D2R_NO_WIN32_ALIASES
#include "d2r/user32shim.h"

/* ---- context table --------------------------------------------------------- */

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;

typedef struct slot {
    int                 used;
    uint32_t            hdc;
    d2r_user32_text_ctx ctx;
} slot;

static slot      g_dc[D2R_USER32_TEXT_MAX_DC];
static uint32_t  g_used;

void d2r_user32_text_ctx_init(d2r_user32_text_ctx *ctx,
                              const d2r_font_tbl *font,
                              const d2r_dc6 *sheet,
                              d2r_surface *surface,
                              size_t surface_bytes,
                              uint8_t *scratch, size_t scratch_len) {
    if (!ctx) return;
    memset(ctx, 0, sizeof *ctx);
    ctx->font = font;
    ctx->sheet = sheet;
    ctx->surface = surface;
    ctx->surface_bytes = surface_bytes;
    ctx->scratch = scratch;
    ctx->scratch_len = scratch_len;
    ctx->transparent = 1;
    ctx->transparent_index = 0;
    ctx->miss_policy = D2R_FONT_RASTER_MISS_SKIP;
    ctx->line_height = font ? font->height : 0;
}

static const slot *find_locked(uint32_t hdc) {
    for (uint32_t i = 0; i < D2R_USER32_TEXT_MAX_DC; i++)
        if (g_dc[i].used && g_dc[i].hdc == hdc) return &g_dc[i];
    return NULL;
}

int d2r_user32_text_attach(uint32_t hdc, const d2r_user32_text_ctx *ctx) {
    if (!ctx || !ctx->font || !ctx->sheet || !ctx->surface ||
        !ctx->scratch)
        return D2R_USER32_TEXT_ERR_ARG;
    pthread_mutex_lock(&g_mu);
    slot *free_slot = NULL;
    for (uint32_t i = 0; i < D2R_USER32_TEXT_MAX_DC; i++) {
        if (g_dc[i].used && g_dc[i].hdc == hdc) {
            g_dc[i].ctx = *ctx; /* re-attach replaces */
            pthread_mutex_unlock(&g_mu);
            return D2R_USER32_TEXT_OK;
        }
        if (!g_dc[i].used && !free_slot) free_slot = &g_dc[i];
    }
    if (!free_slot) {
        pthread_mutex_unlock(&g_mu);
        return D2R_USER32_TEXT_ERR_SLOTS;
    }
    free_slot->used = 1;
    free_slot->hdc = hdc;
    free_slot->ctx = *ctx;
    g_used++;
    pthread_mutex_unlock(&g_mu);
    return D2R_USER32_TEXT_OK;
}

int d2r_user32_text_detach(uint32_t hdc) {
    pthread_mutex_lock(&g_mu);
    for (uint32_t i = 0; i < D2R_USER32_TEXT_MAX_DC; i++) {
        if (g_dc[i].used && g_dc[i].hdc == hdc) {
            g_dc[i].used = 0;
            g_used--;
            pthread_mutex_unlock(&g_mu);
            return D2R_USER32_TEXT_OK;
        }
    }
    pthread_mutex_unlock(&g_mu);
    return D2R_USER32_TEXT_ERR_NO_CONTEXT;
}

void d2r_user32_text_reset(void) {
    pthread_mutex_lock(&g_mu);
    memset(g_dc, 0, sizeof g_dc);
    g_used = 0;
    pthread_mutex_unlock(&g_mu);
}

uint32_t d2r_user32_text_attached(void) {
    pthread_mutex_lock(&g_mu);
    uint32_t n = g_used;
    pthread_mutex_unlock(&g_mu);
    return n;
}

/* Take a private copy of the context under `hdc`; 0 when absent. */
static int ctx_of(uint32_t hdc, d2r_user32_text_ctx *out) {
    pthread_mutex_lock(&g_mu);
    const slot *s = find_locked(hdc);
    if (s) *out = s->ctx;
    pthread_mutex_unlock(&g_mu);
    return s != NULL;
}

/* ---- errors ------------------------------------------------------------------ */

const char *d2r_user32_text_errstr(int err) {
    switch (err) {
    case D2R_USER32_TEXT_OK:             return "ok";
    case D2R_USER32_TEXT_ERR_ARG:        return "bad argument";
    case D2R_USER32_TEXT_ERR_SLOTS:      return "context table full";
    case D2R_USER32_TEXT_ERR_NO_CONTEXT: return "no context for hdc";
    case D2R_USER32_TEXT_ERR_NO_FONT:    return "context lacks font/sheet";
    case D2R_USER32_TEXT_ERR_GUEST:      return "guest buffer unmapped";
    case D2R_USER32_TEXT_ERR_TOO_LONG:   return "text over module cap";
    case D2R_USER32_TEXT_ERR_KEY:        return "string table lookup failed";
    case D2R_USER32_TEXT_ERR_RASTER:     return "raster stage failed";
    default:                             return "unknown error";
    }
}

/* ---- helpers ------------------------------------------------------------------ */

static int valid_ctx(const d2r_user32_text_ctx *ctx) {
    return ctx && ctx->surface && ctx->scratch;
}

static int has_font(const d2r_user32_text_ctx *ctx) {
    return ctx->font && ctx->sheet;
}

static void opts_of(const d2r_user32_text_ctx *ctx,
                    d2r_font_raster_opts *opts) {
    opts->remap = ctx->remap;
    opts->transparent = ctx->transparent;
    opts->transparent_index = ctx->transparent_index;
    opts->miss_policy = ctx->miss_policy;
    opts->scratch = ctx->scratch;
    opts->scratch_len = ctx->scratch_len;
}

static uint32_t line_advance(const d2r_user32_text_ctx *ctx) {
    return ctx->line_height ? ctx->line_height
                            : (ctx->font ? ctx->font->height : 0);
}

/* Byte string -> widened code units. Returns 0 or ERR_TOO_LONG (the cap
 * keeps every caller buffer fixed-size; the Win32-shaped names fail
 * instead of drawing a truncated string). *n receives the count (0 for a
 * NULL text). */
static int widen(const char *text, int32_t count, uint16_t *codes,
                 size_t *n) {
    if (count < -1) return D2R_USER32_TEXT_ERR_ARG;
    size_t len;
    if (count == -1) {
        len = text ? strlen(text) : 0;
    } else {
        len = (size_t)count;
        if (len > 0 && !text) return D2R_USER32_TEXT_ERR_ARG;
    }
    if (len >= D2R_USER32_TEXT_MAX) return D2R_USER32_TEXT_ERR_TOO_LONG;
    for (size_t i = 0; i < len; i++)
        codes[i] = (uint16_t)(uint8_t)text[i];
    *n = len;
    return D2R_USER32_TEXT_OK;
}

/* Clipped sub-surface view of the attached surface for `box` (box may be
 * negative / oversize; it is intersected with the surface bounds). On
 * success *view is a drawing target whose (0,0) is the box's top-left;
 * the box origin lands in the out params. Returns 0 when the
 * intersection is empty (nothing to draw), -1 on argument error, 1 with
 * the view filled in. */
static int clip_view(const d2r_user32_text_ctx *ctx,
                     const d2r_raster_rect *box, d2r_surface *view,
                     size_t *view_bytes, int32_t *ox, int32_t *oy) {
    if (!box || box->w > (uint32_t)INT32_MAX || box->h > (uint32_t)INT32_MAX)
        return -1;
    int64_t x0 = box->x, y0 = box->y;
    int64_t x1 = x0 + (int64_t)box->w, y1 = y0 + (int64_t)box->h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int64_t)ctx->surface->w) x1 = ctx->surface->w;
    if (y1 > (int64_t)ctx->surface->h) y1 = ctx->surface->h;
    if (x0 >= x1 || y0 >= y1) return 0;
    int64_t off = y0 * (int64_t)ctx->surface->pitch + x0;
    if ((uint64_t)off >= (uint64_t)ctx->surface_bytes) return 0;
    view->w = (uint32_t)(x1 - x0);
    view->h = (uint32_t)(y1 - y0);
    view->pitch = ctx->surface->pitch;
    view->indices = ctx->surface->indices + off;
    *view_bytes = ctx->surface_bytes - (size_t)off;
    *ox = (int32_t)x0;
    *oy = (int32_t)y0;
    return 1;
}

/* Render one code slice through a (possibly clipped) view. */
static int render_slice(const d2r_user32_text_ctx *ctx,
                        d2r_surface *target, size_t target_bytes,
                        const uint16_t *codes, size_t n,
                        int32_t vx, int32_t vy,
                        d2r_font_raster_metrics *m_out) {
    d2r_font_raster_opts opts;
    opts_of(ctx, &opts);
    d2r_font_raster_metrics m;
    int rc = d2r_font_raster_text(target, target_bytes, ctx->font,
                                  ctx->sheet, codes, n, vx, vy, &opts, &m);
    if (rc != D2R_FONT_RASTER_OK) return D2R_USER32_TEXT_ERR_RASTER;
    if (m_out) *m_out = m;
    return D2R_USER32_TEXT_OK;
}

/* ---- native core --------------------------------------------------------------- */

int d2r_user32_text_out(const d2r_user32_text_ctx *ctx,
                        int32_t x, int32_t y,
                        const char *text, int32_t count,
                        d2r_font_raster_metrics *metrics_out) {
    if (metrics_out) memset(metrics_out, 0, sizeof *metrics_out);
    if (!valid_ctx(ctx)) return D2R_USER32_TEXT_ERR_ARG;
    if (!has_font(ctx)) return D2R_USER32_TEXT_ERR_NO_FONT;
    uint16_t codes[D2R_USER32_TEXT_MAX];
    size_t n;
    int rc = widen(text, count, codes, &n);
    if (rc != D2R_USER32_TEXT_OK) return rc;
    return render_slice(ctx, ctx->surface, ctx->surface_bytes, codes, n,
                        x, y, metrics_out);
}

int d2r_user32_text_extent(const d2r_user32_text_ctx *ctx,
                           const char *text, int32_t count,
                           int32_t *cx, int32_t *cy) {
    if (!valid_ctx(ctx)) return D2R_USER32_TEXT_ERR_ARG;
    if (!has_font(ctx)) return D2R_USER32_TEXT_ERR_NO_FONT;
    uint16_t codes[D2R_USER32_TEXT_MAX];
    size_t n;
    int rc = widen(text, count, codes, &n);
    if (rc != D2R_USER32_TEXT_OK) return rc;
    d2r_font_raster_opts opts;
    opts_of(ctx, &opts);
    d2r_font_raster_metrics m;
    if (d2r_font_raster_measure(ctx->font, ctx->sheet, codes, n, &opts,
                                &m) != D2R_FONT_RASTER_OK)
        return D2R_USER32_TEXT_ERR_RASTER;
    if (cx) *cx = m.width > INT32_MAX ? INT32_MAX : (int32_t)m.width;
    if (cy) *cy = m.height > INT32_MAX ? INT32_MAX : (int32_t)m.height;
    return D2R_USER32_TEXT_OK;
}

static int key_value(const d2r_user32_text_tables *tables, const char *key,
                     const char **value, uint32_t *value_len) {
    if (!tables || !key) return D2R_USER32_TEXT_ERR_KEY;
    const d2r_tbl *ordered[] = {tables->patch, tables->expansion, tables->base};
    /* Record addressing remains local to base, never a precedence search. */
    size_t first = key[0] == '#' ? 2 : 0;
    for (size_t i = first; i < 3; ++i) {
        if (ordered[i] &&
            d2r_tbl_lookup(ordered[i], key, NULL, value, value_len) == D2R_TBL_OK)
            return D2R_USER32_TEXT_OK;
    }
    return D2R_USER32_TEXT_ERR_KEY;
}

int d2r_user32_text_out_key(const d2r_user32_text_ctx *ctx,
                            int32_t x, int32_t y, const char *key,
                            d2r_font_raster_metrics *metrics_out) {
    const d2r_user32_text_tables tables = { .base = ctx ? ctx->strings : NULL };
    return d2r_user32_text_out_key_tables(ctx, &tables, x, y, key, metrics_out);
}

int d2r_user32_text_extent_key(const d2r_user32_text_ctx *ctx,
                               const char *key, int32_t *cx, int32_t *cy) {
    const d2r_user32_text_tables tables = { .base = ctx ? ctx->strings : NULL };
    return d2r_user32_text_extent_key_tables(ctx, &tables, key, cx, cy);
}

int d2r_user32_text_out_key_tables(const d2r_user32_text_ctx *ctx,
                            const d2r_user32_text_tables *tables,
                            int32_t x, int32_t y, const char *key,
                            d2r_font_raster_metrics *metrics_out) {
    if (metrics_out) memset(metrics_out, 0, sizeof *metrics_out);
    const char *value;
    uint32_t value_len;
    int rc = key_value(tables, key, &value, &value_len);
    if (rc != D2R_USER32_TEXT_OK) return rc;
    if (!valid_ctx(ctx)) return D2R_USER32_TEXT_ERR_ARG;
    if (!has_font(ctx)) return D2R_USER32_TEXT_ERR_NO_FONT;
    uint16_t codes[D2R_USER32_TEXT_MAX];
    size_t n;
    rc = widen(value, (int32_t)value_len, codes, &n);
    if (rc != D2R_USER32_TEXT_OK) return rc;
    return render_slice(ctx, ctx->surface, ctx->surface_bytes, codes, n,
                        x, y, metrics_out);
}

int d2r_user32_text_extent_key_tables(const d2r_user32_text_ctx *ctx,
                               const d2r_user32_text_tables *tables,
                               const char *key, int32_t *cx, int32_t *cy) {
    const char *value;
    uint32_t value_len;
    int rc = key_value(tables, key, &value, &value_len);
    if (rc != D2R_USER32_TEXT_OK) return rc;
    return d2r_user32_text_extent(ctx, value, (int32_t)value_len, cx, cy);
}

/* ---- guest memory helpers (user32shim conventions) ------------------------------ */

static int guest_text(d2r_memory *mem, uint32_t addr, int32_t count,
                      char out[D2R_USER32_TEXT_MAX], size_t *out_len) {
    if (count < -1) return D2R_USER32_TEXT_ERR_ARG;
    if (count == 0) { /* Win32: nothing drawn, success — no read */
        out[0] = 0;
        *out_len = 0;
        return D2R_USER32_TEXT_OK;
    }
    if (!mem || !addr) return D2R_USER32_TEXT_ERR_GUEST;
    if (count == -1) {
        for (size_t i = 0; i < D2R_USER32_TEXT_MAX; i++) {
            if ((uint64_t)addr + i > UINT32_MAX)
                return D2R_USER32_TEXT_ERR_GUEST;
            if (!d2r_mem_host_ptr(mem, addr + (uint32_t)i, 1))
                return D2R_USER32_TEXT_ERR_GUEST;
            out[i] = (char)d2r_load8(mem, addr + (uint32_t)i, 0);
            if (!out[i]) {
                *out_len = i;
                return D2R_USER32_TEXT_OK;
            }
        }
        return D2R_USER32_TEXT_ERR_TOO_LONG; /* unterminated within cap */
    }
    size_t n = (size_t)count;
    if (n >= D2R_USER32_TEXT_MAX) return D2R_USER32_TEXT_ERR_TOO_LONG;
    if (!d2r_mem_host_ptr(mem, addr, (uint32_t)n))
        return D2R_USER32_TEXT_ERR_GUEST;
    for (size_t i = 0; i < n; i++)
        out[i] = (char)d2r_load8(mem, addr + (uint32_t)i, 0);
    *out_len = n;
    return D2R_USER32_TEXT_OK;
}

/* Guest RECT (left, top, right, bottom as four x86 i32) -> normalized
 * raster rect. An inverted pair (right < left / bottom < top) normalizes
 * to an empty box at the left/top corner, like Win32 empty rects: nothing
 * draws and layout math still gets an answer. */
static int guest_rect(d2r_memory *mem, uint32_t addr,
                      d2r_raster_rect *out) {
    if (!mem || !addr || !d2r_mem_host_ptr(mem, addr, 16))
        return D2R_USER32_TEXT_ERR_GUEST;
    int32_t l = (int32_t)d2r_load32(mem, addr, 0);
    int32_t t = (int32_t)d2r_load32(mem, addr + 4u, 0);
    int32_t r = (int32_t)d2r_load32(mem, addr + 8u, 0);
    int32_t b = (int32_t)d2r_load32(mem, addr + 12u, 0);
    out->x = l;
    out->y = t;
    out->w = r > l ? (uint32_t)(r - l) : 0u;
    out->h = b > t ? (uint32_t)(b - t) : 0u;
    return D2R_USER32_TEXT_OK;
}

/* Advance to the next '\n'-separated line slice (one empty line for an
 * empty string; DT_SINGLELINE never splits). Returns 0 when exhausted.
 * `*pos` must start at 0; state lives in the caller — no big arrays. */
static int next_line(const char *text, size_t n, uint32_t format,
                     size_t *pos, size_t *start, size_t *len) {
    if (format & D2R_DT_SINGLELINE) {
        if (*pos != 0) return 0;
        *start = 0;
        *len = n;
        *pos = n + 1;
        return 1;
    }
    if (*pos > n) return 0;
    *start = *pos;
    size_t end = *pos;
    while (end < n && text[end] != '\n') end++;
    *len = end - *start;
    *pos = end < n ? end + 1 : n + 1;
    return 1;
}

/* ---- guest-shaped Win32 bodies --------------------------------------------------- */

int d2r_user32_text_textout_a(d2r_memory *mem, uint32_t hdc,
                              int32_t x, int32_t y,
                              uint32_t str, int32_t count) {
    d2r_user32_text_ctx ctx;
    if (!ctx_of(hdc, &ctx)) return 0;
    char text[D2R_USER32_TEXT_MAX];
    size_t n;
    if (guest_text(mem, str, count, text, &n) != D2R_USER32_TEXT_OK)
        return 0;
    return d2r_user32_text_out(&ctx, x, y, text, (int32_t)n, NULL)
                   == D2R_USER32_TEXT_OK
               ? 1
               : 0;
}

int d2r_user32_text_gettextextentpoint32_a(d2r_memory *mem, uint32_t hdc,
                                           uint32_t str, int32_t count,
                                           uint32_t size_out) {
    d2r_user32_text_ctx ctx;
    if (!ctx_of(hdc, &ctx)) return 0;
    if (!mem || !size_out || !d2r_mem_host_ptr(mem, size_out, 8)) return 0;
    char text[D2R_USER32_TEXT_MAX];
    size_t n;
    if (guest_text(mem, str, count, text, &n) != D2R_USER32_TEXT_OK)
        return 0;
    int32_t cx = 0, cy = 0;
    if (d2r_user32_text_extent(&ctx, text, (int32_t)n, &cx, &cy) !=
        D2R_USER32_TEXT_OK)
        return 0;
    d2r_store32(mem, size_out, (uint32_t)cx, 0);
    d2r_store32(mem, size_out + 4u, (uint32_t)cy, 0);
    return 1;
}

int d2r_user32_text_exttextout_a(d2r_memory *mem, uint32_t hdc,
                                 int32_t x, int32_t y, uint32_t options,
                                 uint32_t rect, uint32_t str,
                                 uint32_t count, uint32_t dx) {
    (void)dx; /* per-char advances: ignored, kerning-free contract */
    d2r_user32_text_ctx ctx;
    if (!ctx_of(hdc, &ctx)) return 0;
    int32_t c = (int32_t)count;
    if (c < -1) return 0;
    if ((options & D2R_ETO_CLIPPED) && !rect) return 0;
    char text[D2R_USER32_TEXT_MAX];
    size_t n;
    if (guest_text(mem, str, c, text, &n) != D2R_USER32_TEXT_OK) return 0;
    uint16_t codes[D2R_USER32_TEXT_MAX];
    if (widen(text, (int32_t)n, codes, &n) != D2R_USER32_TEXT_OK) return 0;
    d2r_surface view;
    size_t view_bytes;
    int32_t ox = 0, oy = 0;
    d2r_surface *target = ctx.surface;
    size_t target_bytes = ctx.surface_bytes;
    if (options & D2R_ETO_CLIPPED) {
        d2r_raster_rect box;
        if (guest_rect(mem, rect, &box) != D2R_USER32_TEXT_OK) return 0;
        int rc = clip_view(&ctx, &box, &view, &view_bytes, &ox, &oy);
        if (rc < 0) return 0;
        if (rc == 0) return 1; /* clip box off-surface: nothing to draw */
        target = &view;
        target_bytes = view_bytes;
    }
    return render_slice(&ctx, target, target_bytes, codes, n, x - ox,
                        y - oy, NULL) == D2R_USER32_TEXT_OK
               ? 1
               : 0;
}

int d2r_user32_text_draw_text_a(d2r_memory *mem, uint32_t hdc,
                                uint32_t str, int32_t count,
                                uint32_t rect, uint32_t format) {
    /* No context: exact legacy stub behavior (lines*16 height, guest rect
     * untouched, identical NULL/zero/unmapped failure modes). */
    d2r_user32_text_ctx ctx;
    if (!ctx_of(hdc, &ctx))
        return d2r_DrawTextA(mem, hdc, str, count, rect, format);
    if (!mem || !rect) return 0;
    if (count < -1) return 0;
    d2r_raster_rect box;
    if (guest_rect(mem, rect, &box) != D2R_USER32_TEXT_OK) return 0;
    char text[D2R_USER32_TEXT_MAX];
    size_t n;
    if (guest_text(mem, str, count, text, &n) != D2R_USER32_TEXT_OK)
        return 0;
    if (n == 0) return 0; /* empty string fails, exactly like the stub */
    if (!valid_ctx(&ctx) || !has_font(&ctx)) return 0;

    uint16_t codes[D2R_USER32_TEXT_MAX];
    size_t ncodes;
    if (widen(text, (int32_t)n, codes, &ncodes) != D2R_USER32_TEXT_OK)
        return 0;

    d2r_font_raster_opts opts;
    opts_of(&ctx, &opts);
    uint32_t advance = line_advance(&ctx);
    uint32_t lines = 0;
    {
        size_t p2 = 0, s2, l2;
        while (next_line(text, n, format, &p2, &s2, &l2)) lines++;
    }
    long max_w = 0;
    {
        size_t p3 = 0, s3, l3;
        while (next_line(text, n, format, &p3, &s3, &l3)) {
            d2r_font_raster_metrics m;
            if (d2r_font_raster_measure(ctx.font, ctx.sheet, codes + s3,
                                        l3, &opts,
                                        &m) != D2R_FONT_RASTER_OK)
                return 0;
            if (m.width > max_w) max_w = m.width;
        }
    }
    if (max_w > INT32_MAX) return 0;
    long total_h = (long)lines * (long)advance;
    if (total_h > INT32_MAX) return 0;

    if (format & D2R_DT_CALCRECT) {
        d2r_store32(mem, rect + 8u, (uint32_t)((int64_t)box.x + max_w), 0);
        d2r_store32(mem, rect + 12u,
                    (uint32_t)((int64_t)box.y + total_h), 0);
        return (int)total_h;
    }

    /* Clip box: the guest rect, or the whole surface under DT_NOCLIP. */
    d2r_surface view;
    size_t view_bytes;
    int32_t ox = 0, oy = 0;
    d2r_surface *target = ctx.surface;
    size_t target_bytes = ctx.surface_bytes;
    if (!(format & D2R_DT_NOCLIP)) {
        int rc = clip_view(&ctx, &box, &view, &view_bytes, &ox, &oy);
        if (rc < 0) return 0;
        if (rc == 0) return (int)total_h; /* off-surface: still height */
        target = &view;
        target_bytes = view_bytes;
    }

    size_t p4 = 0, start, len;
    uint32_t line = 0;
    while (next_line(text, n, format, &p4, &start, &len)) {
        d2r_font_raster_metrics m;
        if (d2r_font_raster_measure(ctx.font, ctx.sheet, codes + start,
                                    len, &opts,
                                    &m) != D2R_FONT_RASTER_OK)
            return 0;
        int64_t lx = box.x, ly = box.y + (int64_t)line * (int64_t)advance;
        if (format & D2R_DT_SINGLELINE) {
            if (format & D2R_DT_VCENTER)
                ly = box.y + ((int64_t)box.h - (int64_t)advance) / 2;
            else if (format & D2R_DT_BOTTOM)
                ly = box.y + (int64_t)box.h - (int64_t)advance;
        }
        if (format & D2R_DT_CENTER)
            lx = box.x + ((int64_t)box.w - (int64_t)m.width) / 2;
        else if (format & D2R_DT_RIGHT)
            lx = box.x + (int64_t)box.w - (int64_t)m.width;
        int rc = render_slice(&ctx, target, target_bytes, codes + start,
                              len, (int32_t)(lx - ox), (int32_t)(ly - oy),
                              NULL);
        if (rc != D2R_USER32_TEXT_OK) return 0;
        line++;
    }
    return (int)total_h;
}

/* ---- shim-fn adapters + opt-in registrar ------------------------------------------ */

#define TEXT_ADAPT(name, expr)                                              \
    static uint32_t a_##name(d2r_cpu *c, const uint32_t *a) {               \
        (void)c;                                                            \
        (void)a;                                                            \
        if (!c || d2r_guest_stopped(c)) return 0;                            \
        return (uint32_t)(expr);                                            \
    }

TEXT_ADAPT(textout,
           d2r_user32_text_textout_a(c->mem, a[0], (int32_t)a[1],
                                     (int32_t)a[2], a[3], (int32_t)a[4]))
TEXT_ADAPT(gettextextentpoint32,
           d2r_user32_text_gettextextentpoint32_a(c->mem, a[0], a[1],
                                                  (int32_t)a[2], a[3]))
TEXT_ADAPT(exttextout,
           d2r_user32_text_exttextout_a(c->mem, a[0], (int32_t)a[1],
                                        (int32_t)a[2], a[3], a[4], a[5],
                                        a[6], a[7]))
TEXT_ADAPT(drawtext,
           d2r_user32_text_draw_text_a(c->mem, a[0], a[1], (int32_t)a[2],
                                       a[3], a[4]))

static const d2r_user32_text_adapter k_table[] = {
    /* Standard SDK WINAPI shapes. DrawTextA is catalogue-verified
     * (user32.dll, stdcall, 20 stack bytes); the other three names are
     * NOT imported by the observed 1.14b/1.14d Game.exe images — their
     * nargs follow the SDK headers (winuser.h) and are only reachable if
     * a future image imports them with a contract row. */
    { "TextOutA",              a_textout,               5,
      D2R_CONV_STDCALL },
    { "ExtTextOutA",           a_exttextout,            8,
      D2R_CONV_STDCALL },
    { "GetTextExtentPoint32A", a_gettextextentpoint32,  4,
      D2R_CONV_STDCALL },
    { "DrawTextA",             a_drawtext,              5,
      D2R_CONV_STDCALL },
};

const d2r_user32_text_adapter *d2r_user32_text_adapter_table(
    uint32_t *count) {
    if (count) *count = (uint32_t)(sizeof k_table / sizeof k_table[0]);
    return k_table;
}

int d2r_register_user32_text(void) {
    int ok = 0;
    for (size_t i = 0; i < sizeof k_table / sizeof k_table[0]; i++) {
        if (d2r_register_shim_ex("USER32.dll", k_table[i].name, k_table[i].fn,
                                 k_table[i].nargs,
                                 (d2r_conv)k_table[i].conv, "user32_text",
                                 "TextOut/ExtTextOut/GetTextExtentPoint32 "
                                 "adapters over the landed tbl->font_tbl->"
                                 "font_raster->raster stack (census lane: "
                                 "neither image imports them)",
                                 D2R_SHIM_FULL) != 0) {
            fprintf(stderr,
                    "d2r-user32-text-adapters: registering USER32.dll!%s "
                    "failed\n",
                    k_table[i].name);
            return -1;
        }
        ok++;
    }
    return ok;
}
