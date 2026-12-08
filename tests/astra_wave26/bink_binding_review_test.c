#define _POSIX_C_SOURCE 200809L
#include "cine_binding.h"
#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/winshim.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Registration capture only; no decoder or playback is simulated. The backend
 * supplies authored contract metadata to exercise the real binding/Winshim. */
static d2r_shim_fn open_import, close_import;
int d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                      uint32_t nargs, d2r_conv conv) {
    (void)dll;
    if (!strcmp(name, "_BinkOpen@8")) {
        assert(nargs == 2 && conv == D2R_CONV_STDCALL); open_import = fn;
    }
    if (!strcmp(name, "_BinkClose@4")) {
        assert(nargs == 1 && conv == D2R_CONV_STDCALL); close_import = fn;
    }
    return 0;
}
int d2r_register_shim_ordinal(const char *dll, uint32_t ordinal,
                             d2r_shim_fn fn, uint32_t nargs, d2r_conv conv) {
    (void)dll; (void)ordinal; (void)fn; (void)nargs; (void)conv; return 0;
}
void d2r_trap(const char *what, uint32_t pc) {
    (void)what; (void)pc; abort();
}
uint32_t d2r_thread_entry_hook(uint32_t start, uint32_t param) {
    (void)start; (void)param; abort();
}
enum scenario { ABSENT_BOTH, ABSENT_FRAMES, ABSENT_MODE, NONZERO_MODE,
                PARTIAL_FAILURE, NO_SESSION, COMPLETE };
typedef struct review {
    enum scenario scenario;
    unsigned opens, closes;
    const uint8_t *retained;
} review;
static const uint8_t movie[] = {'a', 0, 'u', 't', 'h', 'o', 'r'};
static int open_backend(void *context, const uint8_t *bytes, size_t size,
                        void **session, d2r_cine_binding_info *info) {
    review *r = context;
    ++r->opens;
    assert(size == sizeof movie && !memcmp(bytes, movie, size));
    assert(!*session && !info->total_frames &&
           info->header_dimension_mode == UINT32_MAX);
    info->width = 320; info->height = 200;
    if (r->scenario != ABSENT_BOTH && r->scenario != ABSENT_FRAMES)
        info->total_frames = 19;
    if (r->scenario != ABSENT_BOTH && r->scenario != ABSENT_MODE)
        info->header_dimension_mode = r->scenario == NONZERO_MODE ? 0x10000000 : 0;
    if (r->scenario == NO_SESSION) return 0;
    r->retained = bytes;
    *session = r;
    return r->scenario == PARTIAL_FAILURE ? -1 : 0;
}
static void close_backend(void *context, void *session) {
    review *r = context;
    assert(session == r && r->retained);
    assert(!memcmp(r->retained, movie, sizeof movie));
    ++r->closes; r->retained = NULL;
}
static void write_source(const char *path, int replacement) {
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite("prefix!", 1, 7, f) == 7);
    assert(fwrite(replacement ? (const void *)"REPLACE" : movie,
                  1, sizeof movie, f) == sizeof movie);
    assert(!fclose(f));
}
int main(void) {
    char dir[] = "/tmp/d2r-bink-review-XXXXXX", path[256], old[256];
    assert(mkdtemp(dir));
    snprintf(path, sizeof path, "%s/movie", dir);
    snprintf(old, sizeof old, "%s/original", dir);
    write_source(path, 0); d2r_file_set_root(dir);
    uint32_t file = d2r_CreateFileA("movie", D2R_GENERIC_READ, 0,
                                    D2R_OPEN_EXISTING, 0);
    assert(file != D2R_INVALID_HANDLE);
    /* Path reopening would read different bytes: original inode stays open. */
    assert(!rename(path, old)); write_source(path, 1);
    d2r_memory *mem = d2r_mem_reserve(); assert(mem);
    d2r_cpu cpu = {0}; cpu.mem = mem;
    review r = {0};
    d2r_cine_binding_backend backend = {&r, open_backend, close_backend};
    const uint32_t base = 0x42000000;
    assert(!d2r_cine_binding_create(mem, base, 2, 64, NULL));
    d2r_cine_binding_backend incomplete = backend; incomplete.close = NULL;
    assert(!d2r_cine_binding_create(mem, base, 2, 64, &incomplete));
    incomplete = backend; incomplete.open = NULL;
    assert(!d2r_cine_binding_create(mem, base, 2, 64, &incomplete));
    d2r_cine_binding *b = d2r_cine_binding_create(mem, base, 2, 64, &backend);
    assert(b && !d2r_register_audio_stubs());
    uint32_t args[] = {file, 0x00800000};
    assert(!open_import(&cpu, args) && !r.opens);
    d2r_bink_lifecycle cb = d2r_cine_binding_callbacks(b);
    assert(!d2r_audio_set_bink_lifecycle(&cb));
    assert(d2r_SetFilePointer(file, 7, NULL, D2R_FILE_BEGIN) == 7);
    args[1] |= 1; assert(!open_import(&cpu, args) && !r.opens);
    assert(d2r_SetFilePointer(file, 0, NULL, D2R_FILE_CURRENT) == 7);
    args[1] = 0x00800000;
    for (r.scenario = ABSENT_BOTH; r.scenario < COMPLETE; ++r.scenario) {
        unsigned before = r.closes;
        assert(d2r_SetFilePointer(file, 7, NULL, D2R_FILE_BEGIN) == 7);
        assert(!open_import(&cpu, args));
        assert(r.closes == before + (r.scenario != NO_SESSION));
        assert(!r.retained && d2r_mem_is_free(mem, base, 8192));
        assert(d2r_GetFileType(file) == 1);
        assert(d2r_SetFilePointer(file, 0, NULL, D2R_FILE_CURRENT) == 14);
    }
    assert(d2r_SetFilePointer(file, 7, NULL, D2R_FILE_BEGIN) == 7);
    uint32_t object = open_import(&cpu, args);
    assert(object == base && r.opens == 7 && r.closes == 5);
    const uint32_t prefix[] = {320, 200, 19, 1};
    for (unsigned i = 0; i < 4; ++i)
        assert(d2r_load32(mem, object + i * 4, 0) == prefix[i]);
    assert(d2r_CloseHandle(file));
    uint32_t replacement = d2r_CreateFileA("movie", D2R_GENERIC_READ, 0,
                                           D2R_OPEN_EXISTING, 0);
    assert(replacement != D2R_INVALID_HANDLE);
    d2r_reg_put(&cpu, D2R_REG_EAX, 4, 0x87654321);
    assert(close_import(&cpu, &object) == 0x87654321);
    assert(r.closes == 6 && !r.retained && d2r_mem_is_free(mem, base, 4096));
    assert(d2r_GetFileType(replacement) == 1);
    assert(d2r_SetFilePointer(replacement, 0, NULL, D2R_FILE_CURRENT) == 0);
    assert(close_import(&cpu, &object) == 0x87654321 && r.closes == 6);
    assert(!d2r_audio_set_bink_lifecycle(NULL));
    assert(!d2r_cine_binding_destroy(b) && r.closes == 6);
    assert(!d2r_mem_destroy(mem)); assert(d2r_CloseHandle(replacement));
    d2r_registry_reset();
    assert(!unlink(path) && !unlink(old) && !rmdir(dir));
    puts("bink binding review: PASS (metadata gates independent; borrowed inode/origin; prefix; rollback; explicit backend; replacement handle preserved)");
    return 0;
}
