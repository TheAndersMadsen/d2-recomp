/* host_video.h — SDL3 implementation of the d2r video-driver backend.
 *
 * Implements exactly the vtable in d2r/video_driver.h (Mode A pipeline):
 *
 *   create_surface(w,h)  streaming SDL texture, w x h, SDL_PIXELFORMAT_
 *                        ABGR8888 — the SDL3 value-ordered format matching
 *                        our 0xAABBGGRR palette entries (see sdl_video.c).
 *   set_palette(pal)     256x1 palette texture upload (1 KB), kept honest
 *                        for Mode B; Mode A present does not sample it.
 *   upload_indices(...)  SDL_UpdateTexture of one dirty rect, sourced from
 *                        the 32-bit shadow (src32, pitch in pixels).
 *   present              clear -> draw texture into the letterbox view
 *                        (integer scale >=1x, fractional below) -> present.
 *
 * Threading: new session hosts create the window AND renderer on the main
 * thread and keep every backend call there. game_session.h supplies a CPU
 * capture backend for the guest thread. The legacy host_main demo still
 * creates its renderer on its worker; that path is not an iOS host.
 * Never concurrently access a renderer from multiple threads.
 */
#ifndef D2R_HOST_VIDEO_H
#define D2R_HOST_VIDEO_H

#include "host_input.h"
#include "d2r/video_driver.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_sdl_video d2r_sdl_video;
struct d2r_glide_backend;

/* Window half — MAIN THREAD: SDL_Init(SDL_INIT_VIDEO) + window + text
 * input. The RENDERER is created separately on the thread that will draw
 * (see d2r_sdl_video_init_renderer); session hosts use the main thread. On failure returns NULL with a message in err. */
d2r_sdl_video *d2r_sdl_video_create(const char *title, int game_w, int game_h,
                                    int win_w, int win_h,
                                    char *err, size_t errlen);

/* As above with window options. HIGH_DENSITY asks for a native-resolution
 * backing store (Retina). BORDERLESS drops the window decoration; on iOS,
 * where every window already covers the display, that is what hides the
 * status bar. (SDL's fullscreen flag is not used for this: it resizes the
 * window to the display mode, which is not the scene size on every device.)
 * d2r_sdl_video_create is this with flags 0. */
#define D2R_SDL_VIDEO_HIGH_DENSITY 1u
#define D2R_SDL_VIDEO_BORDERLESS   2u
d2r_sdl_video *d2r_sdl_video_create_ex(const char *title, int game_w, int game_h,
                                       int win_w, int win_h, unsigned flags,
                                       char *err, size_t errlen);

/* Renderer half — MAIN THREAD for session hosts, before any vtable call. Picks the default
 * platform renderer, falling back to "software" (headless boxes). vsync
 * requests SDL vsync. 1 on success. */
int d2r_sdl_video_init_renderer(d2r_sdl_video *v, int vsync,
                                char *err, size_t errlen);

/* Tear down textures + renderer on its owning thread (main for sessions).
 * d2r_sdl_video_destroy tolerates this having been called. */
void d2r_sdl_video_shutdown_renderer(d2r_sdl_video *v);
void d2r_sdl_video_destroy(d2r_sdl_video *v);

/* The vtable to hand to the recompiled game / demo. Calls after create
 * belong to the renderer owning thread (main for sessions). */
d2r_video_backend *d2r_sdl_video_backend(d2r_sdl_video *v);
/* Optional Mode B 8-bit indexed upload hook (NULL when destination uses Mode A). */
d2r_video_upload_indexed8_fn d2r_sdl_video_indexed8_fn(d2r_sdl_video *v);

/* Current letterbox view (main thread safe). */
void d2r_sdl_video_get_view(d2r_sdl_video *v, d2r_host_view *out);

/* Confine the image to a sub-rectangle of the window (window coordinates),
 * e.g. the area left over by on-screen controls and the safe area. Inside it
 * the image is aspect-fitted at any scale (no integer flooring) and drawn
 * with smooth pixel-art filtering when the scale is not a whole number. A
 * rectangle of the game's own shape, to within the pixel its rounding costs,
 * is filled exactly, so the caller can draw a frame around what it passed.
 * w <= 0 or h <= 0 restores the default: whole window, integer letterbox,
 * nearest sampling. Main thread; takes effect on the next view/present. */
void d2r_sdl_video_set_content_rect(d2r_sdl_video *v, int x, int y, int w, int h);

/* Show only a part of the game image (game pixels) in the content rect: the
 * zoom a touch host uses when a panel covers half the picture. Needs a
 * content rect; a rectangle that does not lie inside the image, or one that
 * is the whole image, shows everything. d2r_sdl_video_get_view then reports
 * where the WHOLE image would lie at the zoomed scale, so a window point
 * still maps to the game pixel under it. w <= 0 or h <= 0: the whole image.
 * Main thread; takes effect on the next view/present. */
void d2r_sdl_video_set_source_rect(d2r_sdl_video *v, int x, int y, int w, int h);

/* Size of the image the game shows now: the surface last presented. It
 * changes when the game changes resolution. 0 (and zeros) before the first
 * surface exists. */
int d2r_sdl_video_frame_size(d2r_sdl_video *v, int *w, int *h);

/* Called on the renderer's thread after the game image is drawn and before
 * the frame is shown: the place to draw controls over it with the same
 * renderer. NULL removes it. */
typedef void (*d2r_sdl_video_overlay)(void *user);
void d2r_sdl_video_set_overlay(d2r_sdl_video *v, d2r_sdl_video_overlay draw, void *user);

/* Show the last image again (rectangle, zoom or overlay changed and the game
 * has not drawn since). 1 when there was one to show. Renderer's thread. */
int d2r_sdl_video_redraw(d2r_sdl_video *v);

/* Inform the backend that the app is in the background (suppresses presents
 * and GPU drawable acquisitions) and drain all in-flight GPU work synchronously
 * before iOS snapshots or suspends the app. Main thread only. */
void d2r_sdl_video_set_background(d2r_sdl_video *v, int background);
void d2r_sdl_video_drain_gpu(d2r_sdl_video *v);

/* Visual preset selection (no-op on SDL fallback; active on Metal iOS). */
int d2r_sdl_video_set_preset(d2r_sdl_video *v, const char *name);
const char *d2r_sdl_video_cycle_preset(d2r_sdl_video *v);
const char *d2r_sdl_video_preset_name(const d2r_sdl_video *v);

/* Hardware Glide3 -> Metal bridge (NULL / 0 on pure SDL host). */
const struct d2r_glide_backend *d2r_sdl_video_glide_backend(d2r_sdl_video *v);
uint64_t d2r_sdl_video_glide_frames(const d2r_sdl_video *v);

/* Toggle windowed/fullscreen. MAIN THREAD ONLY (called through the input
 * pump's Alt+Enter hook). */
void d2r_sdl_video_toggle_fullscreen(d2r_sdl_video *v);

/* Read back the presented window and write a binary PPM (P6). Used for
 * headless verification with SDL_VIDEO_DRIVER=offscreen + software
 * renderer. Call from the renderer owning thread. 1 on success. */
int d2r_sdl_video_save_screenshot(d2r_sdl_video *v, const char *path);

/* Draw the last image again and hand back what the window then shows, read
 * before the frame goes to the screen: a renderer whose back buffer does not
 * survive being shown (Metal) has nothing to read afterwards. The caller
 * frees the pixels: *w x *h of them, four bytes each (R, G, B, A in memory
 * order), rows one after another from the top. NULL when there is no image
 * yet or it cannot be read. Renderer's thread. */
unsigned char *d2r_sdl_video_grab_rgba(d2r_sdl_video *v, int *w, int *h);

#ifdef __cplusplus
}
#endif
#endif /* D2R_HOST_VIDEO_H */
