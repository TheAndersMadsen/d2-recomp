/* Host binding tests. REAL links cine_ffmpeg; default decoder is authored.
 * argv[1] is a unique ignored build directory containing movie.bik for REAL. */
#include "cine_binding.h"
#include "cine.h"
#include "d2r/winshim.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void d2r_trap(const char *what, uint32_t pc)
{ (void)what; (void)pc; assert(0); }
uint32_t d2r_thread_entry_hook(uint32_t start, uint32_t param)
{ (void)start; (void)param; assert(0); return 0; }
#ifndef D2R_CINE_BINDING_REAL
struct d2r_cine { unsigned current; uint8_t pixels[8]; };
static unsigned fault, opens, closes, decodes;
int d2r_cine_open_memory(d2r_cine **out, const uint8_t *bytes, size_t n,
                        char *err, size_t cap) {
    (void)err; (void)cap;
    assert(n == 5 && !memcmp(bytes, "MOVIE", 5));
    *out = calloc(1, sizeof **out); assert(*out); ++opens;
    return fault == 1 ? -1 : 0;
}
void d2r_cine_close(d2r_cine *c) { if (c) { ++closes; free(c); } }
int d2r_cine_get_info(const d2r_cine *c, d2r_cine_info *out) {
    (void)c; *out = (d2r_cine_info){0}; out->w = 2; out->h = 1;
    out->fps = 999; return 0;
}
int d2r_cine_get_bink_metadata(const d2r_cine *c, d2r_cine_bink_metadata *out) {
    (void)c; *out = (d2r_cine_bink_metadata){.header_dimension_mode = 0};
    out->valid = fault == 2 ? 3 : 7; out->total_frames = 2;
    out->rate_num = 30000; out->rate_den = 1001; return 0;
}
const char *d2r_cine_errstr(const d2r_cine *c) { (void)c; return "authored failure"; }
int d2r_cine_next(d2r_cine *c, int *kind, const uint8_t **rgba,
                   double *pts, const int16_t **pcm, int *n) {
    ++decodes; *rgba = NULL; *pts = 0; *pcm = NULL; *n = 0;
    if (fault == 3) return D2R_CINE_ERROR;
    if (c->current == 2) return *kind = D2R_CINE_EOF;
    ++c->current;
    const uint8_t pixels[] = {(uint8_t)c->current, 37, 211, 255, 90, 12, 33, 77};
    memcpy(c->pixels, pixels, sizeof pixels); *rgba = c->pixels;
    return *kind = D2R_CINE_VIDEO;
}
#endif
static uint32_t file_open(void) {
    uint32_t h = d2r_CreateFileA("movie.bik", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    assert(h != D2R_INVALID_HANDLE); return h;
}
static const uint8_t *reference_frame(d2r_cine *c) {
    for (unsigned i = 0; i < 4096; ++i) {
        int kind, n; const uint8_t *rgba; const int16_t *pcm; double pts;
        int rc = d2r_cine_next(c, &kind, &rgba, &pts, &pcm, &n);
        assert(rc == D2R_CINE_VIDEO || rc == D2R_CINE_AUDIO);
        if (rc == D2R_CINE_VIDEO) return rgba;
    }
    assert(0); return NULL;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char path[4096]; assert(snprintf(path, sizeof path, "%s/movie.bik", argv[1]) < (int)sizeof path);
#ifndef D2R_CINE_BINDING_REAL
    FILE *write = fopen(path, "wb"); assert(write);
    assert(fwrite("MOVIE", 1, 5, write) == 5); assert(!fclose(write));
#endif
    FILE *f = fopen(path, "rb"); assert(f);
    assert(!fseek(f, 0, SEEK_END)); long length = ftell(f);
    assert(length > 0 && length <= D2R_CINE_COPY_LIMIT); rewind(f);
    uint8_t *bytes = malloc((size_t)length); assert(bytes);
    assert(fread(bytes, 1, (size_t)length, f) == (size_t)length); assert(!fclose(f));
    d2r_file_set_root(argv[1]);
    d2r_memory *mem = d2r_mem_reserve(), *other = d2r_mem_reserve(); assert(mem && other);
    d2r_cine_binding *b = d2r_cine_binding_create_playback(mem, 0x40000000, 8, D2R_CINE_COPY_LIMIT);
    assert(b); d2r_bink_lifecycle cb = d2r_cine_binding_callbacks(b);
    uint32_t h = file_open();
    assert(!cb.open(cb.context, mem, h, 0));
    assert(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_CURRENT) == 0);
#ifndef D2R_CINE_BINDING_REAL
    for (fault = 1; fault <= 2; ++fault) {
        assert(!cb.open(cb.context, mem, h, 0x00800000));
        assert(opens == closes && !d2r_mem_is_mapped(mem, 0x40000000, 16));
        assert(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_BEGIN) == 0);
    }
    fault = 0;
#endif
    uint32_t obj = cb.open(cb.context, mem, h, 0x00800000); assert(obj == 0x40000000);
    assert(d2r_CloseHandle(h)); /* Binding retains its own immutable bytes. */
    d2r_cine_session_metadata m, rejected;
    assert(!d2r_cine_binding_metadata(b, mem, obj, &m));
    assert(m.total_frames > 1 && m.total_frames <= 256 && m.known == 7);
    assert(d2r_cine_binding_metadata(b, other, obj, &rejected) == -1 && !rejected.known);
    assert(d2r_cine_binding_wait(b, mem, obj + 1, 0) == -1);
    assert(d2r_load32(mem, obj, 0) == m.width && d2r_load32(mem, obj+4, 0) == m.height);
    assert(d2r_load32(mem, obj+8, 0) == m.total_frames && d2r_load32(mem, obj+12, 0) == 1);
    d2r_cine *reference = NULL; char error[256];
    assert(!d2r_cine_open_memory(&reference, bytes, (size_t)length, error, sizeof error));
    d2r_cine_bink_metadata exact;
    assert(!d2r_cine_get_bink_metadata(reference, &exact));
    assert(m.rate_num == exact.rate_num && m.rate_den == exact.rate_den);
    uint32_t pitch = (m.width + 2) * 4 + 12, height = m.height + 2;
    d2r_cine_copy_destination dst = {0x10000, pitch * height, m.width + 2, height, (int32_t)pitch};
    uint32_t mapped = (dst.capacity + 4095) & ~4095u;
    assert(!d2r_mem_map(mem, dst.address, mapped, D2R_PROT_READ | D2R_PROT_WRITE));
    uint8_t *pixels = d2r_mem_host_ptr(mem, dst.address, mapped); assert(pixels);
    assert(d2r_cine_binding_next(b, mem, obj) == D2R_CINE_SESSION_NOT_DECODED);
    assert(d2r_cine_binding_copy(b, mem, obj, &dst, 1, 1, 0, 2) == D2R_CINE_COPY_INVALID);
    for (uint32_t frame = 1; frame <= m.total_frames; ++frame) {
        uint64_t due = 100 + (uint64_t)(frame - 1) * 1000000000u * m.rate_den / m.rate_num;
        assert(!d2r_cine_binding_wait(b, mem, obj, due));
        if (frame > 1) assert(d2r_cine_binding_wait(b, mem, obj, due-1) == 1);
        assert(d2r_cine_binding_do_frame(b, mem, obj, due) == D2R_CINE_SESSION_OK);
        assert(d2r_cine_binding_do_frame(b, mem, obj, due) == D2R_CINE_SESSION_OK);
        assert(d2r_cine_binding_do_frame(b, mem, obj, 99) == D2R_CINE_SESSION_CLOCK_ERROR);
        const uint8_t *rgba = reference_frame(reference);
        for (unsigned order = 0; order < 2; ++order) {
            memset(pixels, 0xa5, mapped);
            assert(d2r_cine_binding_copy(b, mem, obj, &dst, 1, 1, 0, 2 | (order << 16)) == D2R_CINE_COPY_OK);
            for (uint32_t i = 0; i < mapped; ++i) {
                uint32_t y = i / pitch, x = i % pitch; uint8_t want = 0xa5;
                if (y >= 1 && y <= m.height && x >= 4 && x < 4 + m.width * 4) {
                    unsigned ch = (x - 4) % 4;
                    want = ch == 3 ? 0 : rgba[((size_t)(y-1)*m.width + (x-4)/4)*4 + (order ? ch : 2-ch)];
                }
                assert(pixels[i] == want);
            }
        }
        memset(pixels, 0xa5, mapped);
        assert(d2r_cine_binding_copy(b, mem, obj, &dst, 1, 1, 0, 3) == D2R_CINE_COPY_UNSUPPORTED);
        assert(d2r_cine_binding_copy(b, mem, obj, &dst, UINT32_MAX, 1, 0, 2) == D2R_CINE_COPY_BOUNDS);
        assert(!d2r_mem_protect(mem, dst.address, mapped, D2R_PROT_READ));
        assert(d2r_cine_binding_copy(b, mem, obj, &dst, 1, 1, 0, 2) == D2R_CINE_COPY_ACCESS);
        assert(!d2r_mem_protect(mem, dst.address, mapped, D2R_PROT_READ | D2R_PROT_WRITE));
        for (uint32_t i = 0; i < mapped; ++i) assert(pixels[i] == 0xa5);
        d2r_cine_copy_destination alias = dst; alias.address = obj;
        assert(d2r_cine_binding_copy(b, mem, obj, &alias, 0, 0, 0, 2) == D2R_CINE_COPY_ALIAS);
        assert(d2r_cine_binding_next(b, mem, obj) == (frame == m.total_frames ? D2R_CINE_SESSION_END : D2R_CINE_SESSION_OK));
        assert(d2r_load32(mem, obj+12, 0) == (frame == m.total_frames ? frame : frame+1));
        if (frame < m.total_frames) {
            assert(d2r_cine_binding_next(b, mem, obj) == D2R_CINE_SESSION_NOT_DECODED);
            assert(d2r_cine_binding_copy(b, mem, obj, &dst, 1, 1, 0, 2) == D2R_CINE_COPY_INVALID);
        }
    }
    assert(d2r_cine_binding_next(b, mem, obj) == D2R_CINE_SESSION_END);
    d2r_cine_close(reference); free(bytes);
    cb.close(cb.context, mem, obj); cb.close(cb.context, mem, obj);
    assert(d2r_cine_binding_do_frame(b, mem, obj, 0) == D2R_CINE_SESSION_INVALID);
    assert(d2r_cine_binding_metadata(b, mem, obj, &rejected) == -1 && !rejected.known);
    h = file_open(); uint32_t obj2 = cb.open(cb.context, mem, h, 0x00800000);
    assert(obj2 == obj + 4096); assert(d2r_CloseHandle(h));
#ifndef D2R_CINE_BINDING_REAL
    fault = 3; unsigned before = decodes;
    assert(d2r_cine_binding_do_frame(b, mem, obj2, 0) == D2R_CINE_SESSION_SOURCE_ERROR);
    assert(d2r_cine_binding_do_frame(b, mem, obj2, 0) == D2R_CINE_SESSION_SOURCE_ERROR);
    assert(d2r_cine_binding_next(b, mem, obj2) == D2R_CINE_SESSION_SOURCE_ERROR);
    assert(d2r_cine_binding_wait(b, mem, obj2, 0) == -1 && decodes == before + 1);
#endif
    assert(!d2r_mem_destroy(mem)); /* Owner closes live frame session first. */
    assert(d2r_cine_binding_wait(b, other, obj2, 0) == -1);
    assert(!d2r_cine_binding_reset(b)); assert(!d2r_cine_binding_reset(b));
    assert(!d2r_cine_binding_destroy(b)); assert(!d2r_mem_destroy(other));
#ifndef D2R_CINE_BINDING_REAL
    assert(opens == closes);
    printf("authored binding: PASS frames=%u rate=%u/%u opens=closes=%u rollback/sticky-error/ownership\n", m.total_frames, m.rate_num, m.rate_den, opens);
#else
    printf("real binding: PASS frames=%u rate=%u/%u dimensions=%ux%u exact-copy/guards/order/ownership (no vendor parity)\n", m.total_frames, m.rate_num, m.rate_den, m.width, m.height);
#endif
    return 0;
}
