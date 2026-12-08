#ifndef D2R_GAME_CINE_SESSION_H
#define D2R_GAME_CINE_SESSION_H
#include "cine_playback_provider.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_game_cine_session d2r_game_cine_session;
/* Explicit acknowledgement of Bink route replacement is required; install
 * AFTER any bink_smack failure registrar. DirectDraw, Smacker and DirectSound
 * routes are left unchanged. The legacy approval name/value is preserved. */
#define D2R_GAME_CINE_REPLACE_AUDIO_STUBS_APPROVED 1u

/* Explicit opt-in, no boot activation. Services must contain BOTH the trusted
 * synchronous surface resolver/lease (with_surface) and fallible clock. Use
 * d2r_cine_graphics_services from a live host graphics owner. No guest pointer
 * or movie dimensions can substitute for that owner's allocation facts.
 * Movie inputs use the existing winshim file-handle registry and bounded
 * borrowed-tail capture; filenames/guest pointers are never host resources.
 * Copies services; arena, graphics/lock, clock and callback contexts are
 * BORROWED and must survive successful try_close, including failed retries.
 * Inherits provider dedicated range/monotonic slot rules: do not recreate a
 * binding at the same range in the same guest session.
 *
 * Host must serialize all calls and quiesce guest threads for setup/teardown.
 * All arena mutations (create/install/try_close) also need the arena owner's
 * shared gate; do not hold that gate while running guest copy callbacks.
 * Begin with no externally installed Bink callbacks (there is no restoration).
 * No reentry. Only this installer may use global Bink setters while active;
 * there is no runtime owner query/CAS. A second installer is refused.
 * create does not register imports or install callbacks. */
d2r_game_cine_session *d2r_game_cine_session_create(d2r_memory *, uint32_t base,
    uint32_t slots, size_t max_bytes, const d2r_cine_playback_services *);
/* Call after dispatch initialization, before guest entry. Register routes then
 * publish provider callbacks. No later bink_smack registrar, shim reset,
 * dispatch reinit or external Bink setter until closed. On registration failure
 * callbacks are not published; partial Bink changes cannot be rolled back:
 * abort startup, close this session and retire/reset dispatch before reuse.
 * Wrong approval/duplicate install are rejected without mutation. */
int d2r_game_cine_session_install(d2r_game_cine_session *, unsigned approval);
/* Uninstall callbacks FIRST, then reset/destroy binding via provider destroy.
 * No previous global callback table is restored; installed routes return their
 * default zeros. On -1 retain *session and ALL borrowed resources and retry;
 * callbacks stay uninstalled and decoder close is not repeated. On 0 frees
 * session and clears *session; NULL *session is an idempotent success.
 * Never releases graphics, arena or dispatch itself. */
int d2r_game_cine_session_try_close(d2r_game_cine_session **session);
#ifdef __cplusplus
}
#endif
#endif
