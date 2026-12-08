#include "game_session.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define CAP_SURFACES 2
struct cpu_surface { uint32_t *pixels, w, h; int valid; };
struct frame { uint32_t *pixels, w, h; d2r_palette palette; };
struct d2r_game_session {
    pthread_t owner, worker;
    pthread_mutex_t lock;
    atomic_int stop, done;
    int started, joined, result;
    d2r_game_session_run run;
    void *user;
    uint32_t max_pixels;
    d2r_video_backend capture, destination;
    struct cpu_surface surfaces[CAP_SURFACES];
    d2r_palette palette;
    struct frame pending, display;
    int ready, retry, dst_handle;
    uint32_t dst_w, dst_h;
};

static int owner(d2r_game_session *s) {
    return s && pthread_equal(s->owner, pthread_self());
}
static struct cpu_surface *surface(d2r_game_session *s, int handle) {
    if (handle < 1 || handle > CAP_SURFACES) return NULL;
    struct cpu_surface *p = &s->surfaces[handle - 1];
    return p->pixels ? p : NULL;
}
static int capture_create(void *ctx, uint32_t w, uint32_t h) {
    d2r_game_session *s = ctx;
    if (!w || !h || (uint64_t)w * h > s->max_pixels ||
        (uint64_t)w * h > SIZE_MAX / sizeof(uint32_t) ||
        atomic_load(&s->stop)) return 0;
    for (int i = 0; i < CAP_SURFACES; ++i) {
        struct cpu_surface *p = &s->surfaces[i];
        if (p->pixels) continue;
        p->pixels = calloc((size_t)w * h, sizeof(uint32_t));
        if (!p->pixels) return 0;
        p->w = w; p->h = h; p->valid = 1;
        return i + 1;
    }
    return 0;
}
static void capture_destroy(void *ctx, int handle) {
    struct cpu_surface *p = surface(ctx, handle);
    if (!p) return;
    free(p->pixels);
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
    for (uint32_t y = r->y; y < r->y + r->h; ++y)
        memcpy(p->pixels + (size_t)y * p->w + r->x,
               src + (size_t)y * pitch + r->x, (size_t)r->w * sizeof *src);
    if (!r->x && !r->y && r->w == p->w && r->h == p->h) p->valid = 1;
}
static void capture_present(void *ctx, int handle) {
    d2r_game_session *s = ctx;
    struct cpu_surface *p = surface(s, handle);
    if (!p || !p->valid) return;
    pthread_mutex_lock(&s->lock);
    if (!atomic_load(&s->stop)) {
        struct frame *f = &s->pending;
        if (f->w != p->w || f->h != p->h) {
            uint32_t *n = malloc((size_t)p->w * p->h * sizeof *n);
            if (!n) { pthread_mutex_unlock(&s->lock); return; }
            free(f->pixels); f->pixels = n;
            f->w = p->w; f->h = p->h;
        }
        memcpy(f->pixels, p->pixels, (size_t)p->w * p->h * sizeof *p->pixels);
        f->palette = s->palette;
        s->ready = 1;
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
    atomic_init(&s->stop, 0); atomic_init(&s->done, 0);
    s->capture = (d2r_video_backend){"session-capture", s, capture_create,
        capture_destroy, capture_palette, capture_upload, capture_present};
    return s;
}
d2r_video_backend *d2r_game_session_capture_backend(d2r_game_session *s) {
    return s ? &s->capture : NULL;
}
int d2r_game_session_pump(d2r_game_session *s) {
    if (!owner(s)) return -1;
    pthread_mutex_lock(&s->lock);
    if (s->ready) {
        struct frame swap = s->display;
        s->display = s->pending; s->pending = swap;
        s->ready = 0; s->retry = 1;
    }
    pthread_mutex_unlock(&s->lock);
    if (!s->retry) return 0;
    struct frame *f = &s->display;
    d2r_video_backend *d = &s->destination;
    if (!s->dst_handle || s->dst_w != f->w || s->dst_h != f->h) {
        int handle = d->create_surface(d->ctx, f->w, f->h);
        if (handle <= 0) return -2;
        if (s->dst_handle) d->destroy_surface(d->ctx, s->dst_handle);
        s->dst_handle = handle; s->dst_w = f->w; s->dst_h = f->h;
    }
    d2r_rect r = {0, 0, f->w, f->h};
    d->set_palette(d->ctx, &f->palette);
    d->upload_indices(d->ctx, s->dst_handle, f->pixels, f->w, &r);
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
    free(s->pending.pixels); free(s->display.pixels);
    pthread_mutex_destroy(&s->lock);
    free(s);
    return 1;
}
