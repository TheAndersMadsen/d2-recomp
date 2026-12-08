/* Authored-only integration test. Linux GNU ld wrappers observe real ownership.
 * Build recipe and negative controls: docs/fleet/RESOURCE_CYCLE_RESULTS.md.
 * Deliberately no reserve/release failure injection or session lifecycle. */
#define _POSIX_C_SOURCE 200809L
#include "apple_resources.h"
#include "d2r/mpq.h"
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *fixture_root;
static unsigned baseline_fds;
static unsigned fd_count(void) {
    DIR *dir = opendir("/proc/self/fd"); assert(dir);
    unsigned count = 0; struct dirent *entry;
    while ((entry = readdir(dir)))
        if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, "..")) ++count;
    assert(!closedir(dir)); return count;
}
static void no_archive_handles(void) {
    assert(fd_count() == baseline_fds);
    FILE *maps = fopen("/proc/self/maps", "r"); assert(maps);
    char line[4096];
    while (fgets(line, sizeof line, maps)) assert(!strstr(line, fixture_root));
    assert(!ferror(maps)); assert(!fclose(maps));
}

static unsigned opens, closes, attempts, reserves, destroys, identities;
static d2r_mpq_archive *live_archive;
int __real_d2r_mpq_open(d2r_mpq_archive **out, const char *path);
void __real_d2r_mpq_close(d2r_mpq_archive *archive);
d2r_memory *__real_d2r_mem_reserve(void);
int __real_d2r_mem_destroy(d2r_memory *memory);
int __wrap_d2r_mpq_open(d2r_mpq_archive **out, const char *path) {
    assert(!live_archive); /* Scanner must close each archive before the next. */
    ++attempts;
    int rc = __real_d2r_mpq_open(out, path);
    if (rc == D2R_MPQ_OK) { assert(*out); live_archive = *out; ++opens; }
    else assert(!*out);
    return rc;
}
void __wrap_d2r_mpq_close(d2r_mpq_archive *archive) {
    assert(archive && archive == live_archive);
    __real_d2r_mpq_close(archive);
    live_archive = NULL;
    ++closes;
}
d2r_memory *__wrap_d2r_mem_reserve(void) {
    d2r_memory *memory = __real_d2r_mem_reserve();
    if (memory) ++reserves;
    return memory;
}
int __wrap_d2r_mem_destroy(d2r_memory *memory) {
    int rc = __real_d2r_mem_destroy(memory);
    if (!rc && memory) ++destroys;
    return rc;
}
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
    (void)user;
    ++identities;
    assert(!live_archive && opens == closes);
    if (n == sizeof pe && !memcmp(bytes, pe, n)) return 1;
    if (error && capacity) snprintf(error, capacity, "authored PE identity mismatch");
    return 0;
}
static uint32_t bit(const char *name) {
    int i = d2r_apple_asset_index(name); assert(i >= 0 && i < 32);
    return 1u << i;
}
static void remove_file(const char *root, const char *name) {
    char path[1024]; path_for(path, sizeof path, root, name); assert(!unlink(path));
}
static void empty(const d2r_apple_resources *r) {
    assert(r->state == D2R_APPLE_RESOURCES_EMPTY && !r->memory && !r->image);
    assert(opens == closes && !live_archive && reserves == destroys);
    no_archive_handles();
}
static void report(const d2r_apple_resources *r, uint32_t present,
                   uint32_t invalid, uint32_t missing) {
    assert(r->assets.present == present);
    assert(r->assets.invalid == invalid);
    assert(r->assets.missing == missing);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char root[1024], path[1024], error[256];
    path_for(root, sizeof root, argv[1], "cycle-XXXXXX"); assert(mkdtemp(root));
    fixture_root = root; baseline_fds = fd_count();
    static const unsigned char archive[] = {0x4d,0x50,0x51,0x1a,0x20,0x00,0x00,0x00,0x42,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x32,0x00,0x00,0x00,0x22,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x0d,0x0a,0xab,0x67,0x48,0x3d,0xa3,0xd3,0x08,0xca,0xd7,0xba,0x35,0xf8,0x0d,0x72,0x33,0xe9,0xdc,0xb6,0x59,0x7b,0x4f,0x07,0xa9,0x2b,0x1c,0xc0,0x40,0x59,0x47,0x26,0x68,0x25};
    uint32_t required = 0;
    for (size_t i = 0; i < d2r_apple_asset_count; ++i) {
        if (!d2r_apple_assets[i].required) continue;
        required |= 1u << i;
        if (strcmp(d2r_apple_assets[i].name, "Game.exe"))
            write_file(root, d2r_apple_assets[i].name, archive, sizeof archive);
    }
    make_pe(); write_file(root, "Game.exe", pe, sizeof pe);
    /* Prove fixture really decodes; prepare itself only validates the archive. */
    path_for(path, sizeof path, root, "d2data.mpq");
    d2r_mpq_archive *a = NULL;
    assert(d2r_mpq_open(&a, path) == D2R_MPQ_OK);
    uint8_t *data = NULL; uint64_t size = 0;
    assert(d2r_mpq_read_file(a, "(listfile)", &data, &size) == D2R_MPQ_OK);
    assert(size == 2 && !memcmp(data, "\r\n", 2)); free(data); d2r_mpq_close(a);
    d2r_apple_resources r = {0};
    for (unsigned cycle = 0; cycle < 12; ++cycle) {
        const char *optional = cycle % 2 ? "d2xvideo.mpq" : "d2video.mpq";
        /* Absent movies are neither missing nor invalid. */
        unsigned before = opens;
        assert(d2r_apple_resources_prepare(&r, root, verify, NULL, error, sizeof error));
        assert(opens - before == 9 && opens == closes);
        no_archive_handles();
        report(&r, required, 0, 0);
        assert(!error[0] && r.state == D2R_APPLE_RESOURCES_PREPARED);
        assert(r.memory && r.image && reserves == destroys + 1);
        assert(d2r_pe_base(r.image) == 0x400000);
        assert(d2r_load8(r.memory, 0x401000, 0) == 'a');
        d2r_memory *memory = r.memory; d2r_pe_image *image = r.image;
        unsigned calls = identities, scans = attempts;
        assert(!d2r_apple_resources_prepare(&r, root, verify, NULL, error, sizeof error));
        assert(!strcmp(error, "Destroy existing resources before prepare"));
        assert(r.memory == memory && r.image == image && calls == identities && scans == attempts);
        assert(d2r_apple_resources_destroy(&r, error, sizeof error)); empty(&r);
        report(&r, 0, 0, 0);
        unsigned released = destroys;
        assert(d2r_apple_resources_destroy(&r, NULL, 0) && destroys == released);

        write_file(root, optional, archive, sizeof archive);
        before = opens;
        assert(d2r_apple_resources_prepare(&r, root, verify, NULL, error, sizeof error));
        assert(opens - before == 10 && opens == closes);
        no_archive_handles();
        report(&r, required | bit(optional), 0, 0);
        assert(d2r_apple_resources_destroy(&r, NULL, 0)); empty(&r);
        /* Ordinary invalid archive classification, no malformed payload decoding. */
        write_file(root, optional, "not an archive", 14);
        path_for(path, sizeof path, root, optional);
        assert(d2r_mpq_open(&a, path) == D2R_MPQ_ERR_NO_HEADER && !a);
        assert(!d2r_apple_asset_validate(path, optional, error, sizeof error));
        assert(!strcmp(error, "no MPQ header found"));
        calls = identities;
        assert(!d2r_apple_resources_prepare(&r, root, verify, NULL, error, sizeof error));
        char expected[128]; snprintf(expected, sizeof expected, "%s: invalid or unreadable", optional);
        assert(!strcmp(error, expected) && identities == calls);
        report(&r, required, bit(optional), 0); empty(&r);
        remove_file(root, optional);

        remove_file(root, "patch_d2.mpq");
        assert(!d2r_apple_resources_prepare(&r, root, verify, NULL, error, sizeof error));
        assert(!strcmp(error, "patch_d2.mpq: missing") && identities == calls);
        report(&r, required & ~bit("patch_d2.mpq"), 0, bit("patch_d2.mpq")); empty(&r);
        write_file(root, "patch_d2.mpq", "not an archive", 14);
        assert(!d2r_apple_resources_prepare(&r, root, verify, NULL, error, sizeof error));
        assert(!strcmp(error, "patch_d2.mpq: invalid or unreadable") && identities == calls);
        report(&r, required & ~bit("patch_d2.mpq"), bit("patch_d2.mpq"), 0); empty(&r);
        write_file(root, "patch_d2.mpq", archive, sizeof archive);

        /* A well-formed PE with different authored data is wrong identity. */
        unsigned char other[sizeof pe]; memcpy(other, pe, sizeof other); other[512] ^= 1;
        write_file(root, "Game.exe", other, sizeof other);
        unsigned allocated = reserves;
        assert(!d2r_apple_resources_prepare(&r, root, verify, NULL, error, sizeof error));
        assert(!strcmp(error, "authored PE identity mismatch") && identities == calls + 1);
        assert(reserves == allocated); report(&r, required, 0, 0); empty(&r);
        /* Ordinary loader rejection after archive closure must unwind its arena. */
        put32(320, 0x9000); write_file(root, "Game.exe", pe, sizeof pe);
        assert(!d2r_apple_resources_prepare(&r, root, verify, NULL, error, sizeof error));
        assert(error[0] && reserves == allocated + 1); empty(&r);
        make_pe(); write_file(root, "Game.exe", pe, sizeof pe);
    }
    assert(reserves == 36 && destroys == 36 && identities == 48);
    for (size_t i = 0; i < d2r_apple_asset_count; ++i)
        if (d2r_apple_assets[i].required) remove_file(root, d2r_apple_assets[i].name);
    assert(!rmdir(root));
    printf("resource cycles: PASS (12 cycles, archives %u/%u, arenas %u/%u, identities %u)\n",
           opens, closes, reserves, destroys, identities);
    puts("classification: PASS (optional absent/valid/invalid, required missing/invalid, wrong identity, loader unwind)");
    return 0;
}
