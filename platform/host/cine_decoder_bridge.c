#include "cine_decoder_bridge.h"
#include "cine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct d2r_cine_decoder_bridge {
    d2r_cine *decoder;
    d2r_cine_session_metadata metadata;
    d2r_cine_copy_frame frame;
    uint8_t *cache;
    uint32_t current;
    d2r_cine_bridge_result terminal;
    char error[256];
};

void d2r_cine_decoder_bridge_close(d2r_cine_decoder_bridge *b)
{
    if (!b) return;
    d2r_cine_close(b->decoder);
    free(b->cache);
    free(b);
}

d2r_cine_bridge_result d2r_cine_decoder_bridge_open(
    d2r_cine_decoder_bridge **out, const uint8_t *bytes, size_t length,
    uint32_t rate_num, uint32_t rate_den, char *error, size_t error_capacity)
{
    if (error && error_capacity) error[0] = 0;
    if (!out) return D2R_CINE_BRIDGE_INVALID;
    *out = NULL;
    if (!bytes || !length || (!rate_num != !rate_den))
        return D2R_CINE_BRIDGE_INVALID;
    if (length > D2R_CINE_COPY_LIMIT) return D2R_CINE_BRIDGE_UNSUPPORTED;
    d2r_cine_decoder_bridge *b = calloc(1, sizeof(*b));
    if (!b) return D2R_CINE_BRIDGE_NO_MEMORY;
    d2r_cine_bridge_result result = D2R_CINE_BRIDGE_DECODE_ERROR;
    if (d2r_cine_open_memory(&b->decoder, bytes, length, b->error, sizeof b->error))
        goto fail;
    d2r_cine_info info = {0};
    d2r_cine_bink_metadata m = {0};
    result = D2R_CINE_BRIDGE_UNSUPPORTED;
    if (!b->decoder || d2r_cine_get_info(b->decoder, &info) ||
        d2r_cine_get_bink_metadata(b->decoder, &m) ||
        (m.valid & (D2R_CINE_BINK_EXACT_TOTAL_FRAMES |
                    D2R_CINE_BINK_HEADER_MODE_VERIFIED)) !=
                   (D2R_CINE_BINK_EXACT_TOTAL_FRAMES |
                    D2R_CINE_BINK_HEADER_MODE_VERIFIED) ||
        m.header_dimension_mode != 0 || !m.total_frames ||
        m.total_frames == UINT32_MAX || info.w <= 0 || info.h <= 0 ||
        (uint64_t)info.w * (uint64_t)info.h > D2R_CINE_COPY_LIMIT / 4u) {
        snprintf(b->error, sizeof b->error, "bridge: unsupported count/mode/dimensions");
        goto fail;
    }
    if (!(m.valid & D2R_CINE_BINK_EXACT_RATE) || !m.rate_num || !m.rate_den) {
        snprintf(b->error, sizeof b->error, "bridge: unsupported exact rate");
        goto fail;
    }
    /* uint32-by-uint32 products fit uint64 even at both unsigned maxima. */
    if (rate_num && (uint64_t)rate_num * m.rate_den !=
                    (uint64_t)m.rate_num * rate_den) {
        result = D2R_CINE_BRIDGE_INVALID;
        snprintf(b->error, sizeof b->error, "bridge: caller rate mismatch");
        goto fail;
    }
    b->metadata = (d2r_cine_session_metadata){
        D2R_CINE_SESSION_COUNT_KNOWN | D2R_CINE_SESSION_MODE_KNOWN |
        D2R_CINE_SESSION_RATE_KNOWN, m.total_frames, (uint32_t)info.w,
        (uint32_t)info.h, 0, m.rate_num, m.rate_den};
    size_t size = (size_t)info.w * (size_t)info.h * 4u;
    b->cache = malloc(size);
    if (!b->cache) {
        result = D2R_CINE_BRIDGE_NO_MEMORY;
        snprintf(b->error, sizeof b->error, "bridge: frame allocation failed");
        goto fail;
    }
    b->frame = (d2r_cine_copy_frame){b->cache, size, (uint32_t)info.w,
        (uint32_t)info.h, info.w * 4, D2R_CINE_COPY_RGBA8, 0};
    *out = b;
    return D2R_CINE_BRIDGE_OK;
fail:
    if (error && error_capacity) snprintf(error, error_capacity, "%s", b->error);
    d2r_cine_decoder_bridge_close(b);
    return result;
}

int d2r_cine_decoder_bridge_metadata(const d2r_cine_decoder_bridge *b,
                                     d2r_cine_session_metadata *out)
{
    if (!out) return -1;
    *out = (d2r_cine_session_metadata){0};
    if (!b) return -1;
    *out = b->metadata;
    return 0;
}

static d2r_cine_bridge_result stop(d2r_cine_decoder_bridge *b,
                                   d2r_cine_bridge_result result, const char *why)
{
    b->terminal = result;
    snprintf(b->error, sizeof b->error, "%s", why ? why : "bridge: decoder error");
    return result;
}

d2r_cine_bridge_result d2r_cine_decoder_bridge_decode(
    d2r_cine_decoder_bridge *b, uint32_t number, d2r_cine_copy_frame *out)
{
    if (!out) return D2R_CINE_BRIDGE_INVALID;
    *out = (d2r_cine_copy_frame){0};
    if (!b || !number) return D2R_CINE_BRIDGE_INVALID;
    if (number != b->current && number != b->current + 1u)
        return D2R_CINE_BRIDGE_UNSUPPORTED;
    if (b->terminal) return b->terminal;
    if (number == b->current) {
        *out = b->frame;
        return D2R_CINE_BRIDGE_OK;
    }
    for (unsigned events = 0; events < 4096; ++events) {
        int kind = 0, samples_count = 0;
        const uint8_t *rgba = NULL;
        const int16_t *samples = NULL;
        double pts = 0;
        int rc = d2r_cine_next(b->decoder, &kind, &rgba, &pts, &samples, &samples_count);
        /* Error paths need not populate kind in the frozen decoder API. */
        if (rc == D2R_CINE_ERROR)
            return stop(b, D2R_CINE_BRIDGE_DECODE_ERROR, d2r_cine_errstr(b->decoder));
        if (rc == D2R_CINE_EOF)
            return stop(b, b->current == b->metadata.total_frames ?
                D2R_CINE_BRIDGE_END : D2R_CINE_BRIDGE_EARLY_EOF,
                b->current == b->metadata.total_frames ? "" : "bridge: early EOF");
        if (rc != kind || (rc != D2R_CINE_AUDIO && rc != D2R_CINE_VIDEO))
            return stop(b, D2R_CINE_BRIDGE_DECODE_ERROR, "bridge: invalid decoder event");
        if (rc == D2R_CINE_AUDIO) continue;
        if (number > b->metadata.total_frames)
            return stop(b, D2R_CINE_BRIDGE_EXTRA_FRAME, "bridge: extra video frame");
        d2r_cine_info info = {0};
        if (!rgba || d2r_cine_get_info(b->decoder, &info) ||
            info.w != (int)b->metadata.width || info.h != (int)b->metadata.height)
            return stop(b, D2R_CINE_BRIDGE_DECODE_ERROR, "bridge: invalid video frame");
        memcpy(b->cache, rgba, b->frame.capacity);
        b->current = number;
        *out = b->frame;
        return D2R_CINE_BRIDGE_OK;
    }
    return stop(b, D2R_CINE_BRIDGE_EVENT_LIMIT, "bridge: event limit exceeded");
}

int d2r_cine_decoder_bridge_source(void *b, uint32_t number, d2r_cine_copy_frame *out)
{ return d2r_cine_decoder_bridge_decode(b, number, out) == D2R_CINE_BRIDGE_OK ? 0 : -1; }
d2r_cine_bridge_result d2r_cine_decoder_bridge_terminal(const d2r_cine_decoder_bridge *b)
{ return b ? b->terminal : D2R_CINE_BRIDGE_INVALID; }
const char *d2r_cine_decoder_bridge_error(const d2r_cine_decoder_bridge *b)
{ return b ? b->error : "bridge: invalid argument"; }
