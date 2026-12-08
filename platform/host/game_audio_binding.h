/* Opt-in host ownership of the process-global DirectSound adapter. */
#ifndef D2R_GAME_AUDIO_BINDING_H
#define D2R_GAME_AUDIO_BINDING_H
#include "d2r/dsound_adapters.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_game_audio_binding d2r_game_audio_binding;
typedef enum d2r_game_audio_registration {
    D2R_GAME_AUDIO_REGISTRATION_UNDECIDED = 0,
    D2R_GAME_AUDIO_REPLACE_DSOUND_APPROVED = 1
} d2r_game_audio_registration;

/* Allocate a sorted union of base + audio COM targets, without installing it.
 * Reject unsorted/duplicate/null-function entries and any address collision.
 * On failure outputs are unchanged. *out must initially be NULL. Caller frees
 * the result only after ALL dispatch/gfx references have been retired. */
int d2r_game_audio_merge_targets(const d2r_target *base, uint32_t count,
    d2r_target **out, uint32_t *out_count);

/* All lifecycle calls require external serialization and guest quiescence.
 * Exactly one process-global adapter owner; do not mix direct runtime init/
 * shutdown with this binding. Arena must outlive close. No registration,
 * dispatch change or device activation occurs here. Returns NULL on failure. */
d2r_game_audio_binding *d2r_game_audio_init(d2r_memory *mem,
    d2r_dsound_mode mode);
/* Explicit approval acknowledges that the runtime registry replaces both
 * dsound.dll names and ordinals 1/2, including cached bindings. Coordinate
 * with the audio_stub/Bink owner first; the registry has no lookup/rollback.
 * Call once after competing lanes, before guest entry. Failure may have
 * partially registered: abort startup and retire dispatch; do not run guest. */
int d2r_game_audio_register(d2r_game_audio_binding *binding,
    d2r_game_audio_registration approval);
/* Optional alternative output paths; use exactly one output owner. Hooks
 * follow dsound's close/join contract; user must outlive detach/close.
 * MIX only. A failed attachment retains initialized/registered state. */
int d2r_game_audio_attach(d2r_game_audio_binding *binding,
    const d2r_dsound_output_hooks *hooks, void *user);
/* Owns one SDL audio-subsystem reference, preserving any caller reference. */
int d2r_game_audio_attach_sdl(d2r_game_audio_binding *binding);
void d2r_game_audio_detach(d2r_game_audio_binding *binding);
/* Stop/join guest workers first. Closes/joins output before adapter shutdown.
 * Returns 1 on complete/NULL handle, 0 for pending guest allocation cleanup,
 * -1 for a foreign handle. On 0 retains *binding and the process owner for
 * retry; new init/register/attach is refused. Keep the arena alive until 1.
 * Output and owned SDL reference are released exactly once. Does not reset
 * shared imports or dispatch targets; retire those separately.
 * The void wrapper also preserves *binding on incomplete cleanup. */
int d2r_game_audio_try_close(d2r_game_audio_binding **binding);
void d2r_game_audio_close(d2r_game_audio_binding **binding);
#ifdef __cplusplus
}
#endif
#endif
