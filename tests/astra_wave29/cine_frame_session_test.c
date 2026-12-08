#include "cine_frame_session.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(x) do { ++checks; assert(x); } while (0)
/* Authored frame provider, not a codec or a substitute production decoder. */
typedef struct fixture { unsigned calls, bad; uint8_t pixel[4]; } fixture;
static int source(void *context, uint32_t index, d2r_cine_copy_frame *out)
{
    fixture *f = context;
    ++f->calls;
    CHECK(index == f->calls);
    f->pixel[0] = (uint8_t)index; f->pixel[1] = 37;
    f->pixel[2] = 211; f->pixel[3] = 255;
    *out = (d2r_cine_copy_frame){f->pixel, 4, 1, 1, 4, D2R_CINE_COPY_RGBA8, 0};
    switch (f->bad) {
    case 1: return -1;
    case 2: out->pixels = NULL; break;
    case 3: out->width = 2; break;
    case 4: out->height = 0; break;
    case 5: out->pitch = -4; break;
    case 6: out->capacity = 3; break;
    case 7: out->format = 0; break;
    case 8: out->dimension_mode = UINT32_MAX; break;
    case 9: out->capacity = SIZE_MAX; break;
    case 10: out->pitch = 3; break;
    }
    return 0;
}
static const d2r_cine_session_metadata base = {7, 4, 1, 1, 0, 3, 1};
int main(void)
{
    d2r_memory *mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    CHECK(d2r_mem_map(mem, 0x10000, 4096, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    uint8_t *dst = d2r_mem_host_ptr(mem, 0x10000, 4096);
    CHECK(dst != NULL);
    d2r_cine_copy_destination dest = {0x10000, 4, 1, 1, 4};
    fixture f = {0};
    d2r_cine_frame_session *s = NULL;
    CHECK(d2r_cine_frame_session_create(&s, &base, source, &f) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_frame_session_current(s) == 1);
    CHECK(d2r_cine_frame_session_wait(s, 0) == 0);
    CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_NOT_DECODED);
    CHECK(d2r_cine_frame_session_copy(s, mem, &dest, 0, 0, 1, 2, 0) == D2R_CINE_COPY_INVALID);
    const uint64_t origin = 1000;
    for (uint32_t index = 1; index <= 4; ++index) {
        uint64_t deadline = origin + (uint64_t)(index - 1) * 1000000000 / 3;
        if (index > 1) {
            CHECK(d2r_cine_frame_session_wait(s, deadline - 1) == 1);
            CHECK(d2r_cine_frame_session_copy(s, mem, &dest, 0, 0, 1, 2, 0) == D2R_CINE_COPY_INVALID);
        }
        CHECK(d2r_cine_frame_session_wait(s, deadline) == 0);
        CHECK(d2r_cine_frame_session_wait(s, deadline + 17) == 0);
        CHECK(d2r_cine_frame_session_do_frame(s, deadline) == D2R_CINE_SESSION_OK);
        CHECK(d2r_cine_frame_session_do_frame(s, deadline) == D2R_CINE_SESSION_OK);
        CHECK(f.calls == index);
        CHECK(d2r_cine_frame_session_current(s) == index);
        memset(dst, 0xab, 4096);
        CHECK(d2r_cine_frame_session_copy(s, mem, &dest, 0, 0, 99, 2, 0) == D2R_CINE_COPY_OK);
        const uint8_t bgr[4] = {211, 37, (uint8_t)index, 0};
        CHECK(memcmp(dst, bgr, 4) == 0 && dst[4] == 0xab);
        CHECK(d2r_cine_frame_session_copy(s, mem, &dest, 0, 0, 1, 2, 0x10000) == D2R_CINE_COPY_OK);
        const uint8_t rgb[4] = {(uint8_t)index, 37, 211, 0};
        CHECK(memcmp(dst, rgb, 4) == 0);
        uint8_t before[4096]; memcpy(before, dst, 4096);
        CHECK(d2r_cine_frame_session_copy(s, mem, &dest, 0, 0, 1, 2, 0x20000) == D2R_CINE_COPY_UNSUPPORTED);
        CHECK(memcmp(before, dst, 4096) == 0);
        CHECK(d2r_cine_frame_session_copy(s, mem, &dest, 1, 0, 1, 2, 0) == D2R_CINE_COPY_BOUNDS);
        CHECK(memcmp(before, dst, 4096) == 0);
        CHECK(d2r_cine_frame_session_next(s) == (index == 4 ? D2R_CINE_SESSION_END : D2R_CINE_SESSION_OK));
        CHECK(f.calls == index);
    }
    CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_END);
    CHECK(d2r_cine_frame_session_do_frame(s, UINT64_MAX) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_frame_session_current(s) == 4 && f.calls == 4);
    CHECK(d2r_cine_frame_session_copy(s, mem, &dest, 0, 0, 1, 2, 0) == D2R_CINE_COPY_OK);
    CHECK(d2r_cine_frame_session_wait(s, origin - 1) == -1);
    CHECK(d2r_cine_frame_session_do_frame(s, origin - 1) == D2R_CINE_SESSION_CLOCK_ERROR);
    d2r_cine_frame_session_destroy(s);
    for (unsigned bad = 1; bad <= 10; ++bad) {
        f = (fixture){0}; f.bad = bad;
        CHECK(d2r_cine_frame_session_create(&s, &base, source, &f) == D2R_CINE_SESSION_OK);
        CHECK(d2r_cine_frame_session_do_frame(s, 0) == D2R_CINE_SESSION_SOURCE_ERROR);
        CHECK(d2r_cine_frame_session_do_frame(s, 0) == D2R_CINE_SESSION_SOURCE_ERROR);
        CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_SOURCE_ERROR);
        CHECK(d2r_cine_frame_session_wait(s, 0) == -1);
        CHECK(d2r_cine_frame_session_current(s) == 1 && f.calls == 1);
        CHECK(d2r_cine_frame_session_copy(s, mem, &dest, 0, 0, 1, 2, 0) == D2R_CINE_COPY_INVALID);
        d2r_cine_frame_session_destroy(s);
    }
    for (unsigned field = 0; field < 10; ++field) {
        d2r_cine_session_metadata m = base;
        switch (field) {
        case 0: m.known = 0; break;
        case 1: m.known = 3; break;
        case 2: m.known = 5; break;
        case 3: m.known = 6; break;
        case 4: m.dimension_mode = UINT32_MAX; break;
        case 5: m.dimension_mode = 1; break;
        case 6: m.known = 15; break;
        case 7: m.width = UINT32_MAX; break;
        case 8: m.height = UINT32_MAX; break;
        case 9: m.width = m.height = UINT32_MAX; break;
        }
        CHECK(d2r_cine_frame_session_create(&s, &m, source, &f) == D2R_CINE_SESSION_UNSUPPORTED);
        CHECK(s == NULL);
    }
    for (unsigned field = 0; field < 5; ++field) {
        d2r_cine_session_metadata m = base;
        switch (field) {
        case 0: m.total_frames = 0; break;
        case 1: m.width = 0; break;
        case 2: m.height = 0; break;
        case 3: m.rate_num = 0; break;
        case 4: m.rate_den = 0; break;
        }
        CHECK(d2r_cine_frame_session_create(&s, &m, source, &f) == D2R_CINE_SESSION_INVALID);
        CHECK(s == NULL);
    }
    f = (fixture){0};
    CHECK(d2r_cine_frame_session_create(&s, &base, source, &f) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_frame_session_do_frame(s, UINT64_MAX) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_CLOCK_ERROR);
    CHECK(d2r_cine_frame_session_current(s) == 1 && f.calls == 1);
    CHECK(d2r_cine_frame_session_wait(s, UINT64_MAX) == -1);
    d2r_cine_frame_session_destroy(s);
    /* One-frame movie, slow maximum denominator, fractional-rate carry. */
    d2r_cine_session_metadata m = base; m.total_frames = 1;
    f = (fixture){0};
    CHECK(d2r_cine_frame_session_create(&s, &m, source, &f) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_frame_session_do_frame(s, 0) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_END);
    d2r_cine_frame_session_destroy(s);
    m = base; m.rate_num = 1; m.rate_den = UINT32_MAX;
    f = (fixture){0};
    CHECK(d2r_cine_frame_session_create(&s, &m, source, &f) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_frame_session_do_frame(s, 0) == D2R_CINE_SESSION_OK);
    CHECK(d2r_cine_frame_session_next(s) == D2R_CINE_SESSION_OK);
    uint64_t slow = UINT64_C(1000000000) * UINT32_MAX;
    CHECK(d2r_cine_frame_session_wait(s, slow - 1) == 1);
    CHECK(d2r_cine_frame_session_wait(s, slow) == 0);
    d2r_cine_frame_session_destroy(s);
    m = base; m.rate_num = 30000; m.rate_den = 1001;
    f = (fixture){0};
    CHECK(d2r_cine_frame_session_create(&s, &m, source, &f) == D2R_CINE_SESSION_OK);
    for (uint32_t i = 1; i <= 4; ++i) {
        uint64_t due = (uint64_t)(i - 1) * UINT64_C(1001000000000) / 30000;
        CHECK(d2r_cine_frame_session_wait(s, due) == 0);
        if (i > 1) CHECK(d2r_cine_frame_session_wait(s, due - 1) == 1);
        CHECK(d2r_cine_frame_session_do_frame(s, due) == D2R_CINE_SESSION_OK);
        CHECK(d2r_cine_frame_session_next(s) == (i == 4 ? D2R_CINE_SESSION_END : D2R_CINE_SESSION_OK));
    }
    d2r_cine_frame_session_destroy(s);
    CHECK(d2r_cine_frame_session_create(NULL, &base, source, &f) == D2R_CINE_SESSION_INVALID);
    CHECK(d2r_cine_frame_session_create(&s, NULL, source, &f) == D2R_CINE_SESSION_INVALID);
    CHECK(d2r_cine_frame_session_create(&s, &base, NULL, &f) == D2R_CINE_SESSION_INVALID);
    CHECK(d2r_cine_frame_session_do_frame(NULL, 0) == D2R_CINE_SESSION_INVALID);
    CHECK(d2r_cine_frame_session_next(NULL) == D2R_CINE_SESSION_INVALID);
    CHECK(d2r_cine_frame_session_wait(NULL, 0) == -1);
    CHECK(d2r_cine_frame_session_current(NULL) == 0);
    CHECK(d2r_cine_frame_session_copy(NULL, mem, &dest, 0, 0, 1, 2, 0) == D2R_CINE_COPY_INVALID);
    d2r_cine_frame_session_destroy(NULL);
    CHECK(d2r_mem_destroy(mem) == 0);
    printf("cine frame session: PASS (%u checks; authored source, sequencing, timing, copy)\n", checks);
    return 0;
}
