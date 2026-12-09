/* d2r/sdl_audio.h — SDL3 output backend for the d2r mixer.
 *
 * Pulls d2r_mixer_render from an SDL3 audio-device stream callback:
 * the device format is fixed at D2R_MIXER_RATE / D2R_MIXER_CHANNELS /
 * float32, so the mixer's deterministic render path is what the hardware
 * consumes (SDL converts to the device's real format if it differs).
 *
 * Threading: SDL invokes the callback on its own audio thread; the game
 * thread uses the mixer control API concurrently, which is what the mixer
 * lock is for. The host owns no extra synchronization here.
 */
#ifndef D2R_SDL_AUDIO_H
#define D2R_SDL_AUDIO_H

#include <SDL3/SDL.h>
#include "d2r/mixer.h"

/* SDL_Init(SDL_INIT_AUDIO); safe to call more than once. 0 on success. */
int d2r_sdl_audio_init(void);

/* Generic render source: fill out[] with `frames` interleaved stereo
 * float frames at D2R_MIXER_RATE (called on SDL's audio thread). */
typedef void (*d2r_sdl_audio_render_fn)(void *user, float *out,
                                        uint32_t frames);

/* Open the default playback device fed by an arbitrary render function.
 * The stream starts PAUSED. Returns NULL on failure (SDL_GetError). */
SDL_AudioStream *d2r_sdl_audio_open_renderer(d2r_sdl_audio_render_fn fn,
                                             void *user);

/* Convenience: a stream pulling d2r_mixer_render from `mixer`. */
SDL_AudioStream *d2r_sdl_audio_open(d2r_mixer *mixer);

/* Generic renderer: SDL's audio thread calls fn(user, out, frames) for
 * interleaved stereo float at D2R_MIXER_RATE; fn must fill all `frames`
 * (write silence when idle). Used by the DirectSound adapter, which
 * advances its own buffer cursors and submits to a mixer per block
 * instead of exposing the mixer directly. Starts PAUSED; NULL on failure. */
typedef void (*d2r_sdl_audio_render_fn)(void *user, float *out,
                                        uint32_t frames);
SDL_AudioStream *d2r_sdl_audio_open_renderer(d2r_sdl_audio_render_fn fn,
                                             void *user);

int d2r_sdl_audio_start(SDL_AudioStream *stream);
void d2r_sdl_audio_set_paused(SDL_AudioStream *stream, int paused);
void d2r_sdl_audio_close(SDL_AudioStream *stream);
/* SDL_QuitSubSystem(SDL_INIT_AUDIO); call after closing all streams. */
void d2r_sdl_audio_quit(void);

#ifdef D2R_SOUND_CLI
/* Optional build/d2r_sound entry point (NOT implemented yet; nothing in
 * the supported targets defines D2R_SOUND_CLI, so this stays inert).
 * Returns process exit code. See docs/reversing/MIXER.md. */
int d2r_sound_main(int argc, char **argv);
#endif

#endif /* D2R_SDL_AUDIO_H */
