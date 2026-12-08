#define _POSIX_C_SOURCE 200809L
#include "apple_resources.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef D2R_RESOURCE_TEST_WRAP
static int fail_reserve, fail_destroy, reserves, destroys;
d2r_memory *__real_d2r_mem_reserve(void);
int __real_d2r_mem_destroy(d2r_memory *memory);
d2r_memory *__wrap_d2r_mem_reserve(void) {
    ++reserves;
    if (fail_reserve) { fail_reserve = 0; return NULL; }
    return __real_d2r_mem_reserve();
}
int __wrap_d2r_mem_destroy(d2r_memory *memory) {
    ++destroys;
    if (fail_destroy) { fail_destroy = 0; return -1; }
    return __real_d2r_mem_destroy(memory);
}
#endif
static unsigned char pe[1024];
static void put16(size_t i, unsigned v) { pe[i] = v; pe[i + 1] = v >> 8; }
static void put32(size_t i, unsigned v) { put16(i, v); put16(i + 2, v >> 16); }
static void make_pe(void) {
    memset(pe, 0, sizeof pe);
    memcpy(pe, "MZ", 2); put32(60, 64); memcpy(pe + 64, "PE", 2);
    put16(68, 0x14c); put16(70, 1); put16(84, 224); put16(86, 0x102);
    put16(88, 0x10b); put32(88 + 16, 0x1000); put32(88 + 28, 0x400000);
    put32(88 + 32, 0x1000); put32(88 + 36, 0x200);
    put32(88 + 56, 0x2000); put32(88 + 60, 0x200); put32(88 + 92, 16);
    memcpy(pe + 312, ".data", 5); put32(320, 0x1000); put32(324, 0x1000);
    put32(328, 0x200); put32(332, 0x200); put32(348, 0xc0000040);
    memcpy(pe + 512, "authored resource fixture", 25);
}
static void path_for(char *out, size_t n, const char *root, const char *name) {
    int written = snprintf(out, n, "%s/%s", root, name);
    assert(written > 0 && (size_t)written < n);
}
static void write_file(const char *root, const char *name, const void *bytes, size_t n) {
    char path[1024]; path_for(path, sizeof path, root, name);
    FILE *f = fopen(path, "wb"); assert(f);
    assert(fwrite(bytes, 1, n, f) == n); assert(!fclose(f));
}
static int verify(const void *bytes, size_t n, void *user, char *error, size_t capacity) {
    (void)error; (void)capacity;
    ++*(int *)user;
    return n == sizeof pe && !memcmp(bytes, pe, n);
}
static int reject(const void *bytes, size_t n, void *user, char *error, size_t capacity) {
    (void)bytes; (void)n; (void)user; (void)error; (void)capacity;
    return 0;
}
int main(int argc, char **argv) {
    assert(argc == 2); /* Parent is an ignored/private output directory. */
    char root[1024], path[1024], error[256];
    path_for(root, sizeof root, argv[1], "resources-XXXXXX"); assert(mkdtemp(root));
    d2r_apple_resources r = {0}; int calls = 0;
    assert(d2r_apple_resources_destroy(NULL, NULL, 0));
    assert(d2r_apple_resources_destroy(&r, NULL, 0));
    assert(!d2r_apple_resources_prepare(NULL, root, verify, &calls, error, sizeof error));
    assert(!d2r_apple_resources_prepare(&r, root, NULL, NULL, error, sizeof error));
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, error, sizeof error));
    assert(r.assets.missing && !r.memory && !calls);
    /* Authored tools/mpq.py build_mpq([]), without its 512-byte alignment prefix.
     * Contains only an empty listfile; no game or extracted archive bytes. */
    static const unsigned char archive[] = {0x4d,0x50,0x51,0x1a,0x20,0x00,0x00,0x00,0x42,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x32,0x00,0x00,0x00,0x22,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x0d,0x0a,0xab,0x67,0x48,0x3d,0xa3,0xd3,0x08,0xca,0xd7,0xba,0x35,0xf8,0x0d,0x72,0x33,0xe9,0xdc,0xb6,0x59,0x7b,0x4f,0x07,0xa9,0x2b,0x1c,0xc0,0x40,0x59,0x47,0x26,0x68,0x25};
    for (size_t i = 0; i < d2r_apple_asset_count; ++i)
        if (d2r_apple_assets[i].required && strcmp(d2r_apple_assets[i].name, "Game.exe")
            && strcmp(d2r_apple_assets[i].name, "D2.LNG"))
            write_file(root, d2r_apple_assets[i].name, archive, sizeof archive);
    make_pe(); write_file(root, "Game.exe", pe, sizeof pe);
    /* Gap A6 made D2.LNG a required PE32 datafile (the guest's
     * LoadLibraryExA(…, LOAD_LIBRARY_AS_DATAFILE) module): structural
     * validation only — the identity gate stays Game.exe's, so the same
     * synthetic PE passes here while the MPQ fixture bytes would not. */
    write_file(root, "D2.LNG", pe, sizeof pe);
    assert(!d2r_apple_resources_prepare(&r, root, reject, NULL, error, sizeof error));
    assert(strstr(error, "identity") && !r.memory);
    write_file(root, "d2video.mpq", "bad", 3);
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, NULL, 0));
    assert(r.assets.invalid && !calls);
    path_for(path, sizeof path, root, "d2video.mpq"); assert(!unlink(path));
    path_for(path, sizeof path, root, "Game.exe"); assert(!unlink(path));
    assert(!symlink("d2data.mpq", path));
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, NULL, 0));
    assert(!unlink(path)); write_file(root, "Game.exe", pe, sizeof pe);
    assert(!truncate(path, (off_t)D2R_APPLE_RESOURCE_PE_LIMIT + 1));
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, error, sizeof error));
    assert(strstr(error, "64 MiB") && !calls);
    write_file(root, "Game.exe", pe, sizeof pe);
#ifdef D2R_RESOURCE_TEST_WRAP
    fail_reserve = 1;
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, error, sizeof error));
    assert(r.state == D2R_APPLE_RESOURCES_EMPTY && !r.memory);
#endif
    /* Header passes asset sniff, but the section extends outside SizeOfImage. */
    put32(320, 0x9000); write_file(root, "Game.exe", pe, sizeof pe);
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, error, sizeof error));
    assert(error[0] && r.state == D2R_APPLE_RESOURCES_EMPTY && !r.memory && !r.image);
#ifdef D2R_RESOURCE_TEST_WRAP
    fail_destroy = 1;
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, error, sizeof error));
    assert(r.state == D2R_APPLE_RESOURCES_CLEANUP_REQUIRED && r.memory && !r.image);
    d2r_memory *retained = r.memory; int before = reserves;
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, NULL, 0));
    assert(r.memory == retained && reserves == before);
    assert(d2r_apple_resources_destroy(&r, NULL, 0));
#endif
    /* Fails import decoding after image allocation/mapping, exercising the
     * loader's attached-record cleanup as well as the coordinator's arena. */
    make_pe(); put32(88 + 104, 0x1000); put32(88 + 108, 40);
    write_file(root, "Game.exe", pe, sizeof pe);
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, error, sizeof error));
    assert(error[0] && !r.memory && !r.image);
#ifdef D2R_RESOURCE_TEST_WRAP
    fail_destroy = 1;
    assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, error, sizeof error));
    assert(r.state == D2R_APPLE_RESOURCES_CLEANUP_REQUIRED && r.memory);
    assert(d2r_apple_resources_destroy(&r, NULL, 0));
#endif
    make_pe(); write_file(root, "Game.exe", pe, sizeof pe);
    for (int i = 0; i < 3; ++i) {
        assert(d2r_apple_resources_prepare(&r, root, verify, &calls, error, sizeof error));
        assert(!error[0] && r.state == D2R_APPLE_RESOURCES_PREPARED && r.image && r.memory);
        assert(d2r_pe_base(r.image) == 0x400000 && d2r_pe_entry(r.image) == 0x401000);
        assert(d2r_load8(r.memory, 0x401000, 0) == 'a');
        d2r_memory *memory = r.memory; d2r_pe_image *image = r.image;
        assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, NULL, 0));
        assert(r.memory == memory && r.image == image && r.state == D2R_APPLE_RESOURCES_PREPARED);
#ifdef D2R_RESOURCE_TEST_WRAP
        fail_destroy = 1;
        assert(!d2r_apple_resources_destroy(&r, error, sizeof error));
        assert(r.memory == memory && r.image == image && r.state == D2R_APPLE_RESOURCES_CLEANUP_REQUIRED);
        assert(!d2r_apple_resources_prepare(&r, root, verify, &calls, NULL, 0));
#endif
        assert(d2r_apple_resources_destroy(&r, error, sizeof error));
        assert(!r.memory && !r.image && !r.assets.present && r.state == D2R_APPLE_RESOURCES_EMPTY);
        assert(d2r_apple_resources_destroy(&r, NULL, 0));
    }
    for (size_t i = 0; i < d2r_apple_asset_count; ++i) {
        path_for(path, sizeof path, root, d2r_apple_assets[i].name);
        if (d2r_apple_assets[i].required) assert(!unlink(path));
    }
    assert(!rmdir(root));
#ifdef D2R_RESOURCE_TEST_WRAP
    assert(reserves == 8 && destroys == 12);
    puts("apple resources: PASS (injected reserve/release failure, retained ownership/retry)");
#endif
    puts("apple resources: PASS (authored assets/PE, identity/size/invalid inputs, mapping, repeated prepare/destroy)");
    return 0;
}
