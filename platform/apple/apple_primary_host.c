#include "apple_primary_host.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

struct d2r_apple_primary_host {
    pthread_t creator;
    d2r_memory *arena;
    d2r_pe_image *image; /* attached; invalidated only by successful arena release */
    d2r_game_primary_host *host;
    d2r_game_primary_host_result raw_result;
    int driving;
};
static int available(d2r_apple_primary_host *h) {
    return h && pthread_equal(h->creator, pthread_self()) && !h->driving;
}
static int report(char *e, size_t n, int rc, const char *message) {
    if (e && n) snprintf(e, n, "%s", message);
    return rc;
}
int d2r_apple_primary_host_prepare(d2r_apple_primary_host **out,
    d2r_apple_resources *source, const d2r_game_launch_spec *spec,
    const d2r_video_backend *destination, uint32_t max_pixels,
    d2r_apple_lifecycle *lifecycle, d2r_apple_user32_input *input,
    char *error, size_t capacity) {
    if (error && capacity) error[0] = 0;
    if (!out || *out || !source)
        return report(error, capacity, 0, "empty output and resource owner required");
    d2r_apple_primary_host *h = calloc(1, sizeof *h);
    if (!h) return report(error, capacity, 0, "bridge allocation refused");
    h->creator = pthread_self();
    if (!d2r_apple_resources_take_arena(source, &h->arena, &h->image, error, capacity)) {
        free(h);
        return 0;
    }
    /* Publish authority before the next fallible call. Its acquisition contract
     * preserves exactly one branch: raw handles or returned host. */
    *out = h;
    h->driving = 1;
    int rc = d2r_game_primary_host_prepare(&h->host, &h->arena, &h->image,
        spec, destination, max_pixels, lifecycle, input, error, capacity);
    h->driving = 0;
    return rc;
}
int d2r_apple_primary_host_start(d2r_apple_primary_host *h) {
    if (!available(h) || !h->host) return 0;
    h->driving = 1;
    int rc = d2r_game_primary_host_start(h->host);
    h->driving = 0;
    return rc;
}
int d2r_apple_primary_host_stop(d2r_apple_primary_host *h, uint32_t code) {
    if (!available(h) || !h->host) return 0;
    h->driving = 1;
    int rc = d2r_game_primary_host_stop(h->host, code);
    h->driving = 0;
    return rc;
}
int d2r_apple_primary_host_poll(d2r_apple_primary_host *h, int present,
    d2r_game_primary_host_result *out, char *error, size_t capacity) {
    if (!available(h) || !h->host)
        return report(error, capacity, -1, "no pollable owner; retained");
    h->driving = 1;
    int rc = d2r_game_primary_host_poll(h->host, present, out, error, capacity);
    h->driving = 0;
    return rc;
}
int d2r_apple_primary_host_abort_unstarted(d2r_apple_primary_host *h,
    d2r_game_primary_host_result *out, char *error, size_t capacity) {
    if (!available(h)) return report(error, capacity, -1, "invalid owner; retained");
    if (error && capacity) error[0] = 0;
    h->driving = 1;
    int rc;
    if (h->host) {
        rc = d2r_game_primary_host_abort_unstarted(h->host, out, error, capacity);
    } else {
        rc = 1;
        if (h->arena && d2r_mem_destroy(h->arena)) {
            rc = report(error, capacity, -2, "raw arena release refused; retry abort");
        } else {
            h->arena = NULL;
            h->image = NULL;
            h->raw_result.complete = 1;
        }
        h->raw_result.cleanup_status = rc;
        if (out) *out = h->raw_result;
    }
    h->driving = 0;
    return rc;
}
int d2r_apple_primary_host_destroy(d2r_apple_primary_host **ptr,
    d2r_game_primary_host_result *out) {
    if (!ptr) return 0;
    d2r_apple_primary_host *h = *ptr;
    if (!h) return 1;
    if (!available(h)) return 0;
    h->driving = 1;
    if (h->host) {
        if (!d2r_game_primary_host_destroy(&h->host, out)) {
            h->driving = 0;
            return 0;
        }
    } else {
        if (!h->raw_result.complete) { h->driving = 0; return 0; }
        if (out) *out = h->raw_result;
    }
    free(h);
    *ptr = NULL;
    return 1;
}
