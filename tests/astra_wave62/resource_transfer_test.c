#define _POSIX_C_SOURCE 200809L
/* Reuse authored PE/archive builders and run the existing caller unchanged. */
#define main legacy_resources_main
#include "../../platform/apple/checks/resources_test.c"
#undef main

static uintptr_t tracked_image;
static int image_frees, inject_terminal;
void __real_free(void *pointer);
void __wrap_free(void *pointer) {
    if (tracked_image && (uintptr_t)pointer == tracked_image) ++image_frees;
    __real_free(pointer);
}
int __real_d2r_mem_failed(const d2r_memory *memory);
int __wrap_d2r_mem_failed(const d2r_memory *memory) {
    return inject_terminal || __real_d2r_mem_failed(memory);
}
static void rejected(d2r_apple_resources *r, d2r_memory **m, d2r_pe_image **i) {
    unsigned char before[sizeof *r];
    memcpy(before, r, sizeof before);
    d2r_memory *bm = m ? *m : NULL;
    d2r_pe_image *bi = i ? *i : NULL;
    int count = destroys;
    char error[128];
    assert(!d2r_apple_resources_take_arena(r, m, i, error, sizeof error));
    assert(error[0] && !memcmp(before, r, sizeof before));
    assert((!m || *m == bm) && (!i || *i == bi) && destroys == count);
}
int main(int argc, char **argv) {
    alarm(30);
    assert(!legacy_resources_main(argc, argv));
    char root[1024], path[1024], error[128];
    path_for(root, sizeof root, argv[1], "transfer-XXXXXX"); assert(mkdtemp(root));
    static const unsigned char archive[] = {0x4d,0x50,0x51,0x1a,0x20,0x00,0x00,0x00,0x42,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x32,0x00,0x00,0x00,0x22,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x0d,0x0a,0xab,0x67,0x48,0x3d,0xa3,0xd3,0x08,0xca,0xd7,0xba,0x35,0xf8,0x0d,0x72,0x33,0xe9,0xdc,0xb6,0x59,0x7b,0x4f,0x07,0xa9,0x2b,0x1c,0xc0,0x40,0x59,0x47,0x26,0x68,0x25};
    for (size_t j = 0; j < d2r_apple_asset_count; ++j)
        if (d2r_apple_assets[j].required && strcmp(d2r_apple_assets[j].name, "Game.exe")
            && strcmp(d2r_apple_assets[j].name, "D2.LNG"))
            write_file(root, d2r_apple_assets[j].name, archive, sizeof archive);
    make_pe(); write_file(root, "Game.exe", pe, sizeof pe);
    write_file(root, "D2.LNG", pe, sizeof pe);
    d2r_apple_resources r = {0};
    d2r_memory *memory = NULL;
    d2r_pe_image *image = NULL;
    int calls = 0;
    assert(!d2r_apple_resources_take_arena(NULL, &memory, &image, NULL, 0));
    assert(!memory && !image);
    rejected(&r, &memory, &image);
    assert(d2r_apple_resources_prepare(&r, root, verify, &calls, NULL, 0));
    rejected(&r, NULL, &image);
    rejected(&r, &memory, NULL);
    rejected(&r, &r.memory, &image);
    rejected(&r, &memory, &r.image);
    /* Overlapping slots are rejected before dereferencing either typed slot. */
    unsigned char before[sizeof r]; memcpy(before, &r, sizeof r);
    assert(!d2r_apple_resources_take_arena(&r, &memory,
        (d2r_pe_image **)(void *)&memory, NULL, 0));
    assert(!memory && !memcmp(before, &r, sizeof r));
    memory = r.memory; rejected(&r, &memory, &image); memory = NULL;
    image = r.image; rejected(&r, &memory, &image); image = NULL;
    d2r_apple_resources copy = r;
    rejected(&copy, &memory, &image);
    assert(!d2r_apple_resources_destroy(&copy, NULL, 0));
    d2r_apple_resources borrow = {0};
    borrow.state = D2R_APPLE_RESOURCES_PREPARED;
    borrow.memory = r.memory; borrow.image = r.image;
    rejected(&borrow, &memory, &image);
    assert(!d2r_apple_resources_destroy(&borrow, NULL, 0));
    inject_terminal = 1; rejected(&r, &memory, &image); inject_terminal = 0;
    fail_destroy = 1;
    assert(!d2r_apple_resources_destroy(&r, NULL, 0));
    rejected(&r, &memory, &image);
    assert(d2r_apple_resources_destroy(&r, NULL, 0));
    assert(d2r_apple_resources_prepare(&r, root, verify, &calls, NULL, 0));
    d2r_memory *expected_memory = r.memory;
    d2r_pe_image *expected_image = r.image;
    copy = r;
    tracked_image = (uintptr_t)r.image;
    int count = destroys;
    assert(d2r_apple_resources_take_arena(&r, &memory, &image, error, sizeof error));
    assert(!error[0] && memory == expected_memory && image == expected_image);
    unsigned char empty[sizeof r] = {0};
    assert(!memcmp(&r, empty, sizeof r) && destroys == count && !image_frees);
    assert(d2r_pe_entry(image) == 0x401000 && d2r_load8(memory, 0x401000, 0) == 'a');
    d2r_memory *other_memory = NULL; d2r_pe_image *other_image = NULL;
    rejected(&copy, &other_memory, &other_image);
    assert(!d2r_apple_resources_destroy(&copy, NULL, 0));
    rejected(&r, &other_memory, &other_image);
    assert(d2r_apple_resources_destroy(&r, NULL, 0) && destroys == count);
    /* Reuse/destroy the emptied source while the transferred arena remains live. */
    assert(d2r_apple_resources_prepare(&r, root, verify, &calls, NULL, 0));
    assert(r.memory != memory && r.image != image);
    assert(d2r_apple_resources_destroy(&r, NULL, 0) && !image_frees);
    fail_destroy = 1;
    assert(d2r_mem_destroy(memory) == -1 && !image_frees);
    assert(d2r_pe_entry(image) == 0x401000);
    assert(d2r_apple_resources_destroy(&r, NULL, 0) && !image_frees);
    assert(!d2r_mem_destroy(memory) && image_frees == 1);
    memory = NULL; image = NULL;
    /* Stale copied aliases must be rejected without consulting freed memory. */
    rejected(&copy, &other_memory, &other_image);
    assert(!d2r_apple_resources_destroy(&copy, NULL, 0));
    count = destroys;
    assert(d2r_apple_resources_destroy(&r, NULL, 0));
    assert(destroys == count && image_frees == 1);
    tracked_image = 0;
    for (size_t j = 0; j < d2r_apple_asset_count; ++j) {
        path_for(path, sizeof path, root, d2r_apple_assets[j].name);
        if (d2r_apple_assets[j].required) assert(!unlink(path));
    }
    assert(!rmdir(root));
    puts("resource transfer: PASS (rejections unchanged; unique move; source reuse; retained retry; attached image freed once)");
    return 0;
}
