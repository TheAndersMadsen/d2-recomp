#ifndef D2R_CINE_FRAME_SESSION_H
#define D2R_CINE_FRAME_SESSION_H
#include "cine_frame_copy.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Opt-in host orchestration, not vendor ABI. No decoder/import registration.
 * All operations and backend lifetime are externally serialized. */
typedef struct d2r_cine_frame_session d2r_cine_frame_session;
enum {
    D2R_CINE_SESSION_COUNT_KNOWN = 1u,
    D2R_CINE_SESSION_MODE_KNOWN = 2u,
    D2R_CINE_SESSION_RATE_KNOWN = 4u
};
typedef struct d2r_cine_session_metadata {
    uint32_t known, total_frames, width, height, dimension_mode;
    uint32_t rate_num, rate_den; /* exact positive frames/second */
} d2r_cine_session_metadata;
/* Called once per selected frame, monotonically 1..total. Return 0 only with
 * the requested frame's truthful RGBA8 descriptor. Pixels remain immutable
 * and alive until the next callback or session destruction. Backend is borrowed;
 * destroy does not close it. Callback must not reenter the session. Failures
 * are sticky: no retries, inferred EOF, fabricated frames, or hidden skipping. */
typedef int (*d2r_cine_frame_source)(void *context, uint32_t frame_number,
                                    d2r_cine_copy_frame *out);
typedef enum d2r_cine_session_result {
    D2R_CINE_SESSION_OK = 0,
    D2R_CINE_SESSION_END,
    D2R_CINE_SESSION_INVALID,
    D2R_CINE_SESSION_UNSUPPORTED,
    D2R_CINE_SESSION_NOT_DECODED,
    D2R_CINE_SESSION_SOURCE_ERROR,
    D2R_CINE_SESSION_CLOCK_ERROR,
    D2R_CINE_SESSION_NO_MEMORY
} d2r_cine_session_result;

d2r_cine_session_result d2r_cine_frame_session_create(
    d2r_cine_frame_session **out, const d2r_cine_session_metadata *metadata,
    d2r_cine_frame_source source, void *context);
void d2r_cine_frame_session_destroy(d2r_cine_frame_session *session);
uint32_t d2r_cine_frame_session_current(const d2r_cine_frame_session *session);
/* Explicit injected monotonic nanoseconds; first successful DoFrame sets origin.
 * DoFrame never advances or waits; repeat calls preserve the decoded frame.
 * Wait is a pure query: 0 ready, 1 early, -1 invalid/error/backward clock.
 * Clock inputs must be >= origin; no clock wrap/rebase/audio synchronization. */
d2r_cine_session_result d2r_cine_frame_session_do_frame(
    d2r_cine_frame_session *session, uint64_t now_ns);
int d2r_cine_frame_session_wait(const d2r_cine_frame_session *session,
                               uint64_t now_ns);
/* Require successful decode before advance. Final frame is held indefinitely,
 * returning END without wrap or invalidation (bounded game-caller policy). */
d2r_cine_session_result d2r_cine_frame_session_next(d2r_cine_frame_session *session);
/* Requires decoded current frame; no implicit decode/advance. Detailed copy
 * rejection is returned unchanged. Session/source errors yield COPY_INVALID. */
d2r_cine_copy_result d2r_cine_frame_session_copy(
    const d2r_cine_frame_session *session, d2r_memory *memory,
    const d2r_cine_copy_destination *destination, uint32_t x, uint32_t y,
    uint32_t movie_height_argument, uint32_t copy_flags, uint32_t object_flags);
#ifdef __cplusplus
}
#endif
#endif
