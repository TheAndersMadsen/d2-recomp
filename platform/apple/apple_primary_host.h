/* Explicit opt-in ownership bridge; no application activation. */
#ifndef D2R_APPLE_PRIMARY_HOST_H
#define D2R_APPLE_PRIMARY_HOST_H
#include "apple_resources.h"
#include "game_primary_host.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct d2r_apple_primary_host d2r_apple_primary_host;
/* Creator-thread only, externally serialized, including legacy globals.
 * Caller establishes quiescence BEFORE this call: stop admission, join users,
 * unbind TEBs and clear CPU/dispatcher/raw borrows. No quiescence is inferred.
 * Source must be the original stable prepared resource owner. Output slot and
 * diagnostic/result storage must be disjoint from source and each other.
 * All game_primary_host contracts apply: verified PE/closure identity, closed
 * authored-only admission, initialized unattached input and contexts surviving
 * destroy. This bridge neither certifies arbitrary code nor enables a launcher.
 *
 * *out must be NULL. Failure before move leaves source and *out unchanged.
 * Once move succeeds source is EMPTY and *out ALWAYS retains sole authority,
 * even when prepare returns 0: either raw arena + attached image (host refused
 * acquisition) or the returned host (post-acquisition failure). Abort/retry,
 * then destroy that owner. No handles escape. Never separately free the image.
 * Success returns 1, ready for explicit start or abort. No guest runs here.
 * No reprepare of a retained owner: abort/destroy then use fresh resources. */
int d2r_apple_primary_host_prepare(d2r_apple_primary_host **out,
    d2r_apple_resources *source, const d2r_game_launch_spec *spec,
    const d2r_video_backend *destination, uint32_t max_pixels,
    d2r_apple_lifecycle *lifecycle, d2r_apple_user32_input *input,
    char *error, size_t capacity);
int d2r_apple_primary_host_start(d2r_apple_primary_host *);
int d2r_apple_primary_host_stop(d2r_apple_primary_host *, uint32_t code);
/* Host result/return semantics pass through unchanged; invalid use returns -1.
 * Raw abort returns 1 or -2 (retained cleanup retry), never a run snapshot.
 * Abort permanently prevents starting an unstarted owner. Started hosts must
 * stop/poll instead. Neither destroy nor abort forces cleanup of a live worker. */
int d2r_apple_primary_host_poll(d2r_apple_primary_host *, int present,
    d2r_game_primary_host_result *, char *error, size_t capacity);
int d2r_apple_primary_host_abort_unstarted(d2r_apple_primary_host *,
    d2r_game_primary_host_result *, char *error, size_t capacity);
/* Complete owners only. Refusal retains *owner; success frees and clears it.
 * NULL slot rejected; empty slot succeeds. Borrowed aliases expire on success. */
int d2r_apple_primary_host_destroy(d2r_apple_primary_host **owner,
    d2r_game_primary_host_result *);
#ifdef __cplusplus
}
#endif
#endif
