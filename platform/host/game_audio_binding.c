#include "game_audio_binding.h"
#include "sdl_audio.h"
#include <stdlib.h>

struct d2r_game_audio_binding {
    int registered, registration_failed, attached, sdl_ref, retiring;
};
static d2r_game_audio_binding *active;

int d2r_game_audio_merge_targets(const d2r_target *base, uint32_t count,
    d2r_target **out, uint32_t *out_count) {
    uint32_t n;
    const d2r_target *audio = d2r_dsound_targets(&n);
    if (!out || !out_count || *out || (count && !base) || count > UINT32_MAX-n)
        return -1;
    for (uint32_t i=0; i<count; ++i)
        if (!base[i].fn || (i && base[i-1].addr >= base[i].addr)) return -1;
    size_t total = (size_t)count+n;
    if (total > SIZE_MAX/sizeof(d2r_target)) return -1;
    d2r_target *merged = malloc(total*sizeof *merged);
    if (!merged) return -1;
    uint32_t i=0, j=0, k=0;
    while (i<count || j<n) {
        if (i<count && j<n && base[i].addr==audio[j].addr) {
            free(merged); return -1;
        }
        if (j==n || (i<count && base[i].addr<audio[j].addr)) merged[k++]=base[i++];
        else merged[k++]=audio[j++];
    }
    *out=merged; *out_count=k;
    return 0;
}
d2r_game_audio_binding *d2r_game_audio_init(d2r_memory *mem, d2r_dsound_mode mode) {
    if (active) return NULL;
    d2r_game_audio_binding *b=calloc(1,sizeof *b);
    if (!b) return NULL;
    if (d2r_dsound_init(mem,mode)) { free(b); return NULL; }
    active=b;
    return b;
}
int d2r_game_audio_register(d2r_game_audio_binding *b,
    d2r_game_audio_registration approval) {
    if (!b || b!=active || b->retiring || b->registered || b->registration_failed ||
        approval!=D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED) return -1;
    if (d2r_register_dsound_adapters()) { b->registration_failed=1; return -1; }
    b->registered=1;
    return 0;
}
int d2r_game_audio_attach(d2r_game_audio_binding *b,
    const d2r_dsound_output_hooks *hooks, void *user) {
    if (!b || b!=active || b->retiring || !b->registered || b->attached) return -1;
    if (d2r_dsound_output_open(hooks,user)) return -1;
    b->attached=1;
    return 0;
}
static void *sdl_open(void *user, d2r_dsound_output_render_fn render, void *ctx) {
    (void)user; return d2r_sdl_audio_open_renderer(render,ctx);
}
static int sdl_start(void *user, void *stream) {
    (void)user; return d2r_sdl_audio_start(stream);
}
static void sdl_close(void *user, void *stream) {
    (void)user; d2r_sdl_audio_close(stream);
}
int d2r_game_audio_attach_sdl(d2r_game_audio_binding *b) {
    static const d2r_dsound_output_hooks hooks={sdl_open,sdl_start,sdl_close};
    if (!b || b!=active || b->retiring || !b->registered || b->attached) return -1;
    /* Unlike d2r_sdl_audio_init, always acquire our own subsystem reference. */
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return -1;
    if (d2r_game_audio_attach(b,&hooks,NULL)) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO); return -1;
    }
    b->sdl_ref=1;
    return 0;
}
void d2r_game_audio_detach(d2r_game_audio_binding *b) {
    if (!b || b!=active) return;
    if (b->attached) { d2r_dsound_output_close(); b->attached=0; }
    if (b->sdl_ref) { SDL_QuitSubSystem(SDL_INIT_AUDIO); b->sdl_ref=0; }
}
int d2r_game_audio_try_close(d2r_game_audio_binding **binding) {
    if (!binding || !*binding) return 1;
    if (*binding!=active) return -1;
    d2r_game_audio_binding *b=*binding;
    b->retiring=1;
    d2r_game_audio_detach(b);
    if (!d2r_dsound_try_shutdown()) return 0;
    active=NULL; *binding=NULL; free(b);
    return 1;
}
void d2r_game_audio_close(d2r_game_audio_binding **binding) {
    (void)d2r_game_audio_try_close(binding);
}
