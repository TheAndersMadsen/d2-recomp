/* gdi_host_bridge.h — present bridge: accepted d2r_gdi_present_info (the
 * facts the USER32/GDI shim publishes when the lifted GDI backend
 * StretchBlts its 8-bit DIB) -> a d2r_video_backend (the SDL3 host backend
 * in platform/host/sdl_video.c, or any other vtable).
 *
 * Per accepted present (d2r_gdi_bridge_pump):
 *   1. snapshot the info (source callback; default = the user32 shim's
 *      locked d2r_gdi_present_snapshot) and copy its palette at once
 *   2. validate it against the guest address space: 8 bpp, dimensions,
 *      stride, and the whole indexed span via d2r_mem_host_ptr (mapped +
 *      readable). The guest address is never turned into a host pointer
 *      unchecked.
 *   3. gather the rows into a bridge-owned, tightly packed TOP-DOWN index
 *      surface: bottom-up DIBs are flipped, stride padding is skipped, and
 *      an optional nearest-neighbour index-space resize (out_w/out_h) maps
 *      each destination pixel to ONE source index (no colour blending).
 *   4. convert the 256 RGBQUADs (B,G,R,rsv — or R,G,B,x when configured)
 *      into a d2r_palette (0xAABBGGRR, alpha forced to 0xFF)
 *   5. backend: create_surface (only when the size changed) ->
 *      set_palette -> palette LUT -> upload_indices(full frame) -> present
 *
 * Present policy: only a new present_seq (the shim bumps it for a
 * StretchBlt of an 8bpp DIB into a window/screen DC) draws.
 * SetDIBColorTable alone bumps palette_version but does not repaint; the
 * next blit reads the then-current palette. A source with dib == 0 (the
 * DIB was deleted) is idle and the last frame stays on screen.
 *
 * Backend replacement: the bridge keeps the last presented frame (indices
 * already converted + its palette). Installing a backend while a frame is
 * staged makes the next pump that has no new present_seq repaint that
 * frame on the new backend (stats.replayed); a new present_seq pending at
 * install time is drawn instead. Guest memory is not re-read for a replay.
 *
 * Threading: the bridge is single-threaded and not internally locked. Call
 * d2r_gdi_bridge_pump and install_backend on the thread that owns the
 * backend's renderer (the game thread in today's host_main.c; the main
 * thread on a host that renders there). The default source copies the
 * present info and palette under the shim's present lock, so the record
 * itself is consistent from any thread. The guest PIXELS are not
 * synchronized: pumping on another thread while the guest draws can show
 * a partly drawn frame. The supported default is therefore still pumping
 * on the guest (GDI) thread or while it is quiesced; this is not a
 * blanket thread-safety claim.
 *
 * Failures never touch the previously presented frame or the staged copy
 * of it: a rejected frame returns a negative d2r_gdi_bridge_status,
 * increments the failure counter and consumes that present_seq (no retry
 * storm on the same bad info).
 */
#ifndef D2R_GDI_HOST_BRIDGE_H
#define D2R_GDI_HOST_BRIDGE_H

#include "d2r/address_space.h"
#include "d2r/user32shim.h"
#include "d2r/video_driver.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_GDI_BRIDGE_MAX_DIM 16384u

typedef enum d2r_gdi_bridge_status {
    D2R_GDI_BRIDGE_PRESENTED     = 1,   /* one frame drawn + presented   */
    D2R_GDI_BRIDGE_IDLE          = 0,   /* nothing new / no source / no backend */
    D2R_GDI_BRIDGE_ERR_ARGS      = -1,
    D2R_GDI_BRIDGE_ERR_GEOMETRY  = -2,  /* dims/stride/palette invalid    */
    D2R_GDI_BRIDGE_ERR_MEMORY    = -3,  /* guest span unmapped/unreadable */
    D2R_GDI_BRIDGE_ERR_BACKEND   = -4,  /* create_surface failed          */
    D2R_GDI_BRIDGE_ERR_NOMEM     = -5
} d2r_gdi_bridge_status;

typedef enum d2r_gdi_palette_order {
    D2R_GDI_PAL_BGRX = 0, /* RGBQUAD: byte0=B, byte1=G, byte2=R (default) */
    D2R_GDI_PAL_RGBX = 1  /* byte0=R, byte1=G, byte2=B                    */
} d2r_gdi_palette_order;

/* Fills *out with the present info; out->palette points at 256 RGBQUADs
 * (1024 bytes) in persistent storage, valid and unchanged until the next
 * source or backend callback (or until pump returns). The bridge copies
 * them just after source return, before validation or any backend call.
 * Do not return a pointer to a callback-local stack array. A source whose
 * palette can change on another thread must copy it under its own lock
 * into persistent caller-owned storage (as the default source does).
 * out->bpp must be 8 for the frame to be accepted.
 * Returns 1 when a source exists. */
typedef int (*d2r_gdi_present_source_fn)(void *user,
                                         d2r_gdi_present_info *out);

typedef struct d2r_gdi_bridge_config {
    d2r_memory               *mem;      /* guest space (required)        */
    d2r_gdi_present_source_fn source;   /* NULL = user32 shim            */
    void                     *source_user;
    d2r_gdi_palette_order     palette_order;
    uint32_t                  out_w, out_h; /* 0 = native size; both or none */
} d2r_gdi_bridge_config;

typedef struct d2r_gdi_bridge_stats {
    uint32_t presented;       /* frames pushed to the backend           */
    uint32_t failed;          /* rejected frames                        */
    uint32_t surfaces_created;
    uint32_t surfaces_destroyed;
    uint32_t last_seq;        /* last present_seq consumed              */
    uint32_t last_palette_version;
    uint32_t replayed;        /* last frame repainted on a new backend  */
    int      last_status;     /* d2r_gdi_bridge_status of the last pump */
} d2r_gdi_bridge_stats;

typedef struct d2r_gdi_bridge d2r_gdi_bridge;

d2r_gdi_bridge *d2r_gdi_bridge_create(const d2r_gdi_bridge_config *cfg);
/* Releases the backend surface (through the installed backend) and every
 * host allocation. Safe on NULL. */
void d2r_gdi_bridge_destroy(d2r_gdi_bridge *b);

/* Explicit backend installation. Installing replaces any previous backend
 * after destroying the surface the bridge created on it (through the OLD
 * backend, so it must still be alive). The pending present_seq is NOT
 * consumed by installation: a frame pending at swap time draws on the new
 * backend; otherwise the last presented frame is replayed there on the
 * next pump (see "Backend replacement"). Passing NULL uninstalls. Returns
 * 1 on success, 0 (nothing changed) for NULL b or an incomplete vtable. */
int d2r_gdi_bridge_install_backend(d2r_gdi_bridge *b,
                                   d2r_video_backend *vb);

/* One poll+draw step; see status enum. */
d2r_gdi_bridge_status d2r_gdi_bridge_pump(d2r_gdi_bridge *b);

void d2r_gdi_bridge_get_stats(const d2r_gdi_bridge *b,
                              d2r_gdi_bridge_stats *out);

/* Default source: d2r_gdi_present_snapshot() with the palette copied into
 * `user`, which must point at D2R_GDI_PALETTE_BYTES writable bytes (the
 * bridge passes its own buffer). Returns 0 for NULL user/out. */
int d2r_gdi_bridge_user32_source(void *user, d2r_gdi_present_info *out);

const char *d2r_gdi_bridge_status_name(int status);

#ifdef __cplusplus
}
#endif
#endif /* D2R_GDI_HOST_BRIDGE_H */
