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

/* Capture the actual registered shim bodies; the existing audio_stub_test
 * separately exercises real IAT/dispatcher stdcall routing. */
static d2r_shim_fn open_shim, close_shim, frame_shim;
int d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                      uint32_t nargs, d2r_conv conv) {
    (void)dll;
    assert(conv == D2R_CONV_STDCALL);
    if (!strcmp(name, "_BinkOpen@8")) { assert(nargs == 2); open_shim = fn; }
    if (!strcmp(name, "_BinkClose@4")) { assert(nargs == 1); close_shim = fn; }
    if (!strcmp(name, "_BinkDoFrame@4")) frame_shim = fn;
    return 0;
}
int d2r_register_shim_ordinal(const char *dll, uint32_t ord, d2r_shim_fn fn,
                              uint32_t nargs, d2r_conv conv) {
    (void)dll; (void)ord; (void)fn; (void)nargs; (void)conv; return 0;
}
int d2r_register_shim_ex(const char *dll, const char *name, d2r_shim_fn fn,
                         uint32_t nargs, d2r_conv conv, const char *lane,
                         const char *reason, d2r_shim_level level) {
    (void)lane; (void)reason; (void)level;
    return d2r_register_shim(dll, name, fn, nargs, conv);
}
int d2r_register_shim_ordinal_ex(const char *dll, uint32_t ord, d2r_shim_fn fn,
                                 uint32_t nargs, d2r_conv conv, const char *lane,
                                 const char *reason, d2r_shim_level level) {
    (void)lane; (void)reason; (void)level;
    return d2r_register_shim_ordinal(dll, ord, fn, nargs, conv);
}
void d2r_trap(const char *what, uint32_t pc) {
    (void)what; (void)pc; assert(0);
}
uint32_t d2r_thread_entry_hook(uint32_t start, uint32_t param) {
    (void)start; (void)param; assert(0); return 0;
}
static unsigned opens, closes;
static int mode;
typedef struct session { const uint8_t *bytes; size_t size; } session;
static int backend_open(void *ctx, const uint8_t *bytes, size_t size,
                        void **out, d2r_cine_binding_info *info) {
    (void)ctx;
    ++opens;
    assert(size == 5 && !memcmp(bytes, "MOVIE", 5));
    if (mode == 1) return -1;
    if (mode == 7) return 0; /* invalid successful backend without session */
    session *s = malloc(sizeof *s);
    assert(s);
    *s = (session){bytes, size};
    *out = s;
    *info = (d2r_cine_binding_info){640, 480, 17, 0};
    if (mode == 2) return -1; /* partial decoder failure */
    if (mode == 3) info->header_dimension_mode = UINT32_MAX;
    if (mode == 4) info->header_dimension_mode = 0x10000000;
    if (mode == 5) info->total_frames = 0;
    if (mode == 6) info->width = 0;
    return 0;
}
static void backend_close(void *ctx, void *decoder) {
    (void)ctx;
    session *s = decoder;
    assert(s->size == 5 && !memcmp(s->bytes, "MOVIE", 5));
    ++closes;
    free(s);
}
static uint32_t open_at_origin(d2r_cpu *cpu, uint32_t file) {
    assert(d2r_SetFilePointer(file, 7, NULL, D2R_FILE_BEGIN) == 7);
    uint32_t a[] = {file, 0x00800000};
    return open_shim(cpu, a);
}
static void close_object(d2r_cpu *cpu, uint32_t object) {
    uint32_t a[] = {object};
    d2r_reg_put(cpu, D2R_REG_EAX, 4, 0xcafe1234);
    assert(close_shim(cpu, a) == 0xcafe1234);
}
int main(void) {
    char dir[] = "/tmp/d2r-bink-XXXXXX", path[256];
    assert(mkdtemp(dir));
    snprintf(path, sizeof path, "%s/movie", dir);
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite("ARCHIVEMOVIE", 1, 12, f) == 12); assert(!fclose(f));
    d2r_file_set_root(dir);
    uint32_t h = d2r_CreateFileA("movie", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    assert(h != D2R_INVALID_HANDLE);
    d2r_memory *mem = d2r_mem_reserve(); assert(mem);
    d2r_cpu cpu = {0}; cpu.mem = mem;
    d2r_cine_binding_backend backend = {NULL, backend_open, backend_close};
    d2r_cine_binding *b = d2r_cine_binding_create(mem, 0x40000000, 8, 64, &backend);
    assert(b);
    assert(!d2r_register_audio_stubs());
    uint32_t a[] = {h, 0x00800000};
    assert(open_shim(&cpu, a) == 0 && opens == 0); /* disabled default */
    d2r_bink_lifecycle callbacks = d2r_cine_binding_callbacks(b);
    d2r_bink_lifecycle bad = {0};
    assert(d2r_audio_set_bink_lifecycle(&bad) == -1);
    assert(!d2r_audio_set_bink_lifecycle(&callbacks));
    const uint32_t rejected[] = {0, 0x04000000, 0x04800000, 0x10800000,
                                 0x30800000, 0x40800000, 0x00800001};
    for (size_t i = 0; i < sizeof rejected / sizeof *rejected; ++i) {
        a[1] = rejected[i]; assert(!open_shim(&cpu, a));
    }
    assert(opens == 0);
    a[1] = 0x00800000;
    a[0] = 0x40000000; assert(!open_shim(&cpu, a)); /* never guest pointer */
    a[0] = h;
    d2r_memory *other = d2r_mem_reserve(); assert(other);
    d2r_cpu other_cpu = {0}; other_cpu.mem = other;
    assert(!open_shim(&other_cpu, a));
    assert(!d2r_mem_destroy(other));
    close_object(&cpu, 0); close_object(&cpu, 0xdeadbeef);
    assert(closes == 0);
    uint8_t *copy = (void *)1; size_t len = 7;
    assert(!d2r_file_copy_borrowed_tail(h, 4, &copy, &len));
    assert(!copy && !len && d2r_SetFilePointer(h, 0, NULL, D2R_FILE_CURRENT) == 0);
    uint32_t obj = open_at_origin(&cpu, h);
    assert(obj == 0x40000000 && opens == 1);
    assert(d2r_load32(mem, obj, 0) == 640);
    assert(d2r_load32(mem, obj + 4, 0) == 480);
    assert(d2r_load32(mem, obj + 8, 0) == 17);
    assert(d2r_load32(mem, obj + 12, 0) == 1);
    assert(d2r_SetFilePointer(h, 0, NULL, D2R_FILE_CURRENT) == 12);
    assert(frame_shim(&cpu, &obj) == 0); /* still unsupported */
    assert(d2r_CloseHandle(h)); /* copy survives caller closing early */
    close_object(&cpu, obj); close_object(&cpu, obj);
    assert(closes == 1 && !d2r_mem_is_mapped(mem, obj, 16));
    a[0] = h; a[1] = 0x00800000; assert(!open_shim(&cpu, a));
    assert(!d2r_CloseHandle(h));
    h = d2r_CreateFileA("movie", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    for (mode = 1; mode <= 7; ++mode) {
        unsigned before = closes;
        assert(!open_at_origin(&cpu, h));
        assert(closes == before + (mode != 1 && mode != 7));
        assert(d2r_GetFileType(h) == 1); /* failed open never owns file */
    }
    mode = 0;
    uint32_t next = open_at_origin(&cpu, h);
    assert(next == obj + 4096);
    unsigned before = closes;
    close_object(&cpu, obj); assert(closes == before);
    d2r_registry_reset(); /* file table destroyed, retained copy still valid */
    assert(!d2r_cine_binding_reset(b)); assert(closes == before + 1);
    assert(!d2r_cine_binding_reset(b)); assert(closes == before + 1);
    assert(!d2r_mem_is_mapped(mem, next, 16));
    a[0] = h; assert(!open_shim(&cpu, a));
    d2r_file_set_root(dir);
    h = d2r_CreateFileA("movie", D2R_GENERIC_WRITE, 0, D2R_OPEN_EXISTING, 0);
    assert(!d2r_file_copy_borrowed_tail(h, 64, &copy, &len));
    assert(d2r_CloseHandle(h));
    h = d2r_CreateFileA("movie", D2R_GENERIC_READ, 0, D2R_OPEN_EXISTING, 0);
    next = open_at_origin(&cpu, h); assert(next == obj + 8192);
    close_object(&cpu, obj); assert(d2r_mem_is_mapped(mem, next, 16));
    assert(d2r_GetFileType(h) == 1);
    /* Exhaustion is bounded and reset must never recycle an old address. */
    for (unsigned i = 3; i < 8; ++i) {
        uint32_t live = open_at_origin(&cpu, h);
        assert(live == obj + i * 4096u);
        close_object(&cpu, live);
    }
    before = opens;
    assert(!open_at_origin(&cpu, h) && opens == before);
    before = closes;
    assert(!d2r_mem_destroy(mem)); /* owner fallback, source memory retained */
    assert(closes == before + 1);
    assert(!d2r_cine_binding_reset(b));
    assert(!d2r_audio_set_bink_lifecycle(NULL));
    assert(!d2r_cine_binding_destroy(b));
    assert(d2r_CloseHandle(h));
    d2r_registry_reset();
    assert(!unlink(path)); assert(!rmdir(dir));
    puts("bink lifecycle: PASS (origin, ownership, flags, metadata, rollback, reset, stale object, arena cleanup)");
    return 0;
}
