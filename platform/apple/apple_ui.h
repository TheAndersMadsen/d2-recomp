#ifndef D2R_APPLE_UI_H
#define D2R_APPLE_UI_H
/* Window-level glue for the app shell. It tells the control layer
 * (apple_play.h) what the window is like, and puts what that layer decides
 * on screen: the picture's rectangle and zoom go to the video backend, the
 * controls to the native overlay, or, on hosts without one, onto the frame
 * with the renderer. It also keeps the on-screen keyboard off the picture.
 * Main thread only. SDL calls live in apple_ui.c so app_main.c stays a thin
 * shell. */
#include "apple_layout.h"
#include "apple_platform.h"
#include "apple_play.h"
#include "host_video.h"

typedef struct d2r_apple_ui {
    struct SDL_Window *window;
    d2r_sdl_video *video;
    d2r_apple_platform *platform;   /* optional; shown the controls */
    d2r_apple_play *play;
    int pads_wanted;                /* this host shows touch controls while playing */
    int force_touch;                /* -1 auto, 0 forced off, 1 forced on */
    int hw_pointer_seen;            /* indirect/hardware pointer active on touch OS */
    int keyboard;
    int applied;                    /* `serial` and `picture` are what is on screen */
    uint32_t serial;
    d2r_apple_rect picture, crop;
    int native;                     /* the platform draws the controls */
    int undrawn;                    /* nobody draws them (D2R_TOUCH_UI=2) */
    int stale;                      /* the frame on screen is older than the controls */
    int drawn;                      /* controls were drawn on that frame */
} d2r_apple_ui;

/* Window options for d2r_sdl_video_create_ex on this host (high density
 * everywhere, no status bar on iOS); also sets the hints that have to be in
 * place before the window exists. */
unsigned d2r_apple_ui_window_flags(void);
void d2r_apple_ui_init(d2r_apple_ui *ui, struct SDL_Window *window, d2r_sdl_video *video,
                       d2r_apple_play *play);
void d2r_apple_ui_attach(d2r_apple_ui *ui, d2r_apple_platform *platform);
/* Refresh whether this host should show touch controls (0 = PC mode, 1 = touch UI).
 * On macOS/desktop this stays 0 unless D2R_TOUCH_UI forces otherwise; on iOS/iPadOS
 * it switches to PC mode when both a hardware keyboard and mouse/trackpad are present.
 * Returns 1 when ui->pads_wanted changed. */
int d2r_apple_ui_refresh_input_mode(d2r_apple_ui *ui, int mouse_event, int direct_touch);
/* Tell the control layer about the window, its safe area, the size of the
 * game's image and whether a game is running (`playing`), then apply what it
 * shows. Call before events are mapped. */
void d2r_apple_ui_update(d2r_apple_ui *ui, int playing);
/* Put the control layer's current picture and controls on screen if they
 * changed since the last call. Returns 1 when the frame on screen is now out
 * of date and no native overlay covers that: the caller shows a frame
 * (d2r_apple_ui_show) unless the game is about to. */
int d2r_apple_ui_apply(d2r_apple_ui *ui);
/* Show the last game image again with the current controls over it. */
void d2r_apple_ui_show(d2r_apple_ui *ui);
/* Show or hide the on-screen keyboard. The game image is declared as the
 * text area so SDL slides the view up instead of covering it. */
void d2r_apple_ui_keyboard(d2r_apple_ui *ui, int visible);
/* Idle screen for hosts without a native status panel: title and message,
 * sized for the display density. Presents the frame. */
void d2r_apple_ui_draw_idle(d2r_apple_ui *ui, const char *title, const char *message);
#endif
