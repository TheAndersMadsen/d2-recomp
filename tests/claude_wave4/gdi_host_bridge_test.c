/* gdi_host_bridge_test.c — synthetic tests for platform/host/gdi_host_bridge.
 *
 * Portable build (mock video backend, no SDL):
 *   raw d2r_CreateDIBSection / d2r_SetDIBColorTable / d2r_StretchBlt (the
 *   real user32 shim) -> d2r_gdi_bridge_pump -> recording mock backend, plus
 *   a scripted present-source for geometry / guest-memory fault injection.
 *
 * -DD2R_GDI_BRIDGE_TEST_SDL adds the SDL3 offscreen oracle: the same raw GDI
 * path drives the real SDL video backend (software renderer, offscreen video
 * driver) and the presented window is read back (RenderReadPixels -> PPM) and
 * compared pixel-for-pixel against an independently computed expectation.
 *
 * All pixels, palettes and sizes are authored here; no game data is used.
 * Build/run commands: docs/platform/GDI_BRIDGE.md. */
#define _POSIX_C_SOURCE 200809L

#include "gdi_host_bridge.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int failures;
static unsigned guest_traps;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static void record_trap(const d2r_trap_info *info, void *user) {
    (void)user;
    guest_traps++;
    fprintf(stderr, "unexpected guest trap at %08x, PC %08x\n", info->addr,
            info->pc);
}

/* ------------------------------------------------------------------ */
/* Guest arena                                                         */
/* ------------------------------------------------------------------ */
#define GUEST_BASE 0x01000000u
#define GUEST_SPAN 0x00004000u        /* RW region                      */
#define GS(x) (GUEST_BASE + (x))

static d2r_memory *g_mem;

/* ------------------------------------------------------------------ */
/* Recording mock backend (richer than d2r_video_mock: keeps pixels)    */
/* ------------------------------------------------------------------ */
#define MOCK_LOG_MAX 128

typedef struct mock {
    int      next_handle;
    int      live;               /* handle of the live surface, 0 = none */
    uint32_t w, h;
    uint32_t *frame;             /* w*h pixels uploaded to the live surf */
    uint32_t pal[256];
    int      fail_create;        /* make create_surface return 0         */
    uint8_t *scribble;           /* create_surface overwrites 1 KB here  */
    uint32_t created, destroyed, palettes, uploads, presents;
    d2r_rect last_rect;
    uint32_t last_pitch;
    uint32_t last_present_handle;
    char     log[MOCK_LOG_MAX];  /* C D P U R call order                  */
    size_t   log_n;
    d2r_video_backend vb;
} mock;

static void mock_log(mock *m, char c) {
    if (m->log_n + 1 < MOCK_LOG_MAX) m->log[m->log_n++] = c;
    m->log[m->log_n] = 0;
}
static void mock_clear_log(mock *m) { m->log_n = 0; m->log[0] = 0; }

static int mk_create(void *ctx, uint32_t w, uint32_t h) {
    mock *m = ctx;
    mock_log(m, 'C');
    if (m->scribble) memset(m->scribble, 0xEE, D2R_GDI_PALETTE_BYTES);
    if (m->fail_create) return 0;
    uint32_t *f = calloc((size_t)w * h, sizeof *f);
    if (!f) return 0;
    /* One live frame store: creating a surface replaces the previous one
     * (the bridge destroys the old handle right after; that is a no-op). */
    m->next_handle++;
    m->created++;
    free(m->frame);
    m->frame = f;
    m->live = m->next_handle;
    m->w = w;
    m->h = h;
    return m->next_handle;
}
static void mk_destroy(void *ctx, int handle) {
    mock *m = ctx;
    mock_log(m, 'D');
    m->destroyed++;
    if (handle == m->live) { free(m->frame); m->frame = NULL; m->live = 0; }
}
static void mk_palette(void *ctx, const d2r_palette *pal) {
    mock *m = ctx;
    mock_log(m, 'P');
    m->palettes++;
    memcpy(m->pal, pal->c, sizeof m->pal);
}
static void mk_upload(void *ctx, int handle, const uint32_t *src32,
                      uint32_t pitch, const d2r_rect *r) {
    mock *m = ctx;
    mock_log(m, 'U');
    m->uploads++;
    m->last_rect = *r;
    m->last_pitch = pitch;
    if (handle != m->live || !m->frame) { failures++; return; }
    for (uint32_t y = 0; y < r->h; y++)
        for (uint32_t x = 0; x < r->w; x++)
            m->frame[(size_t)(r->y + y) * m->w + r->x + x] =
                src32[(size_t)(r->y + y) * pitch + r->x + x];
}
static void mk_present(void *ctx, int handle) {
    mock *m = ctx;
    mock_log(m, 'R');
    m->presents++;
    m->last_present_handle = (uint32_t)handle;
}

static void mock_init(mock *m) {
    memset(m, 0, sizeof *m);
    m->vb.name = "gdi-bridge-test-mock";
    m->vb.ctx = m;
    m->vb.create_surface = mk_create;
    m->vb.destroy_surface = mk_destroy;
    m->vb.set_palette = mk_palette;
    m->vb.upload_indices = mk_upload;
    m->vb.present = mk_present;
}
static void mock_free(mock *m) { free(m->frame); m->frame = NULL; }

/* ------------------------------------------------------------------ */
/* Independent oracle helpers                                           */
/* ------------------------------------------------------------------ */
/* Test palette quad i: B,G,R distinct per channel, rsv deliberately != 0. */
static void quad(uint32_t i, uint8_t q[4]) {
    q[0] = (uint8_t)(i * 5u + 1u);   /* B */
    q[1] = (uint8_t)(i * 11u + 3u);  /* G */
    q[2] = (uint8_t)(i * 17u + 7u);  /* R */
    q[3] = 0x77;                     /* rsv, must NOT become alpha */
}
static uint32_t want_color(uint32_t i, d2r_gdi_palette_order ord) {
    uint8_t q[4];
    quad(i, q);
    uint8_t r = ord == D2R_GDI_PAL_BGRX ? q[2] : q[0];
    uint8_t b = ord == D2R_GDI_PAL_BGRX ? q[0] : q[2];
    return 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)q[1] << 8) | r;
}
/* Visual (as-displayed) index at (x,y) for a w x h synthetic image. */
static uint8_t vis_idx(uint32_t x, uint32_t y) {
    return (uint8_t)((x * 7u + y * 13u + (x ^ y) * 3u + 1u) % 251u);
}

/* ------------------------------------------------------------------ */
/* Raw GDI harness (real user32 shim)                                  */
/* ------------------------------------------------------------------ */
typedef struct gdi_dib {
    uint32_t dc, dib, bits, w, h, stride;
    int      top_down;
} gdi_dib;

static uint32_t g_screen;

static uint32_t stride8(uint32_t w) { return (w + 3u) & ~3u; }

/* Creates a w x h 8bpp DIB (top_down: biHeight<0), selects it into a fresh
 * memory DC, fills storage rows from vis_idx honouring orientation, poisons
 * stride padding, installs the test palette. */
static int gdi_make(gdi_dib *g, uint32_t w, uint32_t h, int top_down) {
    memset(g, 0, sizeof *g);
    uint32_t bmi = GS(0x800);
    d2r_store32(g_mem, bmi + 0, 40, 0);
    d2r_store32(g_mem, bmi + 4, w, 0);
    d2r_store32(g_mem, bmi + 8, top_down ? (uint32_t)-(int32_t)h : h, 0);
    d2r_store16(g_mem, bmi + 12, 1, 0);
    d2r_store16(g_mem, bmi + 14, 8, 0);
    for (uint32_t o = 16; o < 40; o += 4) /* compression .. clr_important */
        d2r_store32(g_mem, bmi + o, 0, 0);
    d2r_store32(g_mem, GS(0x830), 0, 0);
    g->dib = d2r_CreateDIBSection(g_mem, g_screen, bmi, 0, GS(0x830), 0, 0);
    if (!g->dib) return 0;
    g->bits = d2r_load32(g_mem, GS(0x830), 0);
    g->dc = d2r_CreateCompatibleDC(g_screen);
    if (!g->dc || d2r_SelectObject(g->dc, g->dib) == 0) return 0;
    g->w = w; g->h = h; g->top_down = top_down; g->stride = stride8(w);
    for (uint32_t r = 0; r < h; r++) {
        uint32_t y = top_down ? r : h - 1u - r; /* storage row -> visual row */
        for (uint32_t x = 0; x < g->stride; x++)
            d2r_store8(g_mem, g->bits + r * g->stride + x,
                       x < w ? vis_idx(x, y) : 0xEE, 0);
    }
    for (uint32_t i = 0; i < 256; i++) {
        uint8_t q[4];
        quad(i, q);
        for (int k = 0; k < 4; k++)
            d2r_store8(g_mem, GS(0x900) + i * 4 + (uint32_t)k, q[k], 0);
    }
    return d2r_SetDIBColorTable(g_mem, g->dc, 0, 256, GS(0x900)) == 256;
}
static int gdi_blit(const gdi_dib *g) {
    return d2r_StretchBlt(g_screen, 0, 0, (int32_t)g->w, (int32_t)g->h, g->dc,
                          0, 0, (int32_t)g->w, (int32_t)g->h,
                          0x00CC0020u);
}
static void gdi_destroy(gdi_dib *g) {
    if (g->dc) {
        d2r_SelectObject(g->dc, 0);
        d2r_DeleteDC(g->dc);
    }
    if (g->dib) d2r_DeleteObject(g->dib);
    memset(g, 0, sizeof *g);
}
static void fresh_shim(void) {
    d2r_user32_reset();
    d2r_user32_set_memory(g_mem);
    g_screen = d2r_GetDC(0);
}

static d2r_gdi_bridge *mk_bridge(d2r_gdi_palette_order ord, uint32_t ow,
                                 uint32_t oh, d2r_gdi_present_source_fn src,
                                 void *su) {
    d2r_gdi_bridge_config c;
    memset(&c, 0, sizeof c);
    c.mem = g_mem;
    c.source = src;
    c.source_user = su;
    c.palette_order = ord;
    c.out_w = ow;
    c.out_h = oh;
    return d2r_gdi_bridge_create(&c);
}

/* Compare a mock frame with the visual image (optionally nearest-resized). */
static int frame_matches(const mock *m, uint32_t sw, uint32_t sh,
                         d2r_gdi_palette_order ord) {
    if (!m->frame || m->w == 0) return 0;
    for (uint32_t y = 0; y < m->h; y++)
        for (uint32_t x = 0; x < m->w; x++) {
            uint32_t sx = (uint32_t)(((uint64_t)x * sw) / m->w);
            uint32_t sy = (uint32_t)(((uint64_t)y * sh) / m->h);
            if (m->frame[(size_t)y * m->w + x] !=
                want_color(vis_idx(sx, sy), ord))
                return 0;
        }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Portable tests                                                      */
/* ------------------------------------------------------------------ */
static void test_create_args(void) {
    d2r_gdi_bridge_config c;
    memset(&c, 0, sizeof c);
    CHECK(d2r_gdi_bridge_create(NULL) == NULL);
    CHECK(d2r_gdi_bridge_create(&c) == NULL);            /* no mem */
    c.mem = g_mem;
    c.out_w = 8;                                          /* one of two */
    CHECK(d2r_gdi_bridge_create(&c) == NULL);
    c.out_w = 0; c.out_h = 8;
    CHECK(d2r_gdi_bridge_create(&c) == NULL);
    c.out_w = D2R_GDI_BRIDGE_MAX_DIM + 1u; c.out_h = 1;
    CHECK(d2r_gdi_bridge_create(&c) == NULL);
    c.out_w = D2R_GDI_BRIDGE_MAX_DIM; c.out_h = D2R_GDI_BRIDGE_MAX_DIM;
    CHECK(d2r_gdi_bridge_create(&c) == NULL);             /* > pixel cap */
    c.out_w = c.out_h = 0;
    c.palette_order = (d2r_gdi_palette_order)7;
    CHECK(d2r_gdi_bridge_create(&c) == NULL);
    c.palette_order = D2R_GDI_PAL_BGRX;
    d2r_gdi_bridge *b = d2r_gdi_bridge_create(&c);
    CHECK(b != NULL);
    CHECK(d2r_gdi_bridge_pump(NULL) == D2R_GDI_BRIDGE_ERR_ARGS);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);   /* no backend */
    CHECK(!d2r_gdi_bridge_install_backend(NULL, NULL));
    d2r_video_backend bad;
    memset(&bad, 0, sizeof bad);
    CHECK(!d2r_gdi_bridge_install_backend(b, &bad));        /* hooks NULL */
    d2r_gdi_bridge_stats st;
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.presented == 0 && st.failed == 0 && st.surfaces_created == 0);
    d2r_gdi_bridge_destroy(b);
    d2r_gdi_bridge_destroy(NULL);
    CHECK(strcmp(d2r_gdi_bridge_status_name(1), "presented") == 0);
    CHECK(strcmp(d2r_gdi_bridge_status_name(-3), "guest-memory") == 0);
    CHECK(strcmp(d2r_gdi_bridge_status_name(99), "unknown") == 0);
}

/* The core matrix: orientation x stride padding x palette order, through
 * raw GDI, exact pixel + call-order verification. */
static void test_matrix(void) {
    static const struct { uint32_t w, h; } dims[] = {
        { 5, 3 }, { 16, 16 }, { 7, 1 }, { 1, 9 }, { 8, 4 }, { 30, 20 }
    };
    for (int ord = 0; ord < 2; ord++)
        for (int td = 0; td < 2; td++)
            for (unsigned d = 0; d < sizeof dims / sizeof dims[0]; d++) {
                fresh_shim();
                mock m; mock_init(&m);
                d2r_gdi_bridge *b = mk_bridge((d2r_gdi_palette_order)ord, 0,
                                              0, NULL, NULL);
                CHECK(b && d2r_gdi_bridge_install_backend(b, &m.vb));
                gdi_dib g;
                CHECK(gdi_make(&g, dims[d].w, dims[d].h, td));
                /* SetDIBColorTable alone must not repaint. */
                CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
                CHECK(m.log_n == 0);
                CHECK(gdi_blit(&g));
                CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
                CHECK(strcmp(m.log, "CPUR") == 0);
                CHECK(m.w == dims[d].w && m.h == dims[d].h);
                CHECK(m.last_rect.x == 0 && m.last_rect.y == 0 &&
                      m.last_rect.w == dims[d].w && m.last_rect.h == dims[d].h);
                CHECK(m.last_pitch == dims[d].w);
                CHECK((int)m.last_present_handle == m.live);
                CHECK(frame_matches(&m, dims[d].w, dims[d].h,
                                    (d2r_gdi_palette_order)ord));
                for (uint32_t i = 0; i < 256; i++)
                    CHECK(m.pal[i] ==
                          want_color(i, (d2r_gdi_palette_order)ord));
                /* same present_seq again: idle, nothing new drawn */
                mock_clear_log(&m);
                CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
                CHECK(m.log_n == 0);
                /* new blit, same size: no new surface */
                CHECK(gdi_blit(&g));
                CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
                CHECK(strcmp(m.log, "PUR") == 0);
                d2r_gdi_bridge_stats st;
                d2r_gdi_bridge_get_stats(b, &st);
                CHECK(st.presented == 2 && st.failed == 0 &&
                      st.surfaces_created == 1 && st.surfaces_destroyed == 0);
                CHECK(st.last_status == D2R_GDI_BRIDGE_PRESENTED);
                d2r_gdi_bridge_destroy(b);
                CHECK(m.created == 1 && m.destroyed == 1 && m.live == 0);
                mock_free(&m);
                gdi_destroy(&g);
            }
}

/* Orientation is observable: a bottom-up 1xN DIB's FIRST storage byte is the
 * LAST visual row. Spelled out by hand (no shared helper). */
static void test_orientation_by_hand(void) {
    for (int td = 0; td < 2; td++) {
        fresh_shim();
        mock m; mock_init(&m);
        d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, NULL, NULL);
        CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
        gdi_dib g;
        CHECK(gdi_make(&g, 2, 3, td));
        /* storage rows 0,1,2 (stride 4): bytes 10,11 / 20,21 / 30,31 */
        for (uint32_t r = 0; r < 3; r++)
            for (uint32_t x = 0; x < 2; x++)
                d2r_store8(g_mem, g.bits + r * 4 + x,
                           (uint8_t)(10 * (r + 1) + x), 0);
        CHECK(gdi_blit(&g));
        CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
        static const uint8_t td_rows[3][2] = { {10,11}, {20,21}, {30,31} };
        for (uint32_t y = 0; y < 3; y++)
            for (uint32_t x = 0; x < 2; x++) {
                uint8_t want = td ? td_rows[y][x] : td_rows[2 - y][x];
                CHECK(m.frame[y * 2 + x] == want_color(want, D2R_GDI_PAL_BGRX));
            }
        d2r_gdi_bridge_destroy(b);
        mock_free(&m);
        gdi_destroy(&g);
    }
}

/* Nearest-neighbour index resize: hand-computed expectations, no blending. */
static void test_resize_nearest(void) {
    fresh_shim();
    mock m; mock_init(&m);
    gdi_dib g;
    CHECK(gdi_make(&g, 4, 4, 1));
    CHECK(gdi_blit(&g));

    /* 2x downscale: floor(x*4/2) = 0,2 -> vis (0,0) (2,0) (0,2) (2,2). */
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 2, 2, NULL, NULL);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(m.w == 2 && m.h == 2);
    CHECK(m.frame[0] == want_color(vis_idx(0, 0), D2R_GDI_PAL_BGRX));
    CHECK(m.frame[1] == want_color(vis_idx(2, 0), D2R_GDI_PAL_BGRX));
    CHECK(m.frame[2] == want_color(vis_idx(0, 2), D2R_GDI_PAL_BGRX));
    CHECK(m.frame[3] == want_color(vis_idx(2, 2), D2R_GDI_PAL_BGRX));
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);

    /* 2x upscale of the 4x4: every source pixel becomes a 2x2 block. */
    mock_init(&m);
    b = mk_bridge(D2R_GDI_PAL_BGRX, 8, 8, NULL, NULL);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    CHECK(gdi_blit(&g)); /* fresh present_seq */
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(m.w == 8 && m.h == 8);
    for (uint32_t y = 0; y < 8; y++)
        for (uint32_t x = 0; x < 8; x++)
            CHECK(m.frame[y * 8 + x] ==
                  want_color(vis_idx(x / 2, y / 2), D2R_GDI_PAL_BGRX));
    /* Non-integer, anisotropic (4x4 -> 5x3) never invents a colour: every
     * output pixel is exactly one palette entry of an existing source index. */
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);
    mock_init(&m);
    b = mk_bridge(D2R_GDI_PAL_BGRX, 5, 3, NULL, NULL);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(m.w == 5 && m.h == 3 && frame_matches(&m, 4, 4, D2R_GDI_PAL_BGRX));
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);
    gdi_destroy(&g);
}

static void test_palette_policy(void) {
    fresh_shim();
    mock m; mock_init(&m);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, NULL, NULL);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    gdi_dib g;
    CHECK(gdi_make(&g, 16, 16, 1));
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    uint32_t before = m.pal[5];
    /* change entry 5 only: no repaint until the next StretchBlt */
    d2r_store8(g_mem, GS(0x900) + 0, 0x00, 0);
    d2r_store8(g_mem, GS(0x900) + 1, 0x00, 0);
    d2r_store8(g_mem, GS(0x900) + 2, 0xFF, 0);
    d2r_store8(g_mem, GS(0x900) + 3, 0x12, 0);
    CHECK(d2r_SetDIBColorTable(g_mem, g.dc, 5, 1, GS(0x900)) == 1);
    mock_clear_log(&m);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    CHECK(m.log_n == 0 && m.pal[5] == before);
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(m.pal[5] == 0xFF0000FFu);       /* R=FF, alpha forced opaque */
    d2r_gdi_bridge_stats st;
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.last_palette_version >= 2);
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);
    gdi_destroy(&g);
}

/* Scripted source: lets the test hand the bridge arbitrary "accepted" info. */
typedef struct script {
    d2r_gdi_present_info info;
    uint8_t pal[1024];
    int have;
} script;

static int script_src(void *user, d2r_gdi_present_info *out) {
    script *s = user;
    if (!s->have) return 0;
    *out = s->info;
    return 1;
}
static void script_feed(script *s, uint32_t addr, int32_t w, int32_t h,
                        uint32_t stride, int top_down) {
    for (uint32_t i = 0; i < 256; i++) quad(i, &s->pal[i * 4]);
    s->have = 1;
    s->info.dib = 0x80000042u;
    s->info.bits_addr = addr;
    s->info.width = w;
    s->info.height = h;
    s->info.stride = stride;
    s->info.palette = s->pal;
    s->info.palette_version++;
    s->info.present_seq++;
    s->info.top_down = top_down;
    s->info.bpp = 8;
}

static void test_failures_and_guest_span(void) {
    /* One RW region [GUEST_BASE, +0x4000); everything around it is unmapped
     * (the arena has no mapped-but-unreadable state: mapped implies readable). */
    fresh_shim();
    mock m; mock_init(&m);
    script s;
    memset(&s, 0, sizeof s);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, script_src, &s);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    for (uint32_t i = 0; i < GUEST_SPAN; i++)
        d2r_store8(g_mem, GUEST_BASE + i, (uint8_t)(i * 31u), 0);

    /* no source => idle */
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);

    /* good 4x3 frame so we can prove failures leave it untouched */
    script_feed(&s, GUEST_BASE, 4, 3, 8, 1);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    uint32_t good[12];
    memcpy(good, m.frame, sizeof good);
    uint32_t up = m.uploads, pr = m.presents, pa = m.palettes;

    struct { int32_t w, h; uint32_t stride, addr; int use_null_pal;
             int want; const char *what; } bad[] = {
        { 0, 3, 8, GUEST_BASE, 0, D2R_GDI_BRIDGE_ERR_GEOMETRY, "width 0" },
        { 4, 0, 8, GUEST_BASE, 0, D2R_GDI_BRIDGE_ERR_GEOMETRY, "height 0" },
        { -4, 3, 8, GUEST_BASE, 0, D2R_GDI_BRIDGE_ERR_GEOMETRY, "neg w" },
        { 4, -3, 8, GUEST_BASE, 0, D2R_GDI_BRIDGE_ERR_GEOMETRY, "neg h" },
        { 4, 3, 3, GUEST_BASE, 0, D2R_GDI_BRIDGE_ERR_GEOMETRY, "stride<w" },
        { 4, 3, 8, GUEST_BASE, 1, D2R_GDI_BRIDGE_ERR_GEOMETRY, "null pal" },
        { 4, 3, 8, GUEST_BASE, 2, D2R_GDI_BRIDGE_ERR_GEOMETRY, "bpp 32" },
        { 4, 3, 8, GUEST_BASE, 3, D2R_GDI_BRIDGE_ERR_GEOMETRY, "bpp 0" },
        { (int32_t)D2R_GDI_BRIDGE_MAX_DIM + 1, 1, 0x4001u, GUEST_BASE, 0,
          D2R_GDI_BRIDGE_ERR_GEOMETRY, "w > max" },
        { 1, (int32_t)D2R_GDI_BRIDGE_MAX_DIM + 1, 4, GUEST_BASE, 0,
          D2R_GDI_BRIDGE_ERR_GEOMETRY, "h > max" },
        { 16384, 16384, 16384, GUEST_BASE, 0,
          D2R_GDI_BRIDGE_ERR_GEOMETRY, "pixel cap" },
        { 4, 3, 8, 0x30000000u, 0, D2R_GDI_BRIDGE_ERR_MEMORY, "unmapped" },
        { 4, 3, 8, 0, 0, D2R_GDI_BRIDGE_ERR_MEMORY, "null guest addr" },
        { 4, 3, 8, GUEST_BASE + GUEST_SPAN, 0, D2R_GDI_BRIDGE_ERR_MEMORY,
          "page after region" },
        { 4, 3, 8, 0xFFFFFFF8u, 0, D2R_GDI_BRIDGE_ERR_MEMORY, "wraps 4G" },
        { 4, 3, 8, GUEST_BASE + GUEST_SPAN - 18, 0,
          D2R_GDI_BRIDGE_ERR_MEMORY, "last row past end by 2" },
        { 4, 1000, 0x1000, GUEST_BASE, 0, D2R_GDI_BRIDGE_ERR_MEMORY,
          "span > region" },
        { 4, 3, 0xFFFFFFF0u, GUEST_BASE, 0, D2R_GDI_BRIDGE_ERR_MEMORY,
          "huge stride" },
    };
    uint32_t failed = 0;
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        script_feed(&s, bad[i].addr, bad[i].w, bad[i].h, bad[i].stride, 1);
        if (bad[i].use_null_pal == 1) s.info.palette = NULL;
        if (bad[i].use_null_pal == 2) s.info.bpp = 32;
        if (bad[i].use_null_pal == 3) s.info.bpp = 0;
        int st = d2r_gdi_bridge_pump(b);
        if (st != bad[i].want)
            fprintf(stderr, "case '%s': status %d (%s), want %d\n",
                    bad[i].what, st, d2r_gdi_bridge_status_name(st),
                    bad[i].want);
        CHECK(st == bad[i].want);
        failed++;
        /* nothing reached the backend; previous frame intact */
        CHECK(m.uploads == up && m.presents == pr && m.palettes == pa);
        CHECK(memcmp(good, m.frame, sizeof good) == 0 && m.w == 4 && m.h == 3);
        /* the bad present_seq is consumed: pumping again is idle */
        CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    }
    d2r_gdi_bridge_stats st;
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.failed == failed && st.presented == 1);

    /* Boundary accepted: last row needs only `width` bytes; stride padding
     * past the end of the mapped page is NOT read. 4x3 stride 8: span =
     * 2*8+4 = 20; place it so the region ends exactly at the span end. */
    script_feed(&s, GUEST_BASE + GUEST_SPAN - 20, 4, 3, 8, 1);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    for (uint32_t y = 0; y < 3; y++)
        for (uint32_t x = 0; x < 4; x++) {
            uint8_t idx = (uint8_t)((GUEST_SPAN - 20 + y * 8 + x) * 31u);
            CHECK(m.frame[y * 4 + x] == want_color(idx, D2R_GDI_PAL_BGRX));
        }
    /* ... and recovery after failures works, orientation flag honoured. */
    script_feed(&s, GUEST_BASE, 4, 3, 8, 0);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    for (uint32_t y = 0; y < 3; y++)
        for (uint32_t x = 0; x < 4; x++) {
            uint32_t srow = 2 - y;
            uint8_t idx = (uint8_t)((srow * 8 + x) * 31u);
            CHECK(m.frame[y * 4 + x] == want_color(idx, D2R_GDI_PAL_BGRX));
        }
    /* DIB deleted (dib==0): idle, frame stays on screen. */
    uint32_t keep[12];
    memcpy(keep, m.frame, sizeof keep);
    s.info.dib = 0;
    s.info.present_seq++;
    mock_clear_log(&m);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    CHECK(m.log_n == 0 && memcmp(keep, m.frame, sizeof keep) == 0);
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);
}

static void test_backend_failures_and_lifecycle(void) {
    fresh_shim();
    mock m; mock_init(&m);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, NULL, NULL);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    gdi_dib a, c;
    CHECK(gdi_make(&a, 6, 4, 0));
    CHECK(gdi_blit(&a));

    /* first surface creation fails: no upload/present, failure counted,
     * seq consumed. */
    m.fail_create = 1;
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_ERR_BACKEND);
    CHECK(strcmp(m.log, "C") == 0 && m.live == 0);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    m.fail_create = 0;
    CHECK(gdi_blit(&a));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(m.w == 6 && m.h == 4 && m.live != 0);

    /* resize with create failure: the old surface and its pixels survive. */
    CHECK(gdi_make(&c, 10, 2, 1));
    CHECK(gdi_blit(&c));
    m.fail_create = 1;
    uint32_t destroyed = m.destroyed;
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_ERR_BACKEND);
    CHECK(m.destroyed == destroyed && m.w == 6 && m.h == 4);
    CHECK(frame_matches(&m, 6, 4, D2R_GDI_PAL_BGRX));
    /* successful resize: new surface created, old destroyed, in that order */
    m.fail_create = 0;
    CHECK(gdi_blit(&c));
    mock_clear_log(&m);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(strcmp(m.log, "CDPUR") == 0 && m.w == 10 && m.h == 2);
    d2r_gdi_bridge_stats st;
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.surfaces_created == 2 && st.surfaces_destroyed == 1);
    CHECK(st.failed == 2 && st.presented == 2);

    /* backend swap while a frame is pending: old surface destroyed through
     * the OLD backend; the pending seq draws on the NEW one. */
    CHECK(gdi_blit(&c));
    mock m2; mock_init(&m2);
    CHECK(d2r_gdi_bridge_install_backend(b, &m2.vb));
    CHECK(m.live == 0 && m.destroyed == m.created);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(strcmp(m2.log, "CPUR") == 0 && m2.w == 10 && m2.h == 2);
    CHECK(frame_matches(&m2, 10, 2, D2R_GDI_PAL_BGRX));
    /* an invalid replacement keeps the current backend and surface */
    d2r_video_backend bad = m2.vb;
    bad.present = NULL;
    CHECK(!d2r_gdi_bridge_install_backend(b, &bad));
    CHECK(m2.live != 0);
    /* uninstall: surface released, pumps idle, pending seq retained */
    CHECK(d2r_gdi_bridge_install_backend(b, NULL));
    CHECK(m2.live == 0 && m2.destroyed == m2.created);
    CHECK(gdi_blit(&c));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(m.live != 0 && m.w == 10 && m.h == 2);

    /* source DIB deleted -> shim publishes dib==0 -> idle, frame stays */
    gdi_destroy(&a);
    gdi_destroy(&c);
    CHECK(d2r_gdi_last_present()->dib == 0);
    mock_clear_log(&m);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    CHECK(m.log_n == 0 && m.live != 0);

    d2r_gdi_bridge_destroy(b);
    CHECK(m.live == 0 && m.destroyed == m.created);
    mock_free(&m);
    mock_free(&m2);
}

/* A w x h 32bpp top-down DIB in its own memory DC (no colour table). */
static int make_dib32(uint32_t w, uint32_t h, uint32_t *dc, uint32_t *dib) {
    uint32_t bmi = GS(0x800);
    d2r_store32(g_mem, bmi + 0, 40, 0);
    d2r_store32(g_mem, bmi + 4, w, 0);
    d2r_store32(g_mem, bmi + 8, (uint32_t)-(int32_t)h, 0);
    d2r_store16(g_mem, bmi + 12, 1, 0);
    d2r_store16(g_mem, bmi + 14, 32, 0);
    for (uint32_t o = 16; o < 40; o += 4)
        d2r_store32(g_mem, bmi + o, 0, 0);
    *dib = d2r_CreateDIBSection(g_mem, g_screen, bmi, 0, GS(0x830), 0, 0);
    *dc = d2r_CreateCompatibleDC(g_screen);
    return *dib && *dc && d2r_SelectObject(*dc, *dib) != 0;
}

/* Only an 8bpp DIB blitted to a screen/window DC is a present: a 32bpp
 * source and an off-screen (memory DC) copy never reach the backend. */
static void test_publish_policy(void) {
    fresh_shim();
    mock m; mock_init(&m);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, NULL, NULL);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    gdi_dib g;
    CHECK(gdi_make(&g, 4, 2, 1));
    uint32_t dc32 = 0, dib32 = 0;
    CHECK(make_dib32(4, 2, &dc32, &dib32));

    /* 32bpp DIB -> screen: drawn as nothing, NOT published. */
    CHECK(d2r_StretchBlt(g_screen, 0, 0, 4, 2, dc32, 0, 0, 4, 2,
                         0x00CC0020u) == 1);
    CHECK(d2r_gdi_last_present()->present_seq == 0);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE && m.log_n == 0);
    /* 8bpp DIB -> memory DC holding the 32bpp DIB: an off-screen copy. */
    CHECK(d2r_StretchBlt(dc32, 0, 0, 4, 2, g.dc, 0, 0, 4, 2,
                         0x00CC0020u) == 1);
    CHECK(d2r_gdi_last_present()->present_seq == 0);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE && m.log_n == 0);
    /* 8bpp DIB -> screen: the present. */
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_last_present()->present_seq == 1);
    CHECK(d2r_gdi_last_present()->bpp == 8);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(frame_matches(&m, 4, 2, D2R_GDI_PAL_BGRX));
    /* ...and a later off-screen copy does not redraw. */
    mock_clear_log(&m);
    CHECK(d2r_StretchBlt(dc32, 0, 0, 4, 2, g.dc, 0, 0, 4, 2,
                         0x00CC0020u) == 1);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE && m.log_n == 0);

    d2r_SelectObject(dc32, 0x80000100u);
    CHECK(d2r_DeleteDC(dc32) && d2r_DeleteObject(dib32));
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);
    gdi_destroy(&g);
}

/* The source's palette is only promised until the source returns: the
 * mock's create_surface scribbles over it, and the presented palette must
 * still be the one the source returned. */
static void test_palette_copied_at_source(void) {
    fresh_shim();
    mock m; mock_init(&m);
    script s;
    memset(&s, 0, sizeof s);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, script_src, &s);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    for (uint32_t i = 0; i < 64; i++)
        d2r_store8(g_mem, GUEST_BASE + i, (uint8_t)i, 0);
    m.scribble = s.pal;
    script_feed(&s, GUEST_BASE, 4, 4, 4, 1);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(s.pal[0] == 0xEE);             /* the scribble really happened */
    for (uint32_t i = 0; i < 256; i++)
        CHECK(m.pal[i] == want_color(i, D2R_GDI_PAL_BGRX));
    for (uint32_t i = 0; i < 16; i++)
        CHECK(m.frame[i] == want_color(i, D2R_GDI_PAL_BGRX));
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);
}

static int all_pixels(const mock *m, uint32_t w, uint32_t h, uint32_t want) {
    if (!m->frame || m->w != w || m->h != h) return 0;
    for (size_t i = 0; i < (size_t)w * h; i++)
        if (m->frame[i] != want) return 0;
    return 1;
}

/* Backend replacement repaints the last PRESENTED frame from the bridge's
 * own copy (not from guest memory); a pending present wins over it. */
static void test_backend_replay(void) {
    fresh_shim();
    mock m, m2, m3; mock_init(&m); mock_init(&m2); mock_init(&m3);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, NULL, NULL);
    d2r_gdi_bridge_stats st;

    /* nothing presented yet: installing does not invent a frame */
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE && m.log_n == 0);

    gdi_dib a;
    CHECK(gdi_make(&a, 6, 4, 0));
    CHECK(gdi_blit(&a));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    /* the guest starts drawing the next frame (all index 0), no blit yet */
    for (uint32_t i = 0; i < a.stride * a.h; i++)
        d2r_store8(g_mem, a.bits + i, 0, 0);

    CHECK(d2r_gdi_bridge_install_backend(b, &m2.vb));
    CHECK(m.live == 0 && m.destroyed == m.created);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(strcmp(m2.log, "CPUR") == 0);
    CHECK(frame_matches(&m2, 6, 4, D2R_GDI_PAL_BGRX)); /* old pixels */
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.replayed == 1 && st.presented == 2 && st.last_seq == 1);
    mock_clear_log(&m2);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE && m2.log_n == 0);

    /* replay whose surface creation fails: counted once, no retry storm,
     * the next real present draws normally */
    mock_clear_log(&m);
    m.fail_create = 1;
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    CHECK(m2.live == 0);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_ERR_BACKEND);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    CHECK(strcmp(m.log, "C") == 0);
    m.fail_create = 0;
    CHECK(gdi_blit(&a));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(all_pixels(&m, 6, 4, want_color(0, D2R_GDI_PAL_BGRX)));

    /* a present pending at install time is drawn instead of a replay */
    for (uint32_t i = 0; i < a.stride * a.h; i++)
        d2r_store8(g_mem, a.bits + i, 9, 0);
    CHECK(gdi_blit(&a));
    mock_clear_log(&m2);
    CHECK(d2r_gdi_bridge_install_backend(b, &m2.vb));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(strcmp(m2.log, "CPUR") == 0);
    CHECK(all_pixels(&m2, 6, 4, want_color(9, D2R_GDI_PAL_BGRX)));
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.replayed == 1);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);

    /* failed frames leave the staged frame alone: a resize whose surface
     * creation fails, then a guest-memory failure, then a swap replays
     * the last GOOD frame (6x4, index 9) */
    gdi_dib c;
    CHECK(gdi_make(&c, 10, 2, 1));
    CHECK(gdi_blit(&c));
    m2.fail_create = 1;
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_ERR_BACKEND);
    m2.fail_create = 0;
    CHECK(all_pixels(&m2, 6, 4, want_color(9, D2R_GDI_PAL_BGRX)));
    CHECK(d2r_gdi_bridge_install_backend(b, NULL));     /* uninstall      */
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    CHECK(d2r_gdi_bridge_install_backend(b, &m3.vb));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(all_pixels(&m3, 6, 4, want_color(9, D2R_GDI_PAL_BGRX)));

    /* the source DIB deleted (dib == 0): a swap still repaints the frame */
    gdi_destroy(&a);
    gdi_destroy(&c);
    mock m4; mock_init(&m4);
    CHECK(d2r_gdi_bridge_install_backend(b, &m4.vb));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(all_pixels(&m4, 6, 4, want_color(9, D2R_GDI_PAL_BGRX)));
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.replayed == 3);

    d2r_gdi_bridge_destroy(b);
    CHECK(m4.live == 0 && m4.destroyed == m4.created);
    mock_free(&m); mock_free(&m2); mock_free(&m3); mock_free(&m4);
}

/* A GDI thread keeps changing the whole palette and presenting while this
 * thread pumps the bridge with the DEFAULT (locked snapshot) source. Pixel
 * bits are written before the thread starts, so the only shared data is
 * the present record: every presented frame must use one coherent palette
 * generation. (Pixel content is not synchronized by design.) */
#define THR_FRAMES 300u
static gdi_dib g_thr_dib;
static pthread_mutex_t g_thr_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_thr_done;

static void *thr_gdi(void *arg) {
    (void)arg;
    uint32_t ents = GS(0x2000);
    for (uint32_t gen = 1; gen <= THR_FRAMES; gen++) {
        for (uint32_t i = 0; i < 256; i++)
            d2r_store32(g_mem, ents + i * 4, (gen & 0xFFu) * 0x010101u, 0);
        d2r_SetDIBColorTable(g_mem, g_thr_dib.dc, 0, 256, ents);
        gdi_blit(&g_thr_dib);
    }
    pthread_mutex_lock(&g_thr_lock);
    g_thr_done = 1;
    pthread_mutex_unlock(&g_thr_lock);
    return NULL;
}

static int coherent(const mock *m) {
    for (uint32_t i = 1; i < 256; i++)
        if (m->pal[i] != m->pal[0]) return 0;
    for (size_t i = 0; i < (size_t)m->w * m->h; i++)
        if (m->frame[i] != m->pal[0]) return 0;
    return 1;
}

static void test_threaded_present(void) {
    fresh_shim();
    mock m; mock_init(&m);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, NULL, NULL);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    CHECK(gdi_make(&g_thr_dib, 8, 8, 1));
    g_thr_done = 0;
    pthread_t t;
    CHECK(pthread_create(&t, NULL, thr_gdi, NULL) == 0);
    uint32_t presented = 0, incoherent = 0;
    for (;;) {
        pthread_mutex_lock(&g_thr_lock);
        int done = g_thr_done;
        pthread_mutex_unlock(&g_thr_lock);
        int st = d2r_gdi_bridge_pump(b);
        CHECK(st >= 0);
        if (st == D2R_GDI_BRIDGE_PRESENTED) {
            presented++;
            if (!coherent(&m)) incoherent++;
        }
        if (done) break;
    }
    CHECK(pthread_join(t, NULL) == 0);
    d2r_gdi_bridge_pump(b);              /* the last frame, if still new */
    d2r_gdi_bridge_stats st;
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.last_seq == THR_FRAMES && st.failed == 0);
    CHECK(presented >= 1 && incoherent == 0);
    CHECK(coherent(&m) && m.pal[0] == (0xFF000000u |
                                      (THR_FRAMES & 0xFFu) * 0x010101u));
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);
    gdi_destroy(&g_thr_dib);
}

/* Optional SDL oracle (see top of file) */
#ifdef D2R_GDI_BRIDGE_TEST_SDL
#include "host_video.h"
#include <SDL3/SDL.h>

typedef struct ppm { int w, h; uint8_t *rgb; } ppm;

static int ppm_load(const char *path, ppm *p) {
    memset(p, 0, sizeof *p);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int maxv = 0;
    int ok = fscanf(f, "P6 %d %d %d", &p->w, &p->h, &maxv) == 3 && maxv == 255 &&
             p->w > 0 && p->h > 0 && fgetc(f) == '\n';
    if (ok) {
        size_t n = (size_t)p->w * p->h * 3;
        p->rgb = malloc(n);
        ok = p->rgb && fread(p->rgb, 1, n, f) == n;
    }
    fclose(f);
    if (!ok) { free(p->rgb); memset(p, 0, sizeof *p); }
    return ok;
}

/* Expected window image: visual image nearest-resized to (ow,oh) in INDEX
 * space, then integer/letterbox-scaled by the host view, black elsewhere. */
static int ppm_matches(const ppm *p, uint32_t sw, uint32_t sh, uint32_t ow,
                       uint32_t oh, d2r_gdi_palette_order ord) {
    d2r_host_view v;
    if (!d2r_host_fit_view(p->w, p->h, (int)ow, (int)oh, &v)) return 0;
    for (int y = 0; y < p->h; y++)
        for (int x = 0; x < p->w; x++) {
            const uint8_t *px = p->rgb + ((size_t)y * p->w + x) * 3;
            uint32_t want = 0; /* black outside the view */
            if (x >= v.dst_x && x < v.dst_x + v.dst_w && y >= v.dst_y &&
                y < v.dst_y + v.dst_h) {
                uint32_t fx = (uint32_t)((int64_t)(x - v.dst_x) * ow / v.dst_w);
                uint32_t fy = (uint32_t)((int64_t)(y - v.dst_y) * oh / v.dst_h);
                uint32_t sx = (uint32_t)(((uint64_t)fx * sw) / ow);
                uint32_t sy = (uint32_t)(((uint64_t)fy * sh) / oh);
                want = want_color(vis_idx(sx, sy), ord);
            } else {
                want = 0xFF000000u;
            }
            uint8_t wr = (uint8_t)want, wg = (uint8_t)(want >> 8),
                    wb = (uint8_t)(want >> 16);
            if (px[0] != wr || px[1] != wg || px[2] != wb) return 0;
        }
    return 1;
}

typedef struct corrupt_src {
    int corrupt;
    uint8_t pal[D2R_GDI_PALETTE_BYTES];
} corrupt_src;
static int corrupt_source(void *user, d2r_gdi_present_info *out) {
    corrupt_src *c = user;
    if (!d2r_gdi_bridge_user32_source(c->pal, out)) return 0;
    if (c->corrupt) {
        out->bits_addr = 0x30000000u;     /* unmapped */
        out->present_seq += 1000u;        /* a "new" bad present */
    }
    return 1;
}

static int shot(d2r_sdl_video *v, const char *dir, const char *name, ppm *p) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    return d2r_sdl_video_save_screenshot(v, path) && ppm_load(path, p);
}

/* One window of win_w x win_h: bridge + real SDL backend + raw GDI. */
static int sdl_window_scenarios(const char *dir, int win_w, int win_h,
                                int exact) {
    char err[256];
    d2r_sdl_video *v = d2r_sdl_video_create("gdi-bridge-test", 30, 20, win_w,
                                            win_h, err, sizeof err);
    if (!v) { fprintf(stderr, "SDL window failed: %s\n", err); return 0; }
    if (!d2r_sdl_video_init_renderer(v, 0, err, sizeof err)) {
        fprintf(stderr, "SDL renderer failed: %s\n", err);
        d2r_sdl_video_destroy(v);
        return 0;
    }
    d2r_video_backend *vb = d2r_sdl_video_backend(v);
    corrupt_src cs;
    memset(&cs, 0, sizeof cs);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, corrupt_source, &cs);
    CHECK(b && d2r_gdi_bridge_install_backend(b, vb));
    fresh_shim();

    char tag[32];
    snprintf(tag, sizeof tag, "w%dx%d", win_w, win_h);
    char name[96];
    ppm p;

    /* (a) bottom-up DIB, padded stride (30 -> 32), BGR palette. */
    gdi_dib g;
    CHECK(gdi_make(&g, 30, 20, 0) && g.stride == 32);
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    snprintf(name, sizeof name, "%s_a_bottomup", tag);
    CHECK(shot(v, dir, name, &p));
    CHECK(p.w == win_w && p.h == win_h);
    CHECK(ppm_matches(&p, 30, 20, 30, 20, D2R_GDI_PAL_BGRX));
    if (exact) CHECK(p.w == 30 && p.h == 20);
    free(p.rgb);

    /* (b) palette entry rewrite + blit. */
    for (uint32_t i = 0; i < 256; i++) {
        uint8_t q[4];
        quad(i, q);
        q[0] = (uint8_t)~q[0];      /* distinct palette: invert blue */
        for (int k = 0; k < 4; k++)
            d2r_store8(g_mem, GS(0x900) + i * 4 + (uint32_t)k, q[k], 0);
    }
    CHECK(d2r_SetDIBColorTable(g_mem, g.dc, 0, 256, GS(0x900)) == 256);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    snprintf(name, sizeof name, "%s_b_palette", tag);
    CHECK(shot(v, dir, name, &p));
    int pal_ok = 1;
    {   /* expectation with inverted blue */
        for (int y = 0; y < p.h && pal_ok; y++)
            for (int x = 0; x < p.w; x++) {
                const uint8_t *px = p.rgb + ((size_t)y * p.w + x) * 3;
                d2r_host_view vw;
                d2r_host_fit_view(p.w, p.h, 30, 20, &vw);
                if (x < vw.dst_x || x >= vw.dst_x + vw.dst_w ||
                    y < vw.dst_y || y >= vw.dst_y + vw.dst_h) continue;
                uint32_t sx = (uint32_t)((x - vw.dst_x) * 30 / vw.dst_w);
                uint32_t sy = (uint32_t)((y - vw.dst_y) * 20 / vw.dst_h);
                uint8_t q[4];
                quad(vis_idx(sx, sy), q);
                if (px[0] != q[2] || px[1] != q[1] ||
                    px[2] != (uint8_t)~q[0]) { pal_ok = 0; break; }
            }
    }
    CHECK(pal_ok);
    free(p.rgb);
    gdi_destroy(&g);

    /* (c) top-down DIB, original palette. */
    CHECK(gdi_make(&g, 30, 20, 1));
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    snprintf(name, sizeof name, "%s_c_topdown", tag);
    CHECK(shot(v, dir, name, &p));
    CHECK(ppm_matches(&p, 30, 20, 30, 20, D2R_GDI_PAL_BGRX));
    ppm good = p;                      /* keep for the failure comparison */

    /* (d) frame failure: unmapped bits; the window must keep frame (c). */
    cs.corrupt = 1;
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_ERR_MEMORY);
    cs.corrupt = 0;
    snprintf(name, sizeof name, "%s_d_afterfail", tag);
    CHECK(shot(v, dir, name, &p));
    CHECK(p.w == good.w && p.h == good.h &&
          memcmp(p.rgb, good.rgb, (size_t)p.w * p.h * 3) == 0);
    free(p.rgb);
    free(good.rgb);
    d2r_gdi_bridge_stats st;
    d2r_gdi_bridge_get_stats(b, &st);
    CHECK(st.failed == 1 && st.presented == 3);
    /* recovery */
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);

    /* (e) swap bridge for an index-space resized one on the same backend. */
    d2r_gdi_bridge_destroy(b);          /* releases its surface first    */
    d2r_gdi_bridge *b2 = mk_bridge(D2R_GDI_PAL_BGRX, 20, 10, NULL, NULL);
    CHECK(b2 && d2r_gdi_bridge_install_backend(b2, vb));
    CHECK(gdi_blit(&g));
    CHECK(d2r_gdi_bridge_pump(b2) == D2R_GDI_BRIDGE_PRESENTED);
    snprintf(name, sizeof name, "%s_e_resize20x10", tag);
    CHECK(shot(v, dir, name, &p));
    CHECK(ppm_matches(&p, 30, 20, 20, 10, D2R_GDI_PAL_BGRX));
    free(p.rgb);

    /* (f) backend replacement: move b2 to a second SDL window without a
     * new blit, after the guest scribbled its bits; the second window
     * must show the last PRESENTED frame (e), not the scribble. */
    for (uint32_t i = 0; i < g.stride * g.h; i++)
        d2r_store8(g_mem, g.bits + i, 0, 0);
    d2r_sdl_video *v2 = d2r_sdl_video_create("gdi-bridge-test-2", 30, 20,
                                             win_w, win_h, err, sizeof err);
    CHECK(v2 != NULL);
    if (v2 && d2r_sdl_video_init_renderer(v2, 0, err, sizeof err)) {
        CHECK(d2r_gdi_bridge_install_backend(b2, d2r_sdl_video_backend(v2)));
        CHECK(d2r_gdi_bridge_pump(b2) == D2R_GDI_BRIDGE_PRESENTED);
        snprintf(name, sizeof name, "%s_f_replay", tag);
        CHECK(shot(v2, dir, name, &p));
        CHECK(ppm_matches(&p, 30, 20, 20, 10, D2R_GDI_PAL_BGRX));
        free(p.rgb);
        d2r_gdi_bridge_stats st2;
        d2r_gdi_bridge_get_stats(b2, &st2);
        CHECK(st2.replayed == 1);
        d2r_gdi_bridge_destroy(b2);      /* surface released through v2 */
        b2 = NULL;
        d2r_sdl_video_shutdown_renderer(v2);
    } else {
        fprintf(stderr, "SDL second window failed: %s\n", err);
        failures++;
    }
    if (v2) d2r_sdl_video_destroy(v2);
    gdi_destroy(&g);

    /* Teardown order matters: bridge (needs live backend) -> renderer. */
    d2r_gdi_bridge_destroy(b2);
    d2r_sdl_video_shutdown_renderer(v);
    d2r_sdl_video_destroy(v);
    return 1;
}

static int sdl_oracle(void) {
    const char *dir = getenv("D2R_GDI_BRIDGE_OUT");
    if (!dir || !*dir) dir = "build/claude-wave4/gdi_bridge";
    mkdir("build", 0777);
    mkdir("build/claude-wave4", 0777);
    mkdir(dir, 0777);
    setenv("SDL_VIDEO_DRIVER", "offscreen", 0);
    setenv("SDL_RENDER_DRIVER", "software", 0);
    printf("sdl oracle: out dir %s\n", dir);
    int ok = sdl_window_scenarios(dir, 30, 20, 1);      /* 1x exact       */
    if (ok) ok = sdl_window_scenarios(dir, 90, 60, 0);  /* 3x scale       */
    if (ok) ok = sdl_window_scenarios(dir, 100, 40, 0); /* letterbox bars */
    return ok;
}
#endif /* D2R_GDI_BRIDGE_TEST_SDL */

/* A palette-only replacement must not reuse a deleted, unconsumed screen
 * present's sequence. Reuse of object handles must not make it eligible. */
static void test_deleted_pending_present(void) {
    fresh_shim();
    mock m; mock_init(&m);
    d2r_gdi_bridge *b = mk_bridge(D2R_GDI_PAL_BGRX, 0, 0, NULL, NULL);
    CHECK(d2r_gdi_bridge_install_backend(b, &m.vb));
    gdi_dib a, z;
    CHECK(gdi_make(&a, 4, 2, 1));
    CHECK(gdi_blit(&a)); /* deliberately do not pump */
    uint32_t seq = d2r_gdi_last_present()->present_seq;
    gdi_destroy(&a);
    CHECK(d2r_gdi_last_present()->dib == 0);
    CHECK(gdi_make(&z, 7, 3, 1)); /* sets palette, no screen blit */
    CHECK(d2r_gdi_last_present()->dib == 0);
    CHECK(d2r_gdi_last_present()->present_seq == seq);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_IDLE);
    CHECK(m.presents == 0);
    CHECK(gdi_blit(&z));
    CHECK(d2r_gdi_last_present()->present_seq == seq + 1);
    CHECK(d2r_gdi_bridge_pump(b) == D2R_GDI_BRIDGE_PRESENTED);
    CHECK(m.presents == 1 && m.w == 7 && m.h == 3);
    d2r_gdi_bridge_destroy(b);
    mock_free(&m);
    gdi_destroy(&z);
}

int main(void) {
    g_mem = d2r_mem_reserve();
    if (!g_mem) {
        fprintf(stderr, "FAIL: d2r_mem_reserve unavailable\n");
        return 1;
    }
    d2r_mem_set_trap(g_mem, record_trap, NULL);
    CHECK(d2r_mem_map(g_mem, GUEST_BASE, GUEST_SPAN,
                      D2R_PROT_READ | D2R_PROT_WRITE) == 0);

    test_create_args();
    test_matrix();
    test_orientation_by_hand();
    test_resize_nearest();
    test_palette_policy();
    test_failures_and_guest_span();
    test_backend_failures_and_lifecycle();
    test_publish_policy();
    test_palette_copied_at_source();
    test_backend_replay();
    test_threaded_present();
    test_deleted_pending_present();
#ifdef D2R_GDI_BRIDGE_TEST_SDL
    if (!sdl_oracle()) {
        fprintf(stderr, "FAIL: SDL offscreen oracle could not run\n");
        failures++;
    } else {
        printf("sdl oracle: 3 window pairs x 6 scenarios checked\n");
    }
#endif
    CHECK(guest_traps == 0);

    d2r_user32_reset();
    d2r_user32_set_memory(NULL);
    d2r_mem_destroy(g_mem);

    if (failures == 0) {
        printf("gdi_host_bridge_test: all checks passed\n");
        return 0;
    }
    printf("gdi_host_bridge_test: %d FAILURES\n", failures);
    return 1;
}
