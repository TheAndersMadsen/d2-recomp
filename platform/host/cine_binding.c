#include "cine_binding.h"
#include "d2r/winshim.h"
#include <stdlib.h>

typedef struct binding_entry {
    void *session;
    uint8_t *bytes;
    int mapped;
} binding_entry;
struct d2r_cine_binding {
    d2r_mem_owner owner; /* first, for arena destruction callback */
    d2r_memory *mem;
    d2r_cine_binding_backend backend;
    uint32_t base, slots, used;
    size_t max_bytes;
    binding_entry entries[];
};

static void release_decoder(d2r_cine_binding *b, binding_entry *e) {
    void *session = e->session;
    e->session = NULL;
    if (session) b->backend.close(b->backend.context, session);
    free(e->bytes);
    e->bytes = NULL;
}
static void arena_release(d2r_mem_owner *owner) {
    d2r_cine_binding *b = (d2r_cine_binding *)owner;
    for (uint32_t i = 0; i < b->used; ++i) {
        release_decoder(b, &b->entries[i]);
        b->entries[i].mapped = 0;
    }
    b->mem = NULL;
}
static int close_entry(d2r_cine_binding *b, uint32_t i) {
    binding_entry *e = &b->entries[i];
    /* Clear the verified prefix before release, including the retryable
     * unmap-failure path. The dedicated range is owned by this binding. */
    if (e->mapped && d2r_mem_can_access(b->mem, b->base + i * 4096u,
                                       16, D2R_PROT_WRITE)) {
        for (uint32_t off = 0; off < 16; off += 4)
            d2r_store32(b->mem, b->base + i * 4096u + off, 0, 0);
    }
    release_decoder(b, e);
    if (e->mapped) {
        if (d2r_mem_unmap(b->mem, b->base + i * 4096u, 4096u)) return -1;
        e->mapped = 0;
    }
    return 0;
}
static uint32_t binding_open(void *context, d2r_memory *mem,
                             uint32_t file, uint32_t flags) {
    d2r_cine_binding *b = context;
    /* Override modes and all other flags are deliberately unsupported. */
    if (!b || !mem || b->mem != mem || flags != 0x00800000u ||
        b->used == b->slots || d2r_mem_failed(mem)) return 0;
    uint32_t addr = b->base + b->used * 4096u;
    if (!d2r_mem_is_free(mem, addr, 4096u)) return 0;
    binding_entry pending = {0};
    size_t length = 0;
    if (!d2r_file_copy_borrowed_tail(file, b->max_bytes,
                                    &pending.bytes, &length)) return 0;
    d2r_cine_binding_info info = {0, 0, 0, UINT32_MAX};
    int rc = b->backend.open(b->backend.context, pending.bytes, length,
                            &pending.session, &info);
    if (rc || !pending.session || !info.width || !info.height ||
        !info.total_frames || info.header_dimension_mode != 0 ||
        d2r_mem_map(mem, addr, 4096u, D2R_PROT_READ | D2R_PROT_WRITE)) {
        release_decoder(b, &pending);
        return 0;
    }
    pending.mapped = 1;
    b->entries[b->used++] = pending;
    d2r_store32(mem, addr, info.width, 0);
    d2r_store32(mem, addr + 4, info.height, 0);
    d2r_store32(mem, addr + 8, info.total_frames, 0);
    d2r_store32(mem, addr + 12, 1, 0);
    return addr;
}
static void binding_close(void *context, d2r_memory *mem, uint32_t object) {
    d2r_cine_binding *b = context;
    if (!b || !mem || mem != b->mem || !object || object < b->base) return;
    uint32_t delta = object - b->base;
    if (delta % 4096u || delta / 4096u >= b->used) return;
    (void)close_entry(b, delta / 4096u);
}
d2r_cine_binding *d2r_cine_binding_create(d2r_memory *mem, uint32_t base,
    uint32_t slots, size_t max_bytes, const d2r_cine_binding_backend *backend) {
    if (!mem || !d2r_mem_is_arena(mem) || d2r_mem_failed(mem) || !base ||
        base % 4096u || !slots || slots > 4096u ||
        (uint64_t)base + (uint64_t)slots * 4096u > UINT64_C(0x100000000) ||
        !max_bytes || max_bytes > 64u * 1024u * 1024u || !backend ||
        !backend->open || !backend->close) return NULL;
    for (uint32_t i = 0; i < slots; ++i)
        if (!d2r_mem_is_free(mem, base + i * 4096u, 4096u)) return NULL;
    d2r_cine_binding *b = calloc(1, sizeof *b + slots * sizeof(binding_entry));
    if (!b) return NULL;
    b->mem = mem;
    b->base = base;
    b->slots = slots;
    b->max_bytes = max_bytes;
    b->backend = *backend;
    b->owner.release = arena_release;
    d2r_mem_attach_owner(mem, &b->owner);
    return b;
}
d2r_bink_lifecycle d2r_cine_binding_callbacks(d2r_cine_binding *b) {
    return (d2r_bink_lifecycle){b, binding_open, binding_close};
}
int d2r_cine_binding_reset(d2r_cine_binding *b) {
    if (!b) return 0;
    int rc = 0;
    for (uint32_t i = 0; i < b->used; ++i)
        if (close_entry(b, i)) rc = -1;
    return rc;
}
int d2r_cine_binding_destroy(d2r_cine_binding *b) {
    if (!b) return 0;
    if (d2r_cine_binding_reset(b)) return -1;
    if (b->mem) d2r_mem_detach_owner(b->mem, &b->owner);
    free(b);
    return 0;
}

#ifdef D2R_CINE_BINDING_PLAYBACK
#include "cine_decoder_bridge.h"

typedef struct playback_session {
    d2r_cine_decoder_bridge *bridge;
    d2r_cine_frame_session *frames;
    d2r_cine_session_metadata metadata;
} playback_session;

static void playback_close(void *context, void *session) {
    (void)context;
    playback_session *p = session;
    if (!p) return;
    d2r_cine_frame_session_destroy(p->frames);
    d2r_cine_decoder_bridge_close(p->bridge);
    free(p);
}
static int playback_open(void *context, const uint8_t *bytes, size_t length,
                         void **out, d2r_cine_binding_info *info) {
    (void)context;
    playback_session *p = calloc(1, sizeof *p);
    *out = p; /* Lifecycle rolls back partial ownership, in dependency order. */
    if (!p || d2r_cine_decoder_bridge_open(&p->bridge, bytes, length,
            0, 0, NULL, 0) != D2R_CINE_BRIDGE_OK ||
        d2r_cine_decoder_bridge_metadata(p->bridge, &p->metadata) ||
        d2r_cine_frame_session_create(&p->frames, &p->metadata,
            d2r_cine_decoder_bridge_source, p->bridge) != D2R_CINE_SESSION_OK)
        return -1;
    *info = (d2r_cine_binding_info){p->metadata.width, p->metadata.height,
        p->metadata.total_frames, p->metadata.dimension_mode};
    return 0;
}
d2r_cine_binding *d2r_cine_binding_create_playback(d2r_memory *mem,
    uint32_t base, uint32_t slots, size_t max_bytes) {
    const d2r_cine_binding_backend backend = {NULL, playback_open, playback_close};
    return d2r_cine_binding_create(mem, base, slots, max_bytes, &backend);
}
static playback_session *playback_lookup(d2r_cine_binding *b,
                                         d2r_memory *mem, uint32_t object) {
    if (!b || !mem || mem != b->mem || d2r_mem_failed(mem) ||
        b->backend.open != playback_open || object < b->base) return NULL;
    uint32_t delta = object - b->base;
    if (delta % 4096u || delta / 4096u >= b->used) return NULL;
    binding_entry *e = &b->entries[delta / 4096u];
    if (!e->mapped || !e->session ||
        !d2r_mem_can_access(mem, object, 16, D2R_PROT_READ | D2R_PROT_WRITE))
        return NULL;
    /* Guest prefix is an observation, never decoder selection authority. */
    return e->session;
}
int d2r_cine_binding_metadata(d2r_cine_binding *b, d2r_memory *mem,
                             uint32_t object, d2r_cine_session_metadata *out) {
    if (!out) return -1;
    *out = (d2r_cine_session_metadata){0};
    playback_session *p = playback_lookup(b, mem, object);
    if (!p) return -1;
    *out = p->metadata;
    return 0;
}
d2r_cine_session_result d2r_cine_binding_do_frame(d2r_cine_binding *b,
    d2r_memory *mem, uint32_t object, uint64_t now_ns) {
    playback_session *p = playback_lookup(b, mem, object);
    return p ? d2r_cine_frame_session_do_frame(p->frames, now_ns) :
        D2R_CINE_SESSION_INVALID;
}
int d2r_cine_binding_wait(d2r_cine_binding *b, d2r_memory *mem,
                         uint32_t object, uint64_t now_ns) {
    playback_session *p = playback_lookup(b, mem, object);
    return p ? d2r_cine_frame_session_wait(p->frames, now_ns) : -1;
}
d2r_cine_session_result d2r_cine_binding_next(d2r_cine_binding *b,
    d2r_memory *mem, uint32_t object) {
    playback_session *p = playback_lookup(b, mem, object);
    if (!p) return D2R_CINE_SESSION_INVALID;
    d2r_cine_session_result rc = d2r_cine_frame_session_next(p->frames);
    if (rc == D2R_CINE_SESSION_OK || rc == D2R_CINE_SESSION_END)
        d2r_store32(mem, object + 12, d2r_cine_frame_session_current(p->frames), 0);
    return rc;
}
d2r_cine_copy_result d2r_cine_binding_copy(d2r_cine_binding *b,
    d2r_memory *mem, uint32_t object, const d2r_cine_copy_destination *dst,
    uint32_t x, uint32_t y, uint32_t height, uint32_t flags) {
    playback_session *p = playback_lookup(b, mem, object);
    if (!p || !dst) return D2R_CINE_COPY_INVALID;
    if ((uint64_t)dst->address < (uint64_t)b->base + (uint64_t)b->slots * 4096u &&
        (uint64_t)dst->address + dst->capacity > b->base)
        return D2R_CINE_COPY_ALIAS;
    return d2r_cine_frame_session_copy(p->frames, mem, dst, x, y, height, flags, 0);
}
#endif
