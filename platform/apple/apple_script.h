#ifndef D2R_APPLE_SCRIPT_H
#define D2R_APPLE_SCRIPT_H
/* Scripted input for the app shell: a text file of timed touches, control
 * presses and screenshots, played into the control layer (apple_play.h) as if
 * fingers made them. It is how the touch controls are checked against the
 * running game without a device (d2r-playhost --script FILE, or
 * D2R_PLAY_SCRIPT=FILE; see platform/apple/README.md for the commands).
 * Pure C: the host supplies time and the few things that need SDL. */
#include "apple_play.h"
#include <stddef.h>

typedef struct d2r_apple_script_host {
    void *user;
    void (*screenshot)(void *user, const char *path);
    void (*key)(void *user, unsigned vk, int down);  /* a key of the keyboard */
    void (*quit)(void *user, int failed);
    /* A controller the host has plugged in for the script (d2r-playhost with
     * D2R_VIRTUAL_PAD=1): `pad` and `sticks` then go through it, so that the
     * whole path from SDL is run. NULL: they go to the control layer. */
    void (*pad)(void *user, d2r_apple_pad_button button, int down);
    void (*sticks)(void *user, float lx, float ly, float rx, float ry);
} d2r_apple_script_host;

typedef struct d2r_apple_script d2r_apple_script;

/* NULL when the file cannot be read. `play` and `host` outlive the script. */
d2r_apple_script *d2r_apple_script_open(const char *path, d2r_apple_play *play,
                                        const d2r_apple_script_host *host);
/* Run every line that is due. Call once per main-loop pass, before the
 * control layer's tick. Returns 0 once the script has ended. */
int d2r_apple_script_tick(d2r_apple_script *script, uint64_t now_ms);
/* What the control layer sees and holds, on one line without a newline (the
 * text of the `log` command). Returns `out`. */
const char *d2r_apple_script_describe(const d2r_apple_play *play, char *out, size_t size);
/* A `until` that ran out of time, or a line that made no sense. */
int d2r_apple_script_failed(const d2r_apple_script *script);
void d2r_apple_script_close(d2r_apple_script *script);
#endif
