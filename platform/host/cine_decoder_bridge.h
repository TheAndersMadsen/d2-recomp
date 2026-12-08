#ifndef D2R_CINE_DECODER_BRIDGE_H
#define D2R_CINE_DECODER_BRIDGE_H
#include "cine_frame_session.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Opt-in host adapter only. No guest object, import, audio output or playback.
 * Externally serialized; bytes are borrowed and immutable through close.
 * Owns its decoder exclusively. Destroy attached sessions BEFORE closing it;
 * do not mix direct decode with an attached session's frame selection. */
typedef struct d2r_cine_decoder_bridge d2r_cine_decoder_bridge;
typedef enum d2r_cine_bridge_result {
    D2R_CINE_BRIDGE_OK = 0,
    D2R_CINE_BRIDGE_END,
    D2R_CINE_BRIDGE_INVALID,
    D2R_CINE_BRIDGE_UNSUPPORTED,
    D2R_CINE_BRIDGE_NO_MEMORY,
    D2R_CINE_BRIDGE_DECODE_ERROR,
    D2R_CINE_BRIDGE_EARLY_EOF,
    D2R_CINE_BRIDGE_EXTRA_FRAME,
    D2R_CINE_BRIDGE_EVENT_LIMIT
} d2r_cine_bridge_result;
/* Pass 0/0 to select the actual decoder's verified exact header rate.
 * A positive caller rational is an optional assertion: unequal ratios return
 * INVALID, equivalent ratios are accepted. One zero term is INVALID. Metadata
 * always retains the decoder's unreduced words; guessed fps is never used.
 * Missing/invalid exact-rate metadata is UNSUPPORTED even with caller input.
 * Count, known mode 0 and bounded dimensions are also required. Failures clear
 * *out and close partial decoder ownership. Rebuild with the expanded cine.h. */
d2r_cine_bridge_result d2r_cine_decoder_bridge_open(
    d2r_cine_decoder_bridge **out, const uint8_t *bytes, size_t length,
    uint32_t verified_rate_num, uint32_t verified_rate_den,
    char *error, size_t error_capacity);
void d2r_cine_decoder_bridge_close(d2r_cine_decoder_bridge *bridge);
int d2r_cine_decoder_bridge_metadata(const d2r_cine_decoder_bridge *bridge,
                                     d2r_cine_session_metadata *out);
/* Frame numbers start at 1. Only cached current or current+1 is accepted.
 * Unsupported seek is non-consuming. Current is idempotent. Frame bytes remain
 * immutable until the next accepted decode request or close. out is cleared
 * on failure. At total+1, explicitly drain to EOF: END is distinct from early
 * EOF, decoder error, excess video and the 4096-events/request safety limit.
 * Terminal results are sticky. Session END holds the last frame and does NOT
 * perform this drain. Audio events are discarded, never played/synchronized. */
d2r_cine_bridge_result d2r_cine_decoder_bridge_decode(
    d2r_cine_decoder_bridge *bridge, uint32_t frame_number,
    d2r_cine_copy_frame *out);
/* Directly usable as frame_session_create's callback. Session reports its
 * generic SOURCE_ERROR; terminal() retains the precise bridge result. */
int d2r_cine_decoder_bridge_source(void *bridge, uint32_t frame_number,
                                   d2r_cine_copy_frame *out);
d2r_cine_bridge_result d2r_cine_decoder_bridge_terminal(
    const d2r_cine_decoder_bridge *bridge);
const char *d2r_cine_decoder_bridge_error(const d2r_cine_decoder_bridge *bridge);
#ifdef __cplusplus
}
#endif
#endif
