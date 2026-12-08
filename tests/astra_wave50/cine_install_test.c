/* Authored source-only integration fixture. The tiny raw decoder below is a
 * test seam, NOT Bink/FFmpeg codec evidence. All downstream modules are real. */
#include "d2r/teb.h"
#define d2r_teb_current fixture_teb_current
#define d2r_teb_install fixture_teb_install
#define main audio_stub_fixture_main
#include "../claude_wave4/audio_stub_test.c"
#undef main
#undef d2r_teb_current
#undef d2r_teb_install
#include "cine.h"
#include "cine_graphics_lock.h"
#include "game_cine_session.h"
#include "d2r/bink_smack_register.h"
#include "d2r/winshim.h"
#include <assert.h>
#include <errno.h>

/* Two distinct 3x2 RGBA frames, including nonopaque alpha. Expected RGB values
 * below are independent literals, not a second invocation of the decoder. */
static const uint8_t movie[] = {
    'R','A','W','2', 3,2,2,25,
    13,51,207,0, 42,51,200,77, 71,51,193,255,
    13,82,188,19, 42,82,181,128, 71,82,174,1,
    240,7,19,33, 6,222,81,0, 101,33,199,254,
    19,171,44,99, 90,12,33,77, 2,88,250,0
};
static const uint8_t expected_rgb[2][18] = {
    {13,51,207,42,51,200,71,51,193,13,82,188,42,82,181,71,82,174},
    {240,7,19,6,222,81,101,33,199,19,171,44,90,12,33,2,88,250}
};
struct d2r_cine { uint8_t frames[48]; unsigned next; };
static unsigned opens, closes, decodes;
static int teardown, callbacks_live;
int d2r_cine_open_memory(d2r_cine **out, const uint8_t *bytes, size_t n,
                         char *err, size_t cap)
{
    (void)err; (void)cap;
    *out = NULL;
    if (n != sizeof movie || memcmp(bytes, movie, 8)) return -1;
    d2r_cine *c = calloc(1, sizeof *c);
    if (!c) return -1;
    memcpy(c->frames, bytes + 8, sizeof c->frames);
    *out = c; ++opens; return 0;
}
void d2r_cine_close(d2r_cine *c) { if (c) { assert(!teardown || !callbacks_live); ++closes; free(c); } }
int d2r_cine_get_info(const d2r_cine *c, d2r_cine_info *out)
{
    assert(c); *out = (d2r_cine_info){0}; out->w = 3; out->h = 2;
    out->fps = 25; return 0;
}
int d2r_cine_get_bink_metadata(const d2r_cine *c, d2r_cine_bink_metadata *out)
{
    assert(c);
    *out = (d2r_cine_bink_metadata){
        .valid = D2R_CINE_BINK_EXACT_TOTAL_FRAMES |
                 D2R_CINE_BINK_HEADER_MODE_VERIFIED | D2R_CINE_BINK_EXACT_RATE,
        .total_frames = 2, .header_dimension_mode = 0,
        .rate_num = 25, .rate_den = 1};
    return 0; /* Authored metadata seam; no codec validation claim. */
}
const char *d2r_cine_errstr(const d2r_cine *c) { (void)c; return "raw fixture"; }
int d2r_cine_next(d2r_cine *c, int *kind, const uint8_t **rgba,
                   double *pts, const int16_t **pcm, int *n)
{
    *rgba = NULL; *pcm = NULL; *n = 0; *pts = c->next / 25.0;
    if (c->next == 2) return *kind = D2R_CINE_EOF;
    *rgba = c->frames + 24*c->next++; ++decodes;
    return *kind = D2R_CINE_VIDEO;
}

static int fail_registration, fail_unmap;
static unsigned registration_attempts;
int __real_d2r_register_shim(const char *, const char *, d2r_shim_fn,
                            uint32_t, d2r_conv);
int __wrap_d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                            uint32_t nargs, d2r_conv conv)
{
    if (fail_registration) {
        assert(!strcmp(dll, "binkw32.dll"));
        ++registration_attempts;
        /* Fail in the middle; both preceding and following rows must run. */
        if (!strcmp(name, "_BinkOpen@8")) return -1;
    }
    return __real_d2r_register_shim(dll, name, fn, nargs, conv);
}
int __real_d2r_register_shim_ex(const char *, const char *, d2r_shim_fn,
                                uint32_t, d2r_conv, const char *, const char *,
                                d2r_shim_level);
int __wrap_d2r_register_shim_ex(const char *dll, const char *name, d2r_shim_fn fn,
                                uint32_t nargs, d2r_conv conv, const char *lane,
                                const char *reason, d2r_shim_level level)
{
    if (fail_registration) {
        assert(!strcmp(dll, "binkw32.dll"));
        ++registration_attempts;
        /* Fail in the middle; both preceding and following rows must run. */
        if (!strcmp(name, "_BinkOpen@8")) return -1;
    }
    return __real_d2r_register_shim_ex(dll, name, fn, nargs, conv, lane, reason, level);
}
int __real_d2r_audio_set_bink_playback(const d2r_bink_playback *);
int __wrap_d2r_audio_set_bink_playback(const d2r_bink_playback *cb)
{
    int rc = __real_d2r_audio_set_bink_playback(cb);
    if (!rc) callbacks_live = cb != NULL;
    return rc;
}
int __real_d2r_mem_unmap(d2r_memory *, uint32_t, uint32_t);
int __wrap_d2r_mem_unmap(d2r_memory *m, uint32_t a, uint32_t n)
{
    if (fail_unmap && a == 0x40000000) { --fail_unmap; return -1; }
    return __real_d2r_mem_unmap(m, a, n);
}
static int clock_ns(void *ctx, uint64_t *out) { *out = *(uint64_t *)ctx; return 0; }
static uint32_t invoke(unsigned index, const uint32_t *args, unsigned n, uint32_t eax)
{
    int balanced = 0;
    d2r_reg_put(&g_c, D2R_REG_EAX, 4, eax);
    uint32_t result = call_import(index, args, n, &balanced);
    assert(balanced && !ntraps && !nmemtraps && !failures);
    return result;
}
/* Distinct registered routes, cached through the authored PE before install.
 * Cover every unrelated full-registrar row and both DSOUND ordinals. */
static uint32_t sentinel(d2r_cpu *c, const uint32_t *a)
{
    (void)c;
    return 0x57000000u | a[0];
}
static unsigned import_nargs(unsigned i)
{
    return i == I_DS1 ? 3 : i == I_DS2 ? 2 :
           (unsigned)k_real[i].stack_bytes / 4;
}
static int unrelated(unsigned i)
{
    return i < I_BINK0 || (i >= I_SMACK0 && i < I_SMACK_END);
}
static void register_sentinels(int all)
{
    for (unsigned i = 0; i < I_SMACK_END; ++i) {
        if (!all && !unrelated(i)) continue;
        if (g_imps[i].name)
            assert(!d2r_register_shim(g_imps[i].dll, g_imps[i].name,
                                     sentinel, import_nargs(i), D2R_CONV_STDCALL));
        else
            assert(!d2r_register_shim_ordinal(g_imps[i].dll, g_imps[i].ordinal,
                                     sentinel, import_nargs(i), D2R_CONV_STDCALL));
    }
}
static void check_sentinels(int all)
{
    for (unsigned i = 0; i < I_SMACK_END; ++i) {
        if (!all && !unrelated(i)) continue;
        uint32_t a[7] = {i + 1};
        assert(invoke(i, a, import_nargs(i), 55) == (0x57000000u | (i + 1)));
    }
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    char path[4096];
    assert(snprintf(path, sizeof path, "%s/movie.raw2", argv[1]) < (int)sizeof path);
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite(movie, 1, sizeof movie, f) == sizeof movie); assert(!fclose(f));
    d2r_file_set_root(argv[1]); d2r_pe_reset_thunk_region();
    g_mem = d2r_mem_reserve(); assert(g_mem);
    d2r_pe_image *img = NULL;
    assert(!d2r_pe_load(g_mem, pe, build_pe(), 0, &img));
    d2r_dispatch_init(g_mem, targets, 1);
    assert(!d2r_dispatch_add_image(img));
    /* Authored verified DSOUND contracts let the ordinal sentinels execute. */
    d2r_import_contract contracts[NK_REAL];
    memcpy(contracts, k_real, sizeof contracts);
    contracts[I_DS1] = k_dsound_verified[0];
    contracts[I_DS2] = k_dsound_verified[1];
    d2r_dispatch_set_contracts(contracts, NK_REAL);
    assert(!d2r_thread_setup_main(&g_c, g_mem));
    d2r_cpu_set_trap(count_trap, NULL);
    assert(!d2r_mem_map(g_mem, 0x20000000, 4096, D2R_PROT_READ | D2R_PROT_WRITE));
    pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
    int identity = 0; uint64_t now = 100;
    const d2r_cine_surface_spec spec = {0x10000000, 41, 3, 2, 20,
        D2R_CINE_SURFACE_PACKED32, D2R_CINE_SURFACE_TOP_DOWN, 0};
    d2r_cine_graphics *graphics = d2r_cine_graphics_create(g_mem, &identity,
        &gate, &spec, &now, clock_ns); assert(graphics);
    d2r_cine_playback_services services = d2r_cine_graphics_services(graphics);
    d2r_cine_playback_services bad = services; bad.with_surface = NULL;
    assert(!d2r_game_cine_session_create(g_mem, 0x40000000, 2, 1024, &bad));
    bad = services; bad.monotonic_ns = NULL;
    assert(!d2r_game_cine_session_create(g_mem, 0x40000000, 2, 1024, &bad));
    assert(!d2r_game_cine_session_create(g_mem, 0x40000000, 2, 1024, NULL));
    assert(!pthread_mutex_lock(&gate));
    d2r_game_cine_session *s = d2r_game_cine_session_create(g_mem,
        0x40000000, 2, 1024, &services); assert(s);
    d2r_game_cine_session *other = d2r_game_cine_session_create(g_mem,
        0x41000000, 2, 1024, &services); assert(other);
    assert(!pthread_mutex_unlock(&gate));
    uint32_t file = d2r_CreateFileA("movie.raw2", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    assert(file != D2R_INVALID_HANDLE);
    uint32_t args[] = {file, 0x00800000};
    assert(!d2r_register_bink_smack_stubs());
    register_sentinels(0); check_sentinels(0);
    assert(invoke(9, args, 2, 55) == 0 && opens == 0); /* bind/cache failure shim */
    assert(d2r_game_cine_session_install(s, 0) == -1 && !callbacks_live);
    assert(invoke(9, args, 2, 55) == 0);
    check_sentinels(0);
    assert(!pthread_mutex_lock(&gate));
    assert(!d2r_game_cine_session_install(s, D2R_GAME_CINE_REPLACE_AUDIO_STUBS_APPROVED));
    assert(callbacks_live);
    check_sentinels(0);
    assert(d2r_game_cine_session_install(s, 1) == -1);
    assert(d2r_game_cine_session_install(other, 1) == -1);
    /* Retiring an uninstalled sibling must not clear the active callbacks. */
    assert(!d2r_game_cine_session_try_close(&other) && !other && callbacks_live);
    check_sentinels(0);
    uint32_t invalid[] = {0xdeadbeef, 0x00800000};
    assert(invoke(9, invalid, 2, 55) == 0 && opens == 0);
    uint32_t obj = invoke(9, args, 2, 55);
    assert(obj == 0x40000000 && opens == 1);
    assert(!pthread_mutex_unlock(&gate));
    assert(d2r_CloseHandle(file)); /* decoder owns captured bytes */
    args[0] = obj;
    assert(!d2r_cine_graphics_lock_publish(graphics, &identity, 0x20000000));
    uint32_t copy[] = {obj, spec.base, 20, UINT32_MAX, 0, 0, 0x10002};
    for (unsigned frame = 0; frame < 2; ++frame) {
        if (frame) { assert(invoke(12, args, 1, 55) == 1); now += 40000000; }
        assert(invoke(12, args, 1, 55) == 0);
        assert(invoke(7, args, 1, 55) == 0);
        assert(invoke(7, args, 1, 55) == 0 && decodes == frame + 1);
        assert(!pthread_mutex_lock(&gate));
        memset(d2r_mem_host_ptr(g_mem, spec.base, 4096), 0xa5, 4096);
        assert(!pthread_mutex_unlock(&gate));
        assert(invoke(5, copy, 7, 55) == 1);
        const uint8_t *pixels = d2r_mem_host_ptr(g_mem, spec.base, 4096);
        for (unsigned i = 0; i < 4096; ++i) {
            unsigned y = i / 20, x = i % 20;
            unsigned want = 0xa5;
            if (y < 2 && x < 12)
                want = x % 4 == 3 ? 0 : expected_rgb[frame][(y * 3 + x / 4) * 3 + x % 4];
            assert(pixels[i] == want);
        }
        assert(invoke(8, args, 1, 123) == 123);
    }
    puts("PASS RAW2+IAT: failure-stub cache replaced; 2 frames, exact pixels/guards, clock, stdcall/EAX");
    /* Explicitly demonstrate forbidden later registration supersedes playback;
     * no hidden assumption that the global callback setter controls dispatch. */
    assert(!d2r_register_bink_smack_stubs());
    assert(invoke(5, copy, 7, 55) == 0);
    assert(invoke(8, args, 1, 123) == 0);
    /* The external failure registrar also replaced Smacker; reinstate our
     * unrelated sentinels before testing Bink-only restoration. */
    register_sentinels(0); check_sentinels(0);
    assert(!d2r_register_bink_playback_stubs());
    check_sentinels(0);
    assert(invoke(5, copy, 7, 55) == 1);
    assert(!d2r_cine_graphics_unlock(graphics, &identity));
    teardown = 1; fail_unmap = 1;
    assert(!pthread_mutex_lock(&gate));
    assert(d2r_game_cine_session_try_close(&s) == -1 && s);
    assert(!callbacks_live && opens == 1 && closes == 1);
    check_sentinels(0);
    assert(d2r_mem_is_mapped(g_mem, obj, 1));
    other = d2r_game_cine_session_create(g_mem, 0x42000000, 1, 1024, &services);
    assert(other && d2r_game_cine_session_install(other, 1) == -1);
    assert(d2r_game_cine_session_install(s, 1) == -1);
    assert(invoke(5, copy, 7, 55) == 0); /* uninstalled zero, no freed decoder access */
    assert(invoke(7, args, 1, 55) == 0);
    assert(invoke(12, args, 1, 55) == 0);
    assert(invoke(8, args, 1, 55) == 0);
    assert(invoke(4, args, 1, 55) == 0);
    assert(invoke(9, args, 2, 55) == 0);
    assert(!d2r_game_cine_session_try_close(&s) && !s);
    assert(!d2r_game_cine_session_try_close(&s));
    assert(closes == 1 && !d2r_mem_is_mapped(g_mem, obj, 1));
    check_sentinels(0);
    /* Cache distinct Bink routes too, then fail one real registration row. */
    register_sentinels(1); check_sentinels(1);
    fail_registration = 1;
    assert(d2r_game_cine_session_install(other, 1) == -1 && !callbacks_live);
    fail_registration = 0;
    assert(registration_attempts == 9);
    check_sentinels(0);
    for (unsigned i = I_BINK0; i < I_BINK_END; ++i) {
        uint32_t a[7] = {i + 1};
        assert(invoke(i, a, import_nargs(i), 55) ==
               (i == I_BINKOPEN ? (0x57000000u | (i + 1)) : 0));
    }
    assert(d2r_game_cine_session_install(other, 1) == -1);
    assert(!d2r_game_cine_session_try_close(&other));
    check_sentinels(0);
    /* Respect reset-before-reuse following partial registration failure. */
    d2r_shim_reset();
    register_sentinels(1); check_sentinels(1);
    other = d2r_game_cine_session_create(g_mem, 0x43000000, 1, 1024, &services);
    assert(other && !d2r_game_cine_session_install(other, 1) && callbacks_live);
    check_sentinels(0);
    assert(!d2r_game_cine_session_try_close(&other) && !callbacks_live);
    check_sentinels(0);
    /* All nine previously cached Bink sentinels were replaced, including the
     * three non-playback defaults. Closed callbacks cannot reach freed state. */
    for (unsigned i = I_BINK0; i < I_BINK_END; ++i) {
        uint32_t a[7] = {0xdeadbeef};
        assert(invoke(i, a, import_nargs(i), 55) == 0);
    }
    assert(!pthread_mutex_unlock(&gate));
    assert(!d2r_cine_graphics_destroy(graphics));
    d2r_teb_install(NULL); d2r_dispatch_shutdown(); memset(&g_c, 0, sizeof g_c);
    assert(!d2r_pe_destroy(img)); assert(!d2r_mem_destroy(g_mem)); g_mem = NULL;
    assert(!pthread_mutex_destroy(&gate));
    assert(!ntraps && !nmemtraps && !failures);
    puts("PASS precedence: later failure registrar wins; restoring Bink routes restores provider");
    puts("PASS isolation: cached DirectDraw/Smacker/DSound routes survive install, failure, retry and close; all nine Bink rows attempted");
    puts("PASS lifecycle: required services, exclusive install, uninstall before decoder close, retry, partial registration");
    return 0;
}
