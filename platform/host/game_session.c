#include "game_session.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define CAP_SURFACES 2
struct cpu_surface {
    uint32_t *pixels;
    uint8_t  *idx8;
    uint32_t  w, h;
    int       valid, is_indexed8, bottom_up, has_prev;
    uint32_t  dirty_y0, dirty_y1;
};
struct frame {
    uint32_t   *pixels;
    uint8_t    *idx8;
    uint32_t    w, h;
    int         is_indexed8, bottom_up;
    uint32_t    dirty_y0, dirty_y1;
    d2r_palette palette;
};
struct d2r_game_session {
    pthread_t owner, worker;
    pthread_mutex_t lock;
    atomic_int stop, done;
    int started, joined, result;
    d2r_game_session_run run;
    void *user;
    uint32_t max_pixels;
    d2r_video_backend capture, destination;
    d2r_video_upload_indexed8_fn dst_upload_indexed8;
    struct cpu_surface surfaces[CAP_SURFACES];
    d2r_palette palette, pub_pal;
    int has_pub_pal;
    struct frame slots[3];
    int write_slot, ready_slot, display_slot, free_slot;
    int retry, dst_handle;
    uint32_t dst_w, dst_h;
};

static int owner(d2r_game_session *s) {
    return s && pthread_equal(s->owner, pthread_self());
}
static struct cpu_surface *surface(d2r_game_session *s, int handle) {
    if (handle < 1 || handle > CAP_SURFACES) return NULL;
    struct cpu_surface *p = &s->surfaces[handle - 1];
    return (p->pixels || p->idx8) ? p : NULL;
}
static int capture_create(void *ctx, uint32_t w, uint32_t h) {
    d2r_game_session *s = ctx;
    if (!w || !h || (uint64_t)w * h > s->max_pixels ||
        (uint64_t)w * h > SIZE_MAX / sizeof(uint32_t) ||
        atomic_load(&s->stop)) return 0;
    for (int i = 0; i < CAP_SURFACES; ++i) {
        struct cpu_surface *p = &s->surfaces[i];
        if (p->pixels || p->idx8) continue;
        if (s->dst_upload_indexed8) {
            p->idx8 = calloc((size_t)w * h, 1);
            if (!p->idx8) return 0;
            p->is_indexed8 = 1;
        } else {
            p->pixels = calloc((size_t)w * h, sizeof(uint32_t));
            if (!p->pixels) return 0;
            p->is_indexed8 = 0;
        }
        p->w = w; p->h = h; p->valid = 1;
        p->has_prev = 0; p->bottom_up = 0;
        p->dirty_y0 = 0; p->dirty_y1 = h;
        return i + 1;
    }
    return 0;
}
static void capture_destroy(void *ctx, int handle) {
    struct cpu_surface *p = surface(ctx, handle);
    if (!p) return;
    free(p->pixels);
    free(p->idx8);
    memset(p, 0, sizeof *p);
}
static void capture_palette(void *ctx, const d2r_palette *palette) {
    if (palette) ((d2r_game_session *)ctx)->palette = *palette;
}
static void capture_upload(void *ctx, int handle, const uint32_t *src,
                           uint32_t pitch, const d2r_rect *r) {
    struct cpu_surface *p = surface(ctx, handle);
    if (!p) return;
    if (!pitch) pitch = p->w;
    if (!src || !r || !r->w || !r->h || r->x >= p->w || r->y >= p->h ||
        r->w > p->w - r->x || r->h > p->h - r->y ||
        pitch < r->x + r->w ||
        ((uint64_t)(r->y + r->h - 1) * pitch + r->x + r->w) >
            SIZE_MAX / sizeof(uint32_t)) {
        p->valid = 0;
        return;
    }
    if (!p->pixels) {
        p->pixels = calloc((size_t)p->w * p->h, sizeof(uint32_t));
        if (!p->pixels) { p->valid = 0; return; }
    }
    p->is_indexed8 = 0;
    for (uint32_t y = r->y; y < r->y + r->h; ++y)
        memcpy(p->pixels + (size_t)y * p->w + r->x,
               src + (size_t)y * pitch + r->x, (size_t)r->w * sizeof *src);
    if (!r->x && !r->y && r->w == p->w && r->h == p->h) p->valid = 1;
}
static void capture_upload_indexed8(void *ctx, int handle, const uint8_t *src8,
                                    uint32_t pitch_bytes, const d2r_rect *r,
                                    int bottom_up) {
    struct cpu_surface *p = surface(ctx, handle);
    if (!p) return;
    uint32_t pitch = pitch_bytes ? pitch_bytes : p->w;
    if (!src8 || !r || !r->w || !r->h || r->x >= p->w || r->y >= p->h ||
        r->w > p->w - r->x || r->h > p->h - r->y ||
        pitch < r->x + r->w ||
        ((uint64_t)(r->y + r->h - 1) * pitch + r->x + r->w) > SIZE_MAX) {
        p->valid = 0;
        return;
    }
    if (!p->idx8) {
        p->idx8 = calloc((size_t)p->w * p->h, 1);
        if (!p->idx8) { p->valid = 0; return; }
    }
    int bu = bottom_up != 0;
    int reset_full = !p->has_prev || !p->is_indexed8 || p->bottom_up != bu;
    p->is_indexed8 = 1;
    p->bottom_up = bu;
    if (reset_full) {
        for (uint32_t y = r->y; y < r->y + r->h; ++y)
            memcpy(p->idx8 + (size_t)y * p->w + r->x,
                   src8 + (size_t)y * pitch + r->x, r->w);
        p->dirty_y0 = 0;
        p->dirty_y1 = p->h;
        p->has_prev = 1;
    } else {
        for (uint32_t y = r->y; y < r->y + r->h; ++y) {
            uint8_t *dst_row = p->idx8 + (size_t)y * p->w + r->x;
            const uint8_t *src_row = src8 + (size_t)y * pitch + r->x;
            if (memcmp(dst_row, src_row, r->w) != 0) {
                memcpy(dst_row, src_row, r->w);
                if (y < p->dirty_y0) p->dirty_y0 = y;
                if (y + 1u > p->dirty_y1) p->dirty_y1 = y + 1u;
            }
        }
    }
    if (!r->x && !r->y && r->w == p->w && r->h == p->h) p->valid = 1;
}
static void capture_present(void *ctx, int handle) {
    d2r_game_session *s = ctx;
    struct cpu_surface *p = surface(s, handle);
    if (!p || !p->valid || atomic_load(&s->stop)) return;
    if (p->is_indexed8 && p->dirty_y0 >= p->dirty_y1 &&
        s->has_pub_pal && memcmp(&s->palette, &s->pub_pal, sizeof s->palette) == 0) {
        return;
    }

    int ws = s->write_slot;
    struct frame *f = &s->slots[ws];
    if (p->is_indexed8) {
        if (!f->idx8 || f->w != p->w || f->h != p->h) {
            uint8_t *n = malloc((size_t)p->w * p->h);
            if (!n) return;
            free(f->idx8);
            f->idx8 = n;
            f->w = p->w;
            f->h = p->h;
            p->dirty_y0 = 0;
            p->dirty_y1 = p->h;
        }
        uint32_t y0 = p->dirty_y0;
        uint32_t y1 = p->dirty_y1;
        if (y1 > p->h) y1 = p->h;
        if (y0 < y1) {
            memcpy(f->idx8 + (size_t)y0 * p->w,
                   p->idx8 + (size_t)y0 * p->w,
                   (size_t)(y1 - y0) * p->w);
        } else {
            y0 = 0; y1 = 0;
        }
        f->is_indexed8 = 1;
        f->bottom_up = p->bottom_up;
        f->dirty_y0 = y0;
        f->dirty_y1 = y1;
        p->dirty_y0 = UINT32_MAX;
        p->dirty_y1 = 0;
    } else {
        if (!f->pixels || f->w != p->w || f->h != p->h) {
            uint32_t *n = malloc((size_t)p->w * p->h * sizeof *n);
            if (!n) return;
            free(f->pixels);
            f->pixels = n;
            f->w = p->w;
            f->h = p->h;
        }
        memcpy(f->pixels, p->pixels, (size_t)p->w * p->h * sizeof *p->pixels);
        f->is_indexed8 = 0;
        f->bottom_up = 0;
        f->dirty_y0 = 0;
        f->dirty_y1 = p->h;
    }
    f->palette = s->palette;
    s->pub_pal = s->palette;
    s->has_pub_pal = 1;

    pthread_mutex_lock(&s->lock);
    if (!atomic_load(&s->stop)) {
        if (s->ready_slot >= 0) {
            int dropped = s->ready_slot;
            struct frame *prev = &s->slots[dropped];
            if (f->is_indexed8 && prev->is_indexed8 &&
                prev->w == f->w && prev->h == f->h &&
                prev->bottom_up == f->bottom_up) {
                if (prev->dirty_y0 < prev->dirty_y1) {
                    /* Preserve rows changed in dropped unconsumed frame into the
                     * newly published full snapshot buffer (memcpy full span or union). */
                    if (prev->dirty_y0 < f->dirty_y0) {
                        uint32_t fill_y1 = prev->dirty_y1 < f->dirty_y0 ? prev->dirty_y1 : f->dirty_y0;
                        memcpy(f->idx8 + (size_t)prev->dirty_y0 * f->w,
                               p->idx8 + (size_t)prev->dirty_y0 * f->w,
                               (size_t)(fill_y1 - prev->dirty_y0) * f->w);
                        f->dirty_y0 = prev->dirty_y0;
                    }
                    if (prev->dirty_y1 > f->dirty_y1) {
                        uint32_t fill_y0 = prev->dirty_y0 > f->dirty_y1 ? prev->dirty_y0 : f->dirty_y1;
                        memcpy(f->idx8 + (size_t)fill_y0 * f->w,
                               p->idx8 + (size_t)fill_y0 * f->w,
                               (size_t)(prev->dirty_y1 - fill_y0) * f->w);
                        f->dirty_y1 = prev->dirty_y1;
                    }
                }
            } else if (f->is_indexed8) {
                memcpy(f->idx8, p->idx8, (size_t)f->w * f->h);
                f->dirty_y0 = 0;
                f->dirty_y1 = f->h;
            }
            s->ready_slot = ws;
            s->write_slot = dropped;
        } else {
            s->ready_slot = ws;
            s->write_slot = s->free_slot;
            s->free_slot = -1;
        }
    }
    pthread_mutex_unlock(&s->lock);
}

d2r_game_session *d2r_game_session_create(const d2r_video_backend *dst,
                                          uint32_t max_pixels) {
    if (!dst || !max_pixels || !dst->create_surface || !dst->destroy_surface ||
        !dst->set_palette || !dst->upload_indices || !dst->present) return NULL;
    d2r_game_session *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (pthread_mutex_init(&s->lock, NULL)) { free(s); return NULL; }
    s->owner = pthread_self(); s->destination = *dst; s->max_pixels = max_pixels;
    s->write_slot = 0; s->ready_slot = -1; s->display_slot = 1; s->free_slot = 2;
    atomic_init(&s->stop, 0); atomic_init(&s->done, 0);
    s->capture = (d2r_video_backend){"session-capture", s, capture_create,
        capture_destroy, capture_palette, capture_upload, capture_present};
    return s;
}
void d2r_game_session_set_destination_indexed8(d2r_game_session *s,
                                               d2r_video_upload_indexed8_fn fn) {
    if (!owner(s) || s->started) return;
    s->dst_upload_indexed8 = fn;
}
d2r_video_upload_indexed8_fn d2r_game_session_capture_indexed8(d2r_game_session *s) {
    return (s && s->dst_upload_indexed8) ? capture_upload_indexed8 : NULL;
}
d2r_video_backend *d2r_game_session_capture_backend(d2r_game_session *s) {
    return s ? &s->capture : NULL;
}
int d2r_game_session_pump(d2r_game_session *s) {
    if (!owner(s)) return -1;
    pthread_mutex_lock(&s->lock);
    if (s->ready_slot >= 0) {
        int old_disp = s->display_slot;
        s->display_slot = s->ready_slot;
        s->ready_slot = -1;
        s->free_slot = old_disp;
        s->retry = 1;
    }
    pthread_mutex_unlock(&s->lock);
    if (!s->retry) return 0;
    struct frame *f = &s->slots[s->display_slot];
    d2r_video_backend *d = &s->destination;
    if (!s->dst_handle || s->dst_w != f->w || s->dst_h != f->h) {
        int handle = d->create_surface(d->ctx, f->w, f->h);
        if (handle <= 0) return -2;
        if (s->dst_handle) d->destroy_surface(d->ctx, s->dst_handle);
        s->dst_handle = handle; s->dst_w = f->w; s->dst_h = f->h;
        if (f->is_indexed8) { f->dirty_y0 = 0; f->dirty_y1 = f->h; }
    }
    d->set_palette(d->ctx, &f->palette);
    if (f->is_indexed8 && s->dst_upload_indexed8) {
        if (f->dirty_y0 < f->dirty_y1) {
            d2r_rect r = {0, f->dirty_y0, f->w, f->dirty_y1 - f->dirty_y0};
            s->dst_upload_indexed8(d->ctx, s->dst_handle, f->idx8, f->w, &r,
                                   f->bottom_up);
        }
    } else {
        d2r_rect r = {0, 0, f->w, f->h};
        d->upload_indices(d->ctx, s->dst_handle, f->pixels, f->w, &r);
    }
    d->present(d->ctx, s->dst_handle);
    s->retry = 0;
    return 1;
}
static void *worker_main(void *arg) {
    d2r_game_session *s = arg;
    s->result = s->run(s, s->user);
    atomic_store(&s->done, 1);
    return NULL;
}
int d2r_game_session_start(d2r_game_session *s, d2r_game_session_run run, void *user) {
    if (!owner(s) || !run || s->started || atomic_load(&s->stop)) return 0;
    s->run = run; s->user = user;
    if (pthread_create(&s->worker, NULL, worker_main, s)) return 0;
    s->started = 1;
    return 1;
}
int d2r_game_session_try_join(d2r_game_session *s, int *result) {
    if (!owner(s)) return -1;
    if (s->started && !s->joined) {
        if (!atomic_load(&s->done)) return 0;
        if (pthread_join(s->worker, NULL)) return -1;
        s->joined = 1;
    }
    if (result) *result = s->result;
    return 1;
}
void d2r_game_session_request_stop(d2r_game_session *s) {
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    atomic_store(&s->stop, 1);
    pthread_mutex_unlock(&s->lock);
}
int d2r_game_session_stopping(d2r_game_session *s) {
    return !s || atomic_load(&s->stop);
}
int d2r_game_session_destroy(d2r_game_session *s) {
    if (!s) return 1;
    if (!owner(s) || (s->started && !s->joined)) return 0;
    if (s->dst_handle)
        s->destination.destroy_surface(s->destination.ctx, s->dst_handle);
    for (int i = 1; i <= CAP_SURFACES; ++i) capture_destroy(s, i);
    for (int i = 0; i < 3; ++i) {
        free(s->slots[i].pixels);
        free(s->slots[i].idx8);
    }
    pthread_mutex_destroy(&s->lock);
    free(s);
    return 1;
}
