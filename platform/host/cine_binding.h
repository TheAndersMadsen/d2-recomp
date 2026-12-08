/* Optional exact-1.14b Bink host harness; NOT a playback registration. */
#ifndef D2R_CINE_BINDING_H
#define D2R_CINE_BINDING_H
#include "d2r/audio_stub_adapters.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_cine_binding d2r_cine_binding;
typedef struct d2r_cine_binding_info {
    uint32_t width, height, total_frames;
    /* Backend must positively validate the Bink header's inherited dimension
     * mode against the exact ABI evidence. Only zero is supported here.
     * Unknown/unverified must remain UINT32_MAX and will be rejected. */
    uint32_t header_dimension_mode;
} d2r_cine_binding_info;
typedef struct d2r_cine_binding_backend {
    void *context;
    /* Validate Bink format and return truthful encoded dimensions and exact
     * total frame count (never derive frames by rounding fps * duration).
     * Bytes start at the captured movie origin, may include archive suffix,
     * and remain immutable until close returns. Return 0 on success with
     * non-NULL session. On failure any non-NULL partial session is closed.
     * Callbacks must return normally and must not reenter this binding. */
    int (*open)(void *, const uint8_t *, size_t, void **session,
                d2r_cine_binding_info *);
    void (*close)(void *, void *session);
} d2r_cine_binding_backend;

/* Host owns a dedicated, initially unmapped page-aligned guest range
 * [base, base + slots*4096). Host/guest must not independently map, unmap or
 * protect that range. External serialization, arena backend required.
 * Slots (1..4096) are consumed monotonically: closed/reset object addresses
 * are never reused during this binding lifetime. Do not create a replacement
 * binding at this range in the same guest session. max_bytes <= 64 MiB;
 * larger archive tails fail rather than allocating an unbounded copy.
 * Backend context must outlive binding. No callback is installed implicitly. */
d2r_cine_binding *d2r_cine_binding_create(d2r_memory *mem, uint32_t base,
    uint32_t slots, size_t max_bytes, const d2r_cine_binding_backend *backend);
d2r_bink_lifecycle d2r_cine_binding_callbacks(d2r_cine_binding *binding);
/* Call before arena teardown; returns -1 if an unmap needs retry. Decoder
 * and retained bytes are released exactly once even if unmapping fails.
 * Registry/dispatch reset alone does not reset this explicit host owner.
 * Arena destruction also releases resources via its owner callback. */
int d2r_cine_binding_reset(d2r_cine_binding *binding);
/* Uninstall callbacks first. On -1 binding remains owned for retry. */
int d2r_cine_binding_destroy(d2r_cine_binding *binding);
/* Define D2R_CINE_BINDING_PLAYBACK when compiling this module and callers,
 * and link decoder_bridge, frame_session, frame_copy and a real cine backend.
 * No runtime import hook exists for these operations yet. They return HOST
 * status, not vendor EAX. Existing lifecycle-only builds need no new deps. */
#ifdef D2R_CINE_BINDING_PLAYBACK
#include "cine_frame_session.h"
d2r_cine_binding *d2r_cine_binding_create_playback(d2r_memory *mem,
    uint32_t base, uint32_t slots, size_t max_bytes);
/* Query copies exact decoder header metadata; clears output on rejection. */
int d2r_cine_binding_metadata(d2r_cine_binding *, d2r_memory *, uint32_t object,
    d2r_cine_session_metadata *out);
d2r_cine_session_result d2r_cine_binding_do_frame(d2r_cine_binding *,
    d2r_memory *, uint32_t object, uint64_t monotonic_ns);
int d2r_cine_binding_wait(d2r_cine_binding *, d2r_memory *, uint32_t object,
    uint64_t monotonic_ns);
d2r_cine_session_result d2r_cine_binding_next(d2r_cine_binding *,
    d2r_memory *, uint32_t object);
/* Destination allocation facts must come from a live host surface lock.
 * Never infer capacity from vendor movie-height argument. Open flags only
 * 0x00800000; object mode is host-owned zero; copy flags only 2/0x10002.
 * Copies overlapping any binding object page are rejected. */
d2r_cine_copy_result d2r_cine_binding_copy(d2r_cine_binding *, d2r_memory *,
    uint32_t object, const d2r_cine_copy_destination *, uint32_t x, uint32_t y,
    uint32_t movie_height_argument, uint32_t copy_flags);
#endif
#ifdef __cplusplus
}
#endif
#endif
