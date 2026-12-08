/* Authored IAT fixture plus real binding/bridge/session/copy. REAL selects FFmpeg. */
#include "d2r/teb.h"
#define d2r_teb_current fixture_teb_current
#define d2r_teb_install fixture_teb_install
#define main audio_stub_fixture_main
#include "../claude_wave4/audio_stub_test.c"
#undef main
#undef d2r_teb_current
#undef d2r_teb_install
#include "cine_playback_provider.h"
#include "cine.h"
#include "d2r/winshim.h"
#include <assert.h>
#include <sys/wait.h>
#include <unistd.h>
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
typedef struct services {
    d2r_memory *memory;
    d2r_cine_copy_destination destination;
    uint64_t now;
    int clock_fail, locked, reject, mode, pins;
    unsigned leases, releases, clocks;
} services;
static int clock_ns(void *v, uint64_t *out) {
    services *s = v; ++s->clocks;
    if (s->clock_fail) return -1;
    *out = s->now; return 0;
}
static int surface(void *v, d2r_memory *m, uint32_t address, int32_t pitch,
                   d2r_cine_surface_use use, void *user) {
    services *s = v;
    if (s->reject || !s->locked || m != s->memory ||
        address != s->destination.address || pitch != s->destination.pitch) return -1;
    ++s->leases; ++s->pins;
    if (s->mode != 1) (void)use(user, &s->destination);
    if (s->mode == 2) (void)use(user, &s->destination);
    --s->pins; ++s->releases;
    return s->mode == 3 ? -1 : 0;
}
static uint32_t invoke(unsigned idx, const uint32_t *args, unsigned n, uint32_t eax) {
    int balanced = 0;
    d2r_reg_put(&g_c, D2R_REG_EAX, 4, eax);
    uint32_t result = call_import(idx, args, n, &balanced);
    assert(balanced); return result;
}
static const char *expected_error;
static void fatal_trap(const char *what, uint32_t pc, void *user) {
    (void)user;
    _exit(pc == 0xfffffff4u && strstr(what, expected_error) ? 73 : 74);
}
static void routed_failure(unsigned idx, const uint32_t *args, unsigned n, const char *name) {
    pid_t child = fork(); assert(child >= 0);
    if (!child) {
        expected_error = name; d2r_cpu_set_trap(fatal_trap, NULL);
        (void)invoke(idx, args, n, 55); _exit(75);
    }
    int status; assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 73);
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
    d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve(); assert(g_mem);
    d2r_pe_image *img = NULL;
    assert(!d2r_pe_load(g_mem, pe, build_pe(), 0, &img));
    d2r_dispatch_init(g_mem, targets, 1);
    assert(!d2r_dispatch_add_image(img));
    d2r_dispatch_set_contracts(k_real, NK_REAL);
    assert(!d2r_thread_setup_main(&g_c, g_mem));
    d2r_cpu_set_trap(count_trap, NULL);
    assert(!d2r_register_audio_stubs());
    services s = {.memory=g_mem, .locked=1, .now=100};
    d2r_cine_playback_services config = {&s, clock_ns, surface};
    assert(!d2r_cine_playback_provider_create(g_mem, 0x40000000, 8, D2R_CINE_COPY_LIMIT, NULL));
    d2r_cine_playback_services bad = config; bad.monotonic_ns = NULL;
    assert(!d2r_cine_playback_provider_create(g_mem, 0x40000000, 8, D2R_CINE_COPY_LIMIT, &bad));
    bad = config; bad.with_surface = NULL;
    assert(!d2r_cine_playback_provider_create(g_mem, 0x40000000, 8, D2R_CINE_COPY_LIMIT, &bad));
    d2r_cine_playback_provider *p = d2r_cine_playback_provider_create(g_mem, 0x40000000, 8, D2R_CINE_COPY_LIMIT, &config);
    assert(p);
    d2r_bink_playback cb = d2r_cine_playback_provider_callbacks(p);
    uint32_t h = file_open(), args[7] = {h, 0x00800000};
    assert(invoke(9, args, 2, 55) == 0); /* create did not install */
    assert(!d2r_audio_set_bink_playback(&cb));
    d2r_bink_playback empty = d2r_cine_playback_provider_callbacks(NULL);
    assert(d2r_audio_set_bink_playback(&empty) == -1);
    args[1] = 0; assert(invoke(9, args, 2, 55) == 0); args[1] = 0x00800000;
#ifndef D2R_CINE_BINDING_REAL
    for (fault = 1; fault <= 2; ++fault) {
        assert(invoke(9, args, 2, 55) == 0 && opens == closes);
        assert(!d2r_mem_is_mapped(g_mem, 0x40000000, 16));
        assert(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_BEGIN) == 0);
    }
    fault = 0;
#endif
    uint32_t obj = invoke(9, args, 2, 55); assert(obj == 0x40000000);
    assert(d2r_CloseHandle(h));
    uint32_t width = d2r_load32(g_mem, obj, 0), height = d2r_load32(g_mem, obj+4, 0);
    uint32_t frames = d2r_load32(g_mem, obj+8, 0); assert(frames > 1 && frames <= 256);
    d2r_cine *reference = NULL; char error[256];
    assert(!d2r_cine_open_memory(&reference, bytes, (size_t)length, error, sizeof error));
    d2r_cine_bink_metadata exact;
    assert(!d2r_cine_get_bink_metadata(reference, &exact));
    uint32_t pitch = (width+2)*4+12;
    s.destination = (d2r_cine_copy_destination){0x10000000, pitch*(height+2), width+2, height+2, (int32_t)pitch};
    uint32_t mapped = (s.destination.capacity+4095)&~4095u;
    assert(!d2r_mem_map(g_mem, s.destination.address, mapped, D2R_PROT_READ|D2R_PROT_WRITE));
    uint8_t *pixels = d2r_mem_host_ptr(g_mem, s.destination.address, mapped); assert(pixels);
    assert(cb.next(p, g_mem, obj) == -1);
    for (uint32_t frame = 1; frame <= frames; ++frame) {
        uint64_t due = 100 + (uint64_t)(frame-1)*1000000000u*exact.rate_den/exact.rate_num;
        args[0] = obj;
        if (frame > 1) { s.now = due-1; assert(invoke(12, args, 1, 55) == 1); }
        s.now = due; assert(invoke(12, args, 1, 55) == 0);
        assert(invoke(7, args, 1, 55) == 0);
        assert(invoke(7, args, 1, 55) == 0);
        const uint8_t *rgba = reference_frame(reference);
        for (unsigned order = 0; order < 2; ++order) {
            memset(pixels, 0xa5, mapped);
            uint32_t copy[] = {obj, s.destination.address, pitch, UINT32_MAX, 1, 1, 2|(order<<16)};
            assert(invoke(5, copy, 7, 55) == 1);
            for (uint32_t i = 0; i < mapped; ++i) {
                uint32_t y = i/pitch, x = i%pitch; uint8_t want = 0xa5;
                if (y >= 1 && y <= height && x >= 4 && x < 4+width*4) {
                    unsigned ch = (x-4)%4;
                    want = ch == 3 ? 0 : rgba[((size_t)(y-1)*width+(x-4)/4)*4+(order ? ch : 2-ch)];
                }
                assert(pixels[i] == want);
            }
        }
        assert(invoke(8, args, 1, 0xabc12345) == 0xabc12345);
    }
    assert(cb.next(p, g_mem, obj) == 1);
    s.clock_fail = 1; assert(cb.wait(p, g_mem, obj) == -1 && cb.do_frame(p, g_mem, obj) == -1);
    routed_failure(7, args, 1, "BinkDoFrame:");
    routed_failure(12, args, 1, "BinkWait:");
    s.clock_fail = 0; s.now = 99; assert(cb.wait(p, g_mem, obj) == -1);
    s.now = UINT64_MAX; assert(cb.wait(p, g_mem, obj) == 0);
    /* Invalid leases preserve all bytes and release pins on every return. */
    memset(pixels, 0xa5, mapped);
    for (unsigned test = 0; test < 10; ++test) {
        d2r_cine_copy_destination saved = s.destination;
        switch (test) {
        case 0: s.locked = 0; break;
        case 1: s.reject = 1; break;
        case 2: s.mode = 1; break;
        case 3: s.destination.capacity = 1; break;
        case 4: s.destination.width = UINT32_MAX; break;
        case 5: s.destination.height = UINT32_MAX; break;
        case 6: s.destination.capacity = D2R_CINE_COPY_LIMIT+1; break;
        case 7: s.destination.capacity = mapped+1; break;
        case 8: assert(!d2r_mem_protect(g_mem, s.destination.address, mapped, D2R_PROT_READ)); break;
        case 9: s.destination.pitch = -1; break;
        }
        assert(cb.copy(p, g_mem, obj, saved.address, (int32_t)pitch, UINT32_MAX, 1, 1, 2) == -1);
        assert(!s.pins && s.leases == s.releases);
        for (uint32_t i = 0; i < mapped; ++i) assert(pixels[i] == 0xa5);
        s.destination = saved; s.locked = 1; s.reject = s.mode = 0;
        assert(!d2r_mem_protect(g_mem, saved.address, mapped, D2R_PROT_READ|D2R_PROT_WRITE));
    }
    assert(cb.copy(p, g_mem, obj, s.destination.address+4, pitch, 0, 0, 0, 2) == -1);
    assert(cb.copy(p, g_mem, obj, s.destination.address, pitch, 0, UINT32_MAX, 0, 2) == -1);
    for (int mode = 2; mode <= 3; ++mode) {
        s.mode = mode;
        assert(cb.copy(p, g_mem, obj, s.destination.address, pitch, 0, 1, 1, 2) == -1);
        assert(!s.pins && s.leases == s.releases);
    }
    s.mode = 0; s.locked = 0;
    uint32_t rejected_copy[] = {obj, s.destination.address, pitch, UINT32_MAX, 1, 1, 2};
    routed_failure(5, rejected_copy, 7, "BinkCopyToBuffer:");
    s.locked = 1;
    d2r_memory *other = d2r_mem_reserve(); assert(other);
    unsigned clocks_before = s.clocks, leases_before = s.leases;
    assert(cb.do_frame(p, other, obj) == -1 && cb.wait(p, other, obj) == -1);
    assert(cb.copy(p, other, obj, s.destination.address, pitch, 0, 0, 0, 2) == -1);
    assert(cb.next(p, other, obj) == -1 && s.clocks == clocks_before && s.leases == leases_before);
    assert(!d2r_mem_destroy(other));
    d2r_cine_close(reference); free(bytes);
    args[0] = obj; assert(invoke(4, args, 1, 123) == 123);
    assert(invoke(4, args, 1, 123) == 123);
    assert(cb.do_frame(p, g_mem, obj) == -1);
    h = file_open(); args[0] = h; args[1] = 0x00800000;
    uint32_t obj2 = invoke(9, args, 2, 55); assert(obj2 == obj+4096);
    assert(d2r_CloseHandle(h));
#ifndef D2R_CINE_BINDING_REAL
    fault = 3;
    assert(cb.do_frame(p, g_mem, obj2) == -1);
    assert(cb.do_frame(p, g_mem, obj2) == -1);
    assert(cb.wait(p, g_mem, obj2) == -1 && cb.next(p, g_mem, obj2) == -1);
#endif
    assert(!d2r_audio_set_bink_playback(NULL));
    assert(invoke(9, args, 2, 55) == 0);
    assert(!ntraps && !failures);
    d2r_teb_install(NULL); d2r_dispatch_shutdown(); memset(&g_c, 0, sizeof g_c);
    assert(!d2r_pe_destroy(img)); assert(!d2r_mem_destroy(g_mem)); g_mem = NULL;
    assert(!d2r_cine_playback_provider_destroy(p));
    d2r_memory *fresh = d2r_mem_reserve(); assert(fresh);
    p = d2r_cine_playback_provider_create(fresh, 0x41000000, 1, D2R_CINE_COPY_LIMIT, &config);
    assert(p); assert(!d2r_cine_playback_provider_destroy(p));
    assert(!d2r_mem_destroy(fresh));
#ifndef D2R_CINE_BINDING_REAL
    assert(opens == closes);
    printf("authored provider: PASS frames=%u IAT/binding/copy/clock/lease/rollback/teardown\n", frames);
#else
    printf("real provider: PASS frames=%u dimensions=%ux%u IAT/binding/FFmpeg/copy/guards/teardown (no vendor parity)\n", frames, width, height);
#endif
    return 0;
}
