#include "cine_packed_present.h"
#include <stdlib.h>

struct d2r_cine_packed_present {
    d2r_video_backend backend;
    uint32_t *pixels;
    uint32_t width, height;
    int handle;
};

d2r_cine_packed_present *d2r_cine_packed_present_create(
    const d2r_video_backend *b, uint32_t mode)
{
    if (mode != D2R_CINE_PRESENT_MODE_A || !b || !b->create_surface ||
        !b->destroy_surface || !b->upload_indices || !b->present) return NULL;
    d2r_cine_packed_present *p = calloc(1, sizeof *p);
    if (p) p->backend = *b;
    return p;
}

static void release(d2r_cine_packed_present *p)
{
    if (p->handle > 0)
        p->backend.destroy_surface(p->backend.ctx, p->handle);
    free(p->pixels);
    p->pixels = NULL;
    p->handle = 0;
    p->width = p->height = 0;
}

int d2r_cine_packed_present_resize(d2r_cine_packed_present *p,
    uint32_t width, uint32_t height)
{
    uint64_t count = (uint64_t)width * height;
    if (!p || !width || !height || count > D2R_CINE_COPY_LIMIT / 4u ||
        count > SIZE_MAX / sizeof(uint32_t)) return -1;
    release(p);
    p->pixels = malloc((size_t)count * sizeof *p->pixels);
    if (!p->pixels) return -1;
    p->handle = p->backend.create_surface(p->backend.ctx, width, height);
    if (p->handle <= 0) { release(p); return -1; }
    p->width = width;
    p->height = height;
    return 0;
}

typedef struct copy_scope {
    d2r_cine_packed_present *present;
    d2r_memory *memory;
    uint32_t address, order;
    int32_t pitch;
    int copied;
} copy_scope;

static int copy_pixels(void *v, const d2r_cine_copy_destination *d)
{
    copy_scope *s = v;
    d2r_cine_packed_present *p = s->present;
    if (!d || d->address != s->address || d->pitch != s->pitch ||
        d->width != p->width || d->height != p->height || d->pitch <= 0 ||
        (uint64_t)d->width * 4u > (uint32_t)d->pitch ||
        !d->capacity || d->capacity > D2R_CINE_COPY_LIMIT ||
        (uint64_t)d->height * (uint32_t)d->pitch > d->capacity ||
        (uint64_t)d->address + d->capacity > UINT64_C(0x100000000) ||
        !d2r_mem_can_access(s->memory, d->address, d->capacity, D2R_PROT_READ))
        return -1;
    const uint8_t *src = d2r_mem_host_ptr(s->memory, d->address, d->capacity);
    if (!src) return -1;
    for (uint32_t y = 0; y < d->height; ++y) {
        const uint8_t *row = src + (size_t)y * (uint32_t)d->pitch;
        for (uint32_t x = 0; x < d->width; ++x) {
            const uint8_t *c = row + (size_t)x * 4u;
            uint8_t r = c[s->order == D2R_CINE_PRESENT_BGR0 ? 2 : 0];
            uint8_t b = c[s->order == D2R_CINE_PRESENT_BGR0 ? 0 : 2];
            p->pixels[(size_t)y * p->width + x] = d2r_rgba_pack(r, c[1], b, 255);
        }
    }
    s->copied = 1;
    return 0;
}

int d2r_cine_packed_present_draw(d2r_cine_packed_present *p,
    const d2r_cine_playback_services *services, d2r_memory *memory,
    uint32_t address, int32_t pitch, uint32_t order)
{
    if (!p || !p->pixels || p->handle <= 0 || !memory || !services ||
        !services->with_surface || (order != D2R_CINE_PRESENT_BGR0 &&
        order != D2R_CINE_PRESENT_RGB0)) return -1;
    copy_scope scope = {p, memory, address, order, pitch, 0};
    if (services->with_surface(services->context, memory, address, pitch,
            copy_pixels, &scope) || !scope.copied) return -1;
    const d2r_rect rect = {0, 0, p->width, p->height};
    p->backend.upload_indices(p->backend.ctx, p->handle, p->pixels,
                              p->width, &rect);
    p->backend.present(p->backend.ctx, p->handle);
    return 0;
}

void d2r_cine_packed_present_destroy(d2r_cine_packed_present *p)
{
    if (p) { release(p); free(p); }
}
