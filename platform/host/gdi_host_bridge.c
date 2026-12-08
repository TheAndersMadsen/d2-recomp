/* gdi_host_bridge.c — see gdi_host_bridge.h for the pipeline + contracts. */
#include "gdi_host_bridge.h"

#include <stdlib.h>
#include <string.h>

/* Largest frame the bridge will stage (index + 32-bit shadow). */
#define D2R_GDI_BRIDGE_MAX_PIXELS (1u << 26)

struct d2r_gdi_bridge {
    d2r_gdi_bridge_config cfg;
    d2r_video_backend    *vb;
    int                   handle;       /* surface on vb, 0 = none        */
    uint32_t              surf_w, surf_h;

    /* Last presented frame, kept so a newly installed backend can be
     * repainted without re-reading guest memory. */
    uint8_t              *indices;      /* staged top-down frame          */
    uint32_t             *shadow32;
    size_t                stage_px;
    uint32_t              frame_w, frame_h; /* 0 = no frame staged        */
    d2r_palette           frame_pal;
    int                   replay;       /* repaint frame on the new vb    */

    uint8_t               src_pal[D2R_GDI_PALETTE_BYTES]; /* source copy  */
    uint8_t               pal_copy[D2R_GDI_PALETTE_BYTES];

    d2r_gdi_bridge_stats  stats;
};

const char *d2r_gdi_bridge_status_name(int status) {
    switch (status) {
    case D2R_GDI_BRIDGE_PRESENTED:    return "presented";
    case D2R_GDI_BRIDGE_IDLE:         return "idle";
    case D2R_GDI_BRIDGE_ERR_ARGS:     return "bad-args";
    case D2R_GDI_BRIDGE_ERR_GEOMETRY: return "bad-geometry";
    case D2R_GDI_BRIDGE_ERR_MEMORY:   return "guest-memory";
    case D2R_GDI_BRIDGE_ERR_BACKEND:  return "backend";
    case D2R_GDI_BRIDGE_ERR_NOMEM:    return "out-of-memory";
    default:                          return "unknown";
    }
}

int d2r_gdi_bridge_user32_source(void *user, d2r_gdi_present_info *out) {
    if (!user || !out) return 0;
    return d2r_gdi_present_snapshot(out, user);
}

d2r_gdi_bridge *d2r_gdi_bridge_create(const d2r_gdi_bridge_config *cfg) {
    if (!cfg || !cfg->mem) return NULL;
    if ((cfg->out_w == 0) != (cfg->out_h == 0)) return NULL;
    if (cfg->out_w > D2R_GDI_BRIDGE_MAX_DIM ||
        cfg->out_h > D2R_GDI_BRIDGE_MAX_DIM) return NULL;
    if ((uint64_t)cfg->out_w * cfg->out_h > D2R_GDI_BRIDGE_MAX_PIXELS)
        return NULL;
    if (cfg->palette_order != D2R_GDI_PAL_BGRX &&
        cfg->palette_order != D2R_GDI_PAL_RGBX) return NULL;
    d2r_gdi_bridge *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->cfg = *cfg;
    if (!b->cfg.source) {
        b->cfg.source = d2r_gdi_bridge_user32_source;
        b->cfg.source_user = b->src_pal;
    }
    return b;
}

static void release_surface(d2r_gdi_bridge *b) {
    if (b->vb && b->handle && b->vb->destroy_surface) {
        b->vb->destroy_surface(b->vb->ctx, b->handle);
        b->stats.surfaces_destroyed++;
    }
    b->handle = 0;
    b->surf_w = b->surf_h = 0;
}

int d2r_gdi_bridge_install_backend(d2r_gdi_bridge *b, d2r_video_backend *vb) {
    if (!b) return 0;
    if (vb && (!vb->create_surface || !vb->destroy_surface ||
               !vb->set_palette || !vb->upload_indices || !vb->present))
        return 0;
    release_surface(b);
    b->vb = vb;
    b->replay = vb != NULL && b->frame_w != 0;
    return 1;
}

void d2r_gdi_bridge_destroy(d2r_gdi_bridge *b) {
    if (!b) return;
    release_surface(b);
    free(b->indices);
    free(b->shadow32);
    free(b);
}

void d2r_gdi_bridge_get_stats(const d2r_gdi_bridge *b,
                              d2r_gdi_bridge_stats *out) {
    if (!b || !out) return;
    *out = b->stats;
}

static d2r_gdi_bridge_status fail(d2r_gdi_bridge *b, d2r_gdi_bridge_status st,
                                  uint32_t seq, uint32_t pver) {
    b->stats.failed++;
    b->stats.last_seq = seq;
    b->stats.last_palette_version = pver;
    b->stats.last_status = st;
    return st;
}

/* Gather guest rows -> idx (top-down, tightly packed ow x oh). The guest
 * span was validated by the caller; `src` points at bits_addr. */
static void gather(uint8_t *idx, const uint8_t *src,
                   const d2r_gdi_present_info *pi, uint32_t ow, uint32_t oh) {
    uint32_t sw = (uint32_t)pi->width, sh = (uint32_t)pi->height;
    for (uint32_t y = 0; y < oh; y++) {
        uint32_t sy = ow == sw && oh == sh
                          ? y : (uint32_t)(((uint64_t)y * sh) / oh);
        uint32_t row = pi->top_down ? sy : sh - 1u - sy;
        const uint8_t *srow = src + (size_t)row * pi->stride;
        uint8_t *drow = idx + (size_t)y * ow;
        if (ow == sw) {
            memcpy(drow, srow, ow);
        } else {
            for (uint32_t x = 0; x < ow; x++)
                drow[x] = srow[((uint64_t)x * sw) / ow];
        }
    }
}

static void build_palette(const d2r_gdi_bridge *b, const uint8_t *quads,
                          d2r_palette *pal) {
    for (uint32_t i = 0; i < 256; i++) {
        const uint8_t *q = quads + i * 4;
        uint8_t r = b->cfg.palette_order == D2R_GDI_PAL_BGRX ? q[2] : q[0];
        uint8_t g = q[1];
        uint8_t bl = b->cfg.palette_order == D2R_GDI_PAL_BGRX ? q[0] : q[2];
        pal->c[i] = d2r_rgba_pack(r, g, bl, 0xFF);
    }
}

/* Upload + present the staged frame on the current surface. */
static void draw_stage(d2r_gdi_bridge *b) {
    d2r_rect full = { 0, 0, b->frame_w, b->frame_h };
    b->vb->set_palette(b->vb->ctx, &b->frame_pal);
    b->vb->upload_indices(b->vb->ctx, b->handle, b->shadow32, b->frame_w,
                          &full);
    b->vb->present(b->vb->ctx, b->handle);
}

/* Make b->handle a w x h surface; on failure the old surface stays. */
static int ensure_surface(d2r_gdi_bridge *b, uint32_t w, uint32_t h) {
    if (b->handle && b->surf_w == w && b->surf_h == h) return 1;
    int nh = b->vb->create_surface(b->vb->ctx, w, h);
    if (nh <= 0) return 0;
    b->stats.surfaces_created++;
    if (b->handle) {
        b->vb->destroy_surface(b->vb->ctx, b->handle);
        b->stats.surfaces_destroyed++;
    }
    b->handle = nh;
    b->surf_w = w;
    b->surf_h = h;
    return 1;
}

/* Repaint the last presented frame on a newly installed backend. */
static d2r_gdi_bridge_status replay(d2r_gdi_bridge *b) {
    b->replay = 0;
    if (!ensure_surface(b, b->frame_w, b->frame_h)) {
        b->stats.failed++;
        b->stats.last_status = D2R_GDI_BRIDGE_ERR_BACKEND;
        return D2R_GDI_BRIDGE_ERR_BACKEND;
    }
    draw_stage(b);
    b->stats.presented++;
    b->stats.replayed++;
    b->stats.last_status = D2R_GDI_BRIDGE_PRESENTED;
    return D2R_GDI_BRIDGE_PRESENTED;
}

d2r_gdi_bridge_status d2r_gdi_bridge_pump(d2r_gdi_bridge *b) {
    if (!b) return D2R_GDI_BRIDGE_ERR_ARGS;
    d2r_gdi_present_info pi;
    memset(&pi, 0, sizeof pi);
    b->stats.last_status = D2R_GDI_BRIDGE_IDLE;
    if (!b->vb) return D2R_GDI_BRIDGE_IDLE;
    int have = b->cfg.source(b->cfg.source_user, &pi);
    /* The source's palette remains valid until the next source call: copy it
     * before anything else can run. */
    if (have && pi.palette) {
        if (pi.palette != b->pal_copy)
            memcpy(b->pal_copy, pi.palette, sizeof b->pal_copy);
        pi.palette = b->pal_copy;
    }
    if (!have || pi.dib == 0 || pi.present_seq == b->stats.last_seq)
        return b->replay ? replay(b) : D2R_GDI_BRIDGE_IDLE;

    uint32_t seq = pi.present_seq, pver = pi.palette_version;

    if (pi.bpp != 8 || pi.width <= 0 || pi.height <= 0 ||
        (uint32_t)pi.width > D2R_GDI_BRIDGE_MAX_DIM ||
        (uint32_t)pi.height > D2R_GDI_BRIDGE_MAX_DIM ||
        pi.stride < (uint32_t)pi.width || !pi.palette)
        return fail(b, D2R_GDI_BRIDGE_ERR_GEOMETRY, seq, pver);

    uint32_t ow = b->cfg.out_w ? b->cfg.out_w : (uint32_t)pi.width;
    uint32_t oh = b->cfg.out_h ? b->cfg.out_h : (uint32_t)pi.height;
    if ((uint64_t)ow * oh > D2R_GDI_BRIDGE_MAX_PIXELS ||
        (uint64_t)pi.width * (uint32_t)pi.height > D2R_GDI_BRIDGE_MAX_PIXELS)
        return fail(b, D2R_GDI_BRIDGE_ERR_GEOMETRY, seq, pver);

    /* Last row only needs `width` bytes; stride padding past it may be
     * unmapped. */
    uint64_t span = (uint64_t)(pi.height - 1) * pi.stride + (uint32_t)pi.width;
    if (span > 0xFFFFFFFFull ||
        (uint64_t)pi.bits_addr + span > 0x100000000ull)
        return fail(b, D2R_GDI_BRIDGE_ERR_MEMORY, seq, pver);
    const uint8_t *src = d2r_mem_host_ptr(b->cfg.mem, pi.bits_addr,
                                          (uint32_t)span);
    if (!src)
        return fail(b, D2R_GDI_BRIDGE_ERR_MEMORY, seq, pver);

    /* Nothing below touches the staged (last presented) frame or the
     * backend until every step that can fail has succeeded. */
    size_t px = (size_t)ow * oh;
    uint8_t *idx = b->indices;
    uint32_t *sh32 = b->shadow32;
    if (b->stage_px != px) {
        idx = malloc(px);
        sh32 = malloc(px * sizeof *sh32);
        if (!idx || !sh32) {
            free(idx);
            free(sh32);
            return fail(b, D2R_GDI_BRIDGE_ERR_NOMEM, seq, pver);
        }
    }
    if (!ensure_surface(b, ow, oh)) {
        if (idx != b->indices) {
            free(idx);
            free(sh32);
        }
        return fail(b, D2R_GDI_BRIDGE_ERR_BACKEND, seq, pver);
    }
    if (idx != b->indices) {
        free(b->indices);
        free(b->shadow32);
        b->indices = idx;
        b->shadow32 = sh32;
        b->stage_px = px;
    }

    gather(b->indices, src, &pi, ow, oh);
    build_palette(b, pi.palette, &b->frame_pal);
    d2r_surface surf;
    d2r_surface_init(&surf, ow, oh, ow, b->indices);
    d2r_rect full = { 0, 0, ow, oh };
    d2r_palette_apply_rect(&b->frame_pal, &surf, b->shadow32, ow, &full);
    b->frame_w = ow;
    b->frame_h = oh;
    b->replay = 0;
    draw_stage(b);

    b->stats.presented++;
    b->stats.last_seq = seq;
    b->stats.last_palette_version = pver;
    b->stats.last_status = D2R_GDI_BRIDGE_PRESENTED;
    return D2R_GDI_BRIDGE_PRESENTED;
}
