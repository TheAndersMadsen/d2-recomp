#include "game_cine_session.h"
#include <stdlib.h>

struct d2r_game_cine_session {
    d2r_cine_playback_provider *provider;
    enum { CINE_READY, CINE_ACTIVE, CINE_RETIRING } state;
};
/* Protected by the host's externally serialized setup/teardown contract. */
static d2r_game_cine_session *installed;

d2r_game_cine_session *d2r_game_cine_session_create(d2r_memory *memory,
    uint32_t base, uint32_t slots, size_t max_bytes,
    const d2r_cine_playback_services *services)
{
    if (!services || !services->with_surface || !services->monotonic_ns)
        return NULL;
    d2r_game_cine_session *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->provider = d2r_cine_playback_provider_create(memory, base, slots,
                                                   max_bytes, services);
    if (!s->provider) { free(s); return NULL; }
    s->state = CINE_READY;
    return s;
}

int d2r_game_cine_session_install(d2r_game_cine_session *s, unsigned approval)
{
    if (!s || s->state != CINE_READY || installed ||
        approval != D2R_GAME_CINE_REPLACE_AUDIO_STUBS_APPROVED) return -1;
    /* Last registrar wins, including already cached IAT bindings. */
    if (d2r_register_bink_playback_stubs()) {
        s->state = CINE_RETIRING;
        return -1;
    }
    d2r_bink_playback callbacks = d2r_cine_playback_provider_callbacks(s->provider);
    if (d2r_audio_set_bink_playback(&callbacks)) {
        s->state = CINE_RETIRING;
        return -1;
    }
    installed = s;
    s->state = CINE_ACTIVE;
    return 0;
}

int d2r_game_cine_session_try_close(d2r_game_cine_session **session)
{
    if (!session) return -1;
    d2r_game_cine_session *s = *session;
    if (!s) return 0;
    if (s->state == CINE_ACTIVE) {
        if (d2r_audio_set_bink_playback(NULL)) return -1;
        s->state = CINE_RETIRING;
    }
    /* Retain the exclusive slot until cleanup succeeds, preventing another
     * installer from publishing callbacks during an unmap retry. */
    if (d2r_cine_playback_provider_destroy(s->provider)) return -1;
    if (installed == s) installed = NULL;
    free(s);
    *session = NULL;
    return 0;
}
