#include "cine_frame_session.h"
#include <stdlib.h>

struct d2r_cine_frame_session {
    d2r_cine_session_metadata metadata;
    d2r_cine_frame_source source;
    void *context;
    d2r_cine_copy_frame frame;
    uint32_t current;
    int decoded, started;
    d2r_cine_session_result error;
    uint64_t origin, deadline, remainder;
};

d2r_cine_session_result d2r_cine_frame_session_create(
    d2r_cine_frame_session **out, const d2r_cine_session_metadata *m,
    d2r_cine_frame_source source, void *context)
{
    if (!out) return D2R_CINE_SESSION_INVALID;
    *out = NULL;
    if (!m || !source) return D2R_CINE_SESSION_INVALID;
    if (m->known != (D2R_CINE_SESSION_COUNT_KNOWN |
                    D2R_CINE_SESSION_MODE_KNOWN | D2R_CINE_SESSION_RATE_KNOWN) ||
        m->dimension_mode != 0)
        return D2R_CINE_SESSION_UNSUPPORTED;
    if (!m->total_frames || !m->width || !m->height || !m->rate_num || !m->rate_den)
        return D2R_CINE_SESSION_INVALID;
    if ((uint64_t)m->width * m->height > D2R_CINE_COPY_LIMIT / 4u)
        return D2R_CINE_SESSION_UNSUPPORTED;
    d2r_cine_frame_session *s = calloc(1, sizeof(*s));
    if (!s) return D2R_CINE_SESSION_NO_MEMORY;
    s->metadata = *m;
    s->source = source;
    s->context = context;
    s->current = 1;
    *out = s;
    return D2R_CINE_SESSION_OK;
}

void d2r_cine_frame_session_destroy(d2r_cine_frame_session *s) { free(s); }
uint32_t d2r_cine_frame_session_current(const d2r_cine_frame_session *s)
{ return s ? s->current : 0; }

d2r_cine_session_result d2r_cine_frame_session_do_frame(
    d2r_cine_frame_session *s, uint64_t now_ns)
{
    if (!s) return D2R_CINE_SESSION_INVALID;
    if (s->error) return s->error;
    if (s->started && now_ns < s->origin) return D2R_CINE_SESSION_CLOCK_ERROR;
    if (s->decoded) return D2R_CINE_SESSION_OK;
    d2r_cine_copy_frame f = {0};
    if (s->source(s->context, s->current, &f) != 0)
        return s->error = D2R_CINE_SESSION_SOURCE_ERROR;
    if (!f.pixels || f.width != s->metadata.width || f.height != s->metadata.height ||
        f.dimension_mode != 0 || f.format != D2R_CINE_COPY_RGBA8 || f.pitch <= 0 ||
        (uint64_t)f.width * 4u > (uint32_t)f.pitch ||
        (uint64_t)(f.height - 1u) * (uint32_t)f.pitch + (uint64_t)f.width * 4u > f.capacity ||
        f.capacity > D2R_CINE_COPY_LIMIT || f.capacity > UINTPTR_MAX - (uintptr_t)f.pixels)
        return s->error = D2R_CINE_SESSION_SOURCE_ERROR;
    s->frame = f;
    s->decoded = 1;
    if (!s->started) {
        s->origin = s->deadline = now_ns;
        s->started = 1;
    }
    return D2R_CINE_SESSION_OK;
}

int d2r_cine_frame_session_wait(const d2r_cine_frame_session *s, uint64_t now_ns)
{
    if (!s || s->error || (s->started && now_ns < s->origin)) return -1;
    return s->started && now_ns < s->deadline ? 1 : 0;
}

d2r_cine_session_result d2r_cine_frame_session_next(d2r_cine_frame_session *s)
{
    if (!s) return D2R_CINE_SESSION_INVALID;
    if (s->error) return s->error;
    if (!s->decoded) return D2R_CINE_SESSION_NOT_DECODED;
    if (s->current == s->metadata.total_frames) return D2R_CINE_SESSION_END;
    /* Incremental rational schedule avoids frame-count multiplication overflow
     * and repeated truncated-period drift. The numerator below fits uint64. */
    uint64_t numerator = UINT64_C(1000000000) * s->metadata.rate_den + s->remainder;
    uint64_t delta = numerator / s->metadata.rate_num;
    if (delta > UINT64_MAX - s->deadline)
        return s->error = D2R_CINE_SESSION_CLOCK_ERROR;
    s->deadline += delta;
    s->remainder = numerator % s->metadata.rate_num;
    ++s->current;
    s->decoded = 0;
    s->frame = (d2r_cine_copy_frame){0};
    return D2R_CINE_SESSION_OK;
}

d2r_cine_copy_result d2r_cine_frame_session_copy(
    const d2r_cine_frame_session *s, d2r_memory *memory,
    const d2r_cine_copy_destination *destination, uint32_t x, uint32_t y,
    uint32_t movie_height_argument, uint32_t copy_flags, uint32_t object_flags)
{
    if (!s || s->error || !s->decoded) return D2R_CINE_COPY_INVALID;
    return d2r_cine_frame_copy(memory, &s->frame, destination, x, y,
                               movie_height_argument, copy_flags, object_flags);
}
