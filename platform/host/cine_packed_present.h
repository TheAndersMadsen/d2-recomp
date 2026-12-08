#ifndef D2R_CINE_PACKED_PRESENT_H
#define D2R_CINE_PACKED_PRESENT_H
#include "cine_playback_provider.h"
#include "d2r/video_driver.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct d2r_cine_packed_present d2r_cine_packed_present;
#define D2R_CINE_PRESENT_MODE_A 1u
#define D2R_CINE_PRESENT_BGR0 1u
#define D2R_CINE_PRESENT_RGB0 2u
/* Explicit opt-in host adapter, no installation or indexed framebuffer access.
 * mode is the caller's verified backend capability: the vtable cannot query it.
 * Only Mode A (synchronous packed src32 upload) is supported. Copy the vtable;
 * its ctx must outlive this object. All calls are externally serialized on the
 * backend renderer thread, which must also own the graphics lock for draw.
 * No reentry, cancellation or nonlocal exit. Backend must consume src32 before
 * upload returns. Backend void hooks cannot report upload/present failures. */
d2r_cine_packed_present *d2r_cine_packed_present_create(
    const d2r_video_backend *, uint32_t mode);
/* Explicit geometry, never guessed from guest lock words. Invalid geometry
 * preserves prior state. Otherwise destructive: release old storage first;
 * allocation/backend failure leaves an empty, retryable adapter. */
int d2r_cine_packed_present_resize(d2r_cine_packed_present *,
    uint32_t width, uint32_t height);
/* services must be trusted synchronous owner services (e.g. graphics_services).
 * Owner validates current context/thread/token/arena and packed top-down mode.
 * byte_order is explicitly established by caller from the copy path, not guest
 * metadata. Whole visible surface is copied; caller initializes every pixel.
 * Pin covers validation/conversion only, never allocation or backend calls.
 * 0 means upload/present hooks invoked, not confirmed display success. */
int d2r_cine_packed_present_draw(d2r_cine_packed_present *,
    const d2r_cine_playback_services *, d2r_memory *,
    uint32_t address, int32_t pitch, uint32_t byte_order);
/* Quiescent renderer-thread teardown; does not own graphics/services/arena. */
void d2r_cine_packed_present_destroy(d2r_cine_packed_present *);
#ifdef __cplusplus
}
#endif
#endif
