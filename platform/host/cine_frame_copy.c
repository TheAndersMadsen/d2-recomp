#include "cine_frame_copy.h"

/* Inputs are 32-bit dimensions/positive signed pitches. Products are widened
 * BEFORE arithmetic; even (UINT32_MAX * INT32_MAX + UINT32_MAX * 4) fits u64. */
d2r_cine_copy_result d2r_cine_frame_copy(d2r_memory *memory,
    const d2r_cine_copy_frame *frame,
    const d2r_cine_copy_destination *destination,
    uint32_t x, uint32_t y, uint32_t movie_height_argument,
    uint32_t copy_flags, uint32_t object_flags)
{
    (void)movie_height_argument;
    if (!memory || !frame || !destination || !frame->pixels)
        return D2R_CINE_COPY_INVALID;
    /* Snapshot descriptors before any guest writes. */
    const d2r_cine_copy_frame f = *frame;
    const d2r_cine_copy_destination d = *destination;
    uint32_t flags = copy_flags | (object_flags & 0x70030000u);
    if (f.format != D2R_CINE_COPY_RGBA8 || f.dimension_mode != 0 ||
        (flags != 2u && flags != 0x10002u) || f.pitch <= 0 || d.pitch <= 0)
        return D2R_CINE_COPY_UNSUPPORTED;
    if (!f.width || !f.height || !d.width || !d.height || !d.address)
        return D2R_CINE_COPY_INVALID;
    uint64_t row = (uint64_t)f.width * 4u;
    uint64_t source_end = (uint64_t)(f.height - 1u) * (uint32_t)f.pitch + row;
    uint64_t surface_size = (uint64_t)d.height * (uint32_t)d.pitch;
    if (row > (uint32_t)f.pitch || (uint64_t)d.width * 4u > (uint32_t)d.pitch ||
        source_end > f.capacity || f.capacity > D2R_CINE_COPY_LIMIT ||
        surface_size > d.capacity || d.capacity > D2R_CINE_COPY_LIMIT ||
        (uint64_t)d.address + d.capacity > UINT64_C(0x100000000) ||
        (uint64_t)x + f.width > d.width || (uint64_t)y + f.height > d.height)
        return D2R_CINE_COPY_BOUNDS;
    uint64_t offset = (uint64_t)y * (uint32_t)d.pitch + (uint64_t)x * 4u;
    uint64_t end = offset + (uint64_t)(f.height - 1u) * (uint32_t)d.pitch + row;
    if (end > d.capacity)
        return D2R_CINE_COPY_BOUNDS;
    if (!d2r_mem_is_arena(memory) ||
        !d2r_mem_can_access(memory, d.address, d.capacity,
                           D2R_PROT_READ | D2R_PROT_WRITE))
        return D2R_CINE_COPY_ACCESS;
    uint8_t *dst = d2r_mem_host_ptr(memory, d.address, d.capacity);
    if (!dst)
        return D2R_CINE_COPY_ACCESS;
    uintptr_t src_address = (uintptr_t)f.pixels, dst_address = (uintptr_t)dst;
    if (source_end > UINTPTR_MAX - src_address ||
        d.capacity > UINTPTR_MAX - dst_address)
        return D2R_CINE_COPY_BOUNDS;
    if (src_address < dst_address + d.capacity &&
        dst_address < src_address + (uintptr_t)source_end)
        return D2R_CINE_COPY_ALIAS;
    unsigned first = flags & 0x10000u ? 0u : 2u;
    for (uint32_t iy = 0; iy < f.height; ++iy) {
        const uint8_t *s = f.pixels + (size_t)iy * (uint32_t)f.pitch;
        uint8_t *out = dst + (size_t)offset + (size_t)iy * (uint32_t)d.pitch;
        for (uint32_t ix = 0; ix < f.width; ++ix) {
            out[0] = s[first];
            out[1] = s[1];
            out[2] = s[2u - first];
            out[3] = 0;
            s += 4;
            out += 4;
        }
    }
    return D2R_CINE_COPY_OK;
}
