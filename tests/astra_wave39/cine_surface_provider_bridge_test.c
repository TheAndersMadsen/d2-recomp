/* Authored IAT and decoder input; actual provider/bridge/owner composition. */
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
#include "cine_surface_provider_bridge.h"
#include <errno.h>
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
/* Native allocation facts are deliberately independent of movie geometry and
 * include capacity beyond visible rows, but less than the mapped page extent. */
static const d2r_cine_surface_spec spec = {
    0x10000000, 2592 * 244 + 13, 644, 244, 2592,
    D2R_CINE_SURFACE_PACKED32, D2R_CINE_SURFACE_TOP_DOWN, 0
};
static int clock_ns(void *v, uint64_t *out) { *out = *(uint64_t *)v; return 0; }
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static unsigned uses;
static int failed_use(void *v, const d2r_cine_copy_destination *d) {
    assert(v == &uses); ++uses;
    assert(d->capacity == spec.capacity && d->width == spec.width &&
           d->height == spec.height && d->pitch == spec.pitch);
    assert(pthread_mutex_trylock(&gate) == EBUSY); /* Real pin during use. */
    return -7;
}
static void unpinned(void) {
    assert(!pthread_mutex_trylock(&gate)); assert(!pthread_mutex_unlock(&gate));
}
static void unchanged(const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) assert(p[i] == 0xa5);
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
    d2r_file_set_root(argv[1]); d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve(); assert(g_mem);
    d2r_pe_image *img = NULL;
    assert(!d2r_pe_load(g_mem, pe, build_pe(), 0, &img));
    d2r_dispatch_init(g_mem, targets, 1);
    assert(!d2r_dispatch_add_image(img)); d2r_dispatch_set_contracts(k_real, NK_REAL);
    assert(!d2r_thread_setup_main(&g_c, g_mem));
    d2r_cpu_set_trap(count_trap, NULL); assert(!d2r_register_audio_stubs());
    int identity = 0, wrong_identity = 0;
    d2r_cine_surface_owner *owner = d2r_cine_surface_owner_create(g_mem, &identity, &gate);
    assert(owner && !d2r_cine_surface_owner_allocate(owner, &spec));
    d2r_cine_surface_lock current = {0}; uint64_t now = 100;
    d2r_cine_surface_provider_bridge bridge = {owner, &identity, &current, &now, clock_ns};
    d2r_cine_playback_services config = d2r_cine_surface_provider_bridge_services(&bridge);
    d2r_cine_playback_services empty = d2r_cine_surface_provider_bridge_services(NULL);
    assert(!empty.context && !empty.monotonic_ns && !empty.with_surface);
    d2r_cine_surface_provider_bridge bad = bridge; bad.current_lock = NULL;
    empty = d2r_cine_surface_provider_bridge_services(&bad); assert(!empty.with_surface);
    assert(!pthread_mutex_lock(&gate));
    d2r_cine_playback_provider *p = d2r_cine_playback_provider_create(g_mem,
        0x40000000, 8, D2R_CINE_COPY_LIMIT, &config); assert(p);
    assert(!pthread_mutex_unlock(&gate));
    d2r_bink_playback cb = d2r_cine_playback_provider_callbacks(p);
    uint32_t h = file_open(), args[2] = {h, 0x00800000};
    assert(invoke(9, args, 2, 55) == 0); /* Explicit opt-in only. */
    assert(!d2r_audio_set_bink_playback(&cb));
    assert(!pthread_mutex_lock(&gate));
    uint32_t obj = invoke(9, args, 2, 55); assert(obj == 0x40000000);
    assert(!pthread_mutex_unlock(&gate));
    assert(d2r_CloseHandle(h)); args[0] = obj;
    uint32_t width = d2r_load32(g_mem, obj, 0), height = d2r_load32(g_mem, obj+4, 0);
    uint32_t frames = d2r_load32(g_mem, obj+8, 0); assert(frames > 1 && frames <= 256);
    assert(width + 2 <= spec.width && height + 2 <= spec.height);
    d2r_cine *reference = NULL; char error[256];
    assert(!d2r_cine_open_memory(&reference, bytes, (size_t)length, error, sizeof error));
    d2r_cine_bink_metadata exact; assert(!d2r_cine_get_bink_metadata(reference, &exact));
    uint32_t mapped = (spec.capacity + 4095) & ~4095u;
    uint8_t *pixels = d2r_mem_host_ptr(g_mem, spec.base, mapped); assert(pixels);
    uint32_t copy[] = {obj, spec.base, (uint32_t)spec.pitch, UINT32_MAX, 1, 1, 2};
    memset(pixels, 0xa5, mapped);
    assert(invoke(7, args, 1, 55) == 0);
    routed_failure(5, copy, 7, "BinkCopyToBuffer:"); /* No active lock. */
    unchanged(pixels, mapped); unpinned();
    assert(!d2r_cine_surface_owner_lock(owner, &identity, &current));
    assert(config.with_surface(config.context, g_mem, spec.base, spec.pitch, failed_use, &uses) == 0);
    assert(uses == 1); unpinned(); /* -7 is callback result, not admission failure. */
    for (uint32_t frame = 1; frame <= frames; ++frame) {
        now = 100 + (uint64_t)(frame-1)*1000000000u*exact.rate_den/exact.rate_num;
        assert(invoke(12, args, 1, 55) == 0); assert(invoke(7, args, 1, 55) == 0);
        const uint8_t *rgba = reference_frame(reference);
        for (unsigned order = 0; order < 2; ++order) {
            memset(pixels, 0xa5, mapped); copy[6] = 2 | (order << 16);
            assert(invoke(5, copy, 7, 55) == 1); unpinned();
            for (uint32_t i = 0; i < mapped; ++i) {
                uint32_t y = i/(uint32_t)spec.pitch, x = i%(uint32_t)spec.pitch;
                uint8_t want = 0xa5;
                if (y >= 1 && y <= height && x >= 4 && x < 4+width*4) {
                    unsigned ch = (x-4)%4;
                    want = ch == 3 ? 0 : rgba[((size_t)(y-1)*width+(x-4)/4)*4+(order ? ch : 2-ch)];
                }
                assert(pixels[i] == want);
            }
        }
        assert(invoke(8, args, 1, 123) == 123);
    }
    memset(pixels, 0xa5, mapped);
    /* Failure INSIDE provider's scoped copy: no write and no leaked owner pin. */
    copy[4] = UINT32_MAX; routed_failure(5, copy, 7, "BinkCopyToBuffer:"); copy[4] = 1;
    assert(cb.copy(p, g_mem, obj, spec.base, spec.pitch, 0, UINT32_MAX, 1, 2) == -1);
    unchanged(pixels, mapped); unpinned();
    d2r_cine_surface_lock stale = current;
    assert(!d2r_cine_surface_owner_unlock(owner, &identity, current));
    routed_failure(5, copy, 7, "BinkCopyToBuffer:");
    assert(!d2r_cine_surface_owner_lock(owner, &identity, &current));
    d2r_cine_surface_lock fresh = current; current = stale;
    routed_failure(5, copy, 7, "BinkCopyToBuffer:");
    current = fresh; bridge.owner_context = &wrong_identity;
    assert(config.with_surface(config.context, g_mem, spec.base, spec.pitch, failed_use, &uses) == -1);
    assert(uses == 1); bridge.owner_context = &identity;
    assert(config.with_surface(config.context, g_mem, spec.base+4, spec.pitch, failed_use, &uses) == -1);
    assert(config.with_surface(config.context, g_mem, spec.base, spec.pitch+4, failed_use, &uses) == -1);
    unchanged(pixels, mapped); unpinned();
    /* Release and reuse at identical address must reject the prior allocation. */
    assert(!d2r_cine_surface_owner_release(owner));
    assert(!d2r_cine_surface_owner_allocate(owner, &spec));
    assert(!d2r_cine_surface_owner_lock(owner, &identity, &fresh));
    routed_failure(5, copy, 7, "BinkCopyToBuffer:"); current = fresh;
    assert(invoke(5, copy, 7, 55) == 1);
    /* Closed owner stays alive through provider teardown and fails closed. */
    assert(!d2r_cine_surface_owner_close(owner));
    assert(!d2r_mem_is_mapped(g_mem, spec.base, 1));
    routed_failure(5, copy, 7, "BinkCopyToBuffer:"); unpinned();
    d2r_cine_close(reference); free(bytes);
    /* Guest is quiescent; removal precedes provider destruction. Leave movie
     * open so provider destruction must release the actual decoder session. */
    assert(!d2r_audio_set_bink_playback(NULL));
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_cine_playback_provider_destroy(p));
    assert(!pthread_mutex_unlock(&gate));
#ifndef D2R_CINE_BINDING_REAL
    assert(opens == closes);
#endif
    h = file_open(); args[0] = h; args[1] = 0x00800000;
    assert(invoke(9, args, 2, 55) == 0); assert(d2r_CloseHandle(h));
    assert(!d2r_cine_surface_owner_destroy(owner));
    assert(!ntraps && !failures);
    d2r_teb_install(NULL); d2r_dispatch_shutdown(); memset(&g_c, 0, sizeof g_c);
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_pe_destroy(img)); assert(!d2r_mem_destroy(g_mem)); g_mem = NULL;
    assert(!pthread_mutex_unlock(&gate)); assert(!pthread_mutex_destroy(&gate));
#ifdef D2R_CINE_BINDING_REAL
    printf("real composition: PASS frames=%u IAT/provider/FFmpeg/owner pixels and guards\n", frames);
#else
    printf("authored composition: PASS frames=%u IAT/provider/decoder-bridge/owner pixels and guards\n", frames);
#endif
    puts("composition: PASS unlocked/stale/context/address/pitch/reallocation/callback-failure/pin-release/teardown");
    return 0;
}
