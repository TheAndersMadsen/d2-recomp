#ifndef D2R_CINE_FRAME_COPY_H
#define D2R_CINE_FRAME_COPY_H
#include <stddef.h>
#include <stdint.h>
#include "d2r/address_space.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Opt-in host contract, NOT a vendor object or import ABI. Only explicit
 * top-down, unscaled, interleaved R,G,B,A bytes are accepted. Alpha is ignored.
 * Backend owns readable bytes through return; no concurrent mutation/decode.
 * Dimensions and capacity must be truthful; no inferred decoder metadata. */
#define D2R_CINE_COPY_RGBA8 1u
#define D2R_CINE_COPY_LIMIT (64u * 1024u * 1024u)
typedef struct d2r_cine_copy_frame {
    const uint8_t *pixels;
    size_t capacity;
    uint32_t width, height;
    int32_t pitch;
    uint32_t format;
    uint32_t dimension_mode; /* explicitly established zero required */
} d2r_cine_copy_frame;

/* Host-established allocation/surface facts, never from movie height.
 * Entire capacity must be mapped RW. Width is visible pixels; pitch may pad.
 * Neither descriptors nor source storage may be modified during this call. */
typedef struct d2r_cine_copy_destination {
    uint32_t address, capacity, width, height;
    int32_t pitch;
} d2r_cine_copy_destination;

typedef enum d2r_cine_copy_result {
    D2R_CINE_COPY_OK = 0,
    D2R_CINE_COPY_INVALID,
    D2R_CINE_COPY_UNSUPPORTED,
    D2R_CINE_COPY_BOUNDS,
    D2R_CINE_COPY_ACCESS,
    D2R_CINE_COPY_ALIAS
} d2r_cine_copy_result;

/* Merge copy_flags | (object_flags & 0x70030000). Accept only 2/0x10002.
 * movie_height_argument is intentionally not a capacity bound; positive pitch
 * does not use it. Rejection preserves every guest byte. External serialization
 * must keep arena mappings, lifetime, source and descriptors stable throughout.
 * Source/destination overlap is rejected. No decode/advance/wait/presentation.
 * Pixel padding is zero; row padding and pixels outside the rectangle survive.
 * Real arena required (flat fallback has no permission tracking). */
d2r_cine_copy_result d2r_cine_frame_copy(d2r_memory *memory,
    const d2r_cine_copy_frame *frame,
    const d2r_cine_copy_destination *destination,
    uint32_t x, uint32_t y, uint32_t movie_height_argument,
    uint32_t copy_flags, uint32_t object_flags);
#ifdef __cplusplus
}
#endif
#endif
