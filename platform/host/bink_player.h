/* bink_player.h — Streaming Bink (.bik) playback provider for Diablo II 1.14d.
 *
 * Streams directly from open Win32 handles (d2video.mpq / d2xvideo.mpq subfiles)
 * via d2r_file_dup_slice + POSIX pread() without copying the archive tail into
 * RAM, pushes resampled 48 kHz stereo S16 audio to d2r_dsound_aux_push_s16(),
 * and handles monotonic pacing + iOS background/suspend gap clamping. */
#ifndef D2R_BINK_PLAYER_H
#define D2R_BINK_PLAYER_H

#include "d2r/audio_stub_adapters.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_bink_player d2r_bink_player;

d2r_bink_player *d2r_bink_player_create(void);
void d2r_bink_player_destroy(d2r_bink_player *player);

/* Populates a d2r_bink_playback callback table bound to `player`. */
void d2r_bink_player_get_callbacks(d2r_bink_player *player,
                                   d2r_bink_playback *out);

/* Optional deterministic monotonic clock override (primarily for tests). */
void d2r_bink_player_set_clock(d2r_bink_player *player,
                               uint64_t (*now_ns_fn)(void *user),
                               void *user);

#ifdef __cplusplus
}
#endif
#endif /* D2R_BINK_PLAYER_H */
