#include "apple_audio.h"
#include "sdl_audio.h"

static void *open_output(void *user, d2r_dsound_output_render_fn render,
                         void *render_user) {
    (void)user;
    return d2r_sdl_audio_open_renderer(render, render_user);
}
static void pause_output(void *user, void *stream, int paused) {
    (void)user;
    d2r_sdl_audio_set_paused(stream, paused);
}
static int start_output(void *user, void *stream) {
    (void)user;
    int rc = d2r_sdl_audio_start(stream);
    if (rc == 0) d2r_dsound_output_set_pause_hook(stream, pause_output);
    return rc;
}
static void close_output(void *user, void *stream) {
    (void)user;
    d2r_sdl_audio_close(stream);
}
const d2r_dsound_output_hooks *d2r_apple_audio_sdl_hooks(void) {
    static const d2r_dsound_output_hooks hooks = {
        open_output, start_output, close_output
    };
    return &hooks;
}
