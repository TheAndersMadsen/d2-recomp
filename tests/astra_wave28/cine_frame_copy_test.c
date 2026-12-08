#define _GNU_SOURCE
#include "cine_frame_copy.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static unsigned checks;
#define CHECK(e) do { ++checks; assert(e); } while (0)
static const uint8_t pixels[] = {
    1, 23, 245, 255, 219, 78, 9, 0, 0xee, 0xee, 0xee, 0xee,
    99, 0, 31, 17, 255, 128, 64, 231
};
static const uint8_t bgr[] = {245,23,1,0, 9,78,219,0, 31,0,99,0, 64,128,255,0};
static const uint8_t rgb[] = {1,23,245,0, 219,78,9,0, 99,0,31,0, 255,128,64,0};
static d2r_memory *mem;
static uint8_t *mapped;
static d2r_cine_copy_frame base_frame;
static d2r_cine_copy_destination base_dest;

static void reject(d2r_cine_copy_frame f, d2r_cine_copy_destination d,
                   uint32_t x, uint32_t y, uint32_t flags, uint32_t object,
                   d2r_cine_copy_result result)
{
    uint8_t before[8192];
    memcpy(before, mapped, sizeof(before));
    CHECK(d2r_cine_frame_copy(mem, &f, &d, x, y, 2, flags, object) == result);
    CHECK(memcmp(before, mapped, sizeof(before)) == 0);
}

int main(void)
{
    mem = d2r_mem_reserve();
    CHECK(mem != NULL);
    CHECK(d2r_mem_map(mem, 0x10000, 8192, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    mapped = d2r_mem_host_ptr(mem, 0x10000, 8192);
    CHECK(mapped != NULL);
    /* Host source ends exactly at a PROT_NONE guard. Includes source row pad. */
    long page = sysconf(_SC_PAGESIZE);
    CHECK(page >= 4096);
    uint8_t *guard = mmap(NULL, (size_t)page * 3, PROT_NONE,
                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(guard != MAP_FAILED);
    CHECK(mprotect(guard + page, (size_t)page, PROT_READ | PROT_WRITE) == 0);
    uint8_t *src = guard + 2 * page - sizeof(pixels);
    memcpy(src, pixels, sizeof(pixels));
    CHECK(mprotect(guard + page, (size_t)page, PROT_READ) == 0);
    base_frame = (d2r_cine_copy_frame){src, sizeof(pixels), 2, 2, 12,
                                      D2R_CINE_COPY_RGBA8, 0};
    /* Unaligned destination, visible width excludes row padding. */
    base_dest = (d2r_cine_copy_destination){0x10003, 100, 4, 5, 20};
    for (unsigned swap = 0; swap < 3; ++swap) {
        for (unsigned poison = 0; poison < 2; ++poison) {
            uint8_t expected[8192];
            memset(mapped, poison ? 0x57 : 0xa9, 8192);
            memcpy(expected, mapped, sizeof(expected));
            const uint8_t *want = swap ? rgb : bgr;
            memcpy(expected + 3 + 20 + 4, want, 8);
            memcpy(expected + 3 + 40 + 4, want + 8, 8);
            CHECK(d2r_cine_frame_copy(mem, &base_frame, &base_dest, 1, 1,
                poison ? UINT32_MAX : 0, swap == 1 ? 0x10002 : 2,
                swap == 2 ? 0x10000 : 0) == D2R_CINE_COPY_OK);
            CHECK(memcmp(expected, mapped, sizeof(expected)) == 0);
            CHECK(memcmp(src, pixels, sizeof(pixels)) == 0);
        }
    }
    d2r_cine_copy_frame f;
    d2r_cine_copy_destination d;
#define BAD_F(field, value, result) do { f = base_frame; f.field = value; \
    reject(f, base_dest, 0, 0, 2, 0, result); } while (0)
#define BAD_D(field, value, result) do { d = base_dest; d.field = value; \
    reject(base_frame, d, 0, 0, 2, 0, result); } while (0)
    BAD_F(pixels, NULL, D2R_CINE_COPY_INVALID);
    BAD_F(format, 0, D2R_CINE_COPY_UNSUPPORTED);
    BAD_F(format, 99, D2R_CINE_COPY_UNSUPPORTED);
    BAD_F(dimension_mode, UINT32_MAX, D2R_CINE_COPY_UNSUPPORTED);
    BAD_F(pitch, -12, D2R_CINE_COPY_UNSUPPORTED);
    BAD_F(pitch, 0, D2R_CINE_COPY_UNSUPPORTED);
    BAD_F(pitch, INT32_MIN, D2R_CINE_COPY_UNSUPPORTED);
    BAD_D(pitch, INT32_MIN, D2R_CINE_COPY_UNSUPPORTED);
    BAD_D(pitch, 0, D2R_CINE_COPY_UNSUPPORTED);
    BAD_F(width, 0, D2R_CINE_COPY_INVALID);
    BAD_F(height, 0, D2R_CINE_COPY_INVALID);
    BAD_D(width, 0, D2R_CINE_COPY_INVALID);
    BAD_D(height, 0, D2R_CINE_COPY_INVALID);
    BAD_D(address, 0, D2R_CINE_COPY_INVALID);
    BAD_F(width, UINT32_MAX, D2R_CINE_COPY_BOUNDS);
    BAD_F(height, UINT32_MAX, D2R_CINE_COPY_BOUNDS);
    BAD_F(pitch, INT32_MAX, D2R_CINE_COPY_BOUNDS);
    BAD_F(pitch, 7, D2R_CINE_COPY_BOUNDS);
    BAD_F(capacity, sizeof(pixels)-1, D2R_CINE_COPY_BOUNDS);
    BAD_F(capacity, SIZE_MAX, D2R_CINE_COPY_BOUNDS);
    BAD_D(width, UINT32_MAX, D2R_CINE_COPY_BOUNDS);
    BAD_D(height, UINT32_MAX, D2R_CINE_COPY_BOUNDS);
    BAD_D(pitch, INT32_MAX, D2R_CINE_COPY_BOUNDS);
    BAD_D(pitch, 15, D2R_CINE_COPY_BOUNDS);
    BAD_D(capacity, 99, D2R_CINE_COPY_BOUNDS);
    BAD_D(capacity, UINT32_MAX, D2R_CINE_COPY_BOUNDS);
    BAD_D(address, UINT32_MAX-50, D2R_CINE_COPY_BOUNDS);
    BAD_D(address, 0x12000, D2R_CINE_COPY_ACCESS);
    reject(base_frame, base_dest, 3, 0, 2, 0, D2R_CINE_COPY_BOUNDS);
    reject(base_frame, base_dest, 0, 4, 2, 0, D2R_CINE_COPY_BOUNDS);
    reject(base_frame, base_dest, UINT32_MAX, UINT32_MAX, 2, 0, D2R_CINE_COPY_BOUNDS);
    /* Every unsupported flag bit independently; no masking of copy flags. */
    for (unsigned bit = 0; bit < 32; ++bit) {
        if (bit == 1 || bit == 16) continue;
        reject(base_frame, base_dest, 0, 0, 2u | (1u << bit), 0,
               D2R_CINE_COPY_UNSUPPORTED);
    }
    reject(base_frame, base_dest, 0, 0, 0, 0, D2R_CINE_COPY_UNSUPPORTED);
    for (unsigned mode = 1; mode < 8; ++mode) {
        reject(base_frame, base_dest, 0, 0, 2, mode << 28, D2R_CINE_COPY_UNSUPPORTED);
        BAD_F(dimension_mode, mode << 28, D2R_CINE_COPY_UNSUPPORTED);
    }
    reject(base_frame, base_dest, 0, 0, 2, 0x20000, D2R_CINE_COPY_UNSUPPORTED);
    /* Late row in readonly/unmapped page must not modify earlier RW row. */
    d = (d2r_cine_copy_destination){0x10ff8, 16, 2, 2, 8};
    CHECK(d2r_mem_protect(mem, 0x11000, 4096, D2R_PROT_READ) == 0);
    reject(base_frame, d, 0, 0, 2, 0, D2R_CINE_COPY_ACCESS);
    CHECK(d2r_mem_unmap(mem, 0x11000, 4096) == 0);
    uint8_t before[4096];
    memcpy(before, mapped, sizeof(before));
    CHECK(d2r_cine_frame_copy(mem, &base_frame, &d, 0, 0, UINT32_MAX, 2, 0)
          == D2R_CINE_COPY_ACCESS);
    CHECK(memcmp(before, mapped, sizeof(before)) == 0);
    CHECK(d2r_mem_map(mem, 0x11000, 4096, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    /* WRITE-only is deliberately rejected: host_ptr requires READ as well. */
    CHECK(d2r_mem_protect(mem, 0x11000, 4096, D2R_PROT_WRITE) == 0);
    memcpy(before, mapped, sizeof(before));
    CHECK(d2r_cine_frame_copy(mem, &base_frame, &d, 0, 0, 2, 2, 0)
          == D2R_CINE_COPY_ACCESS);
    CHECK(memcmp(before, mapped, sizeof(before)) == 0);
    CHECK(d2r_mem_protect(mem, 0x11000, 4096, D2R_PROT_READ | D2R_PROT_WRITE) == 0);
    /* Invalid destination must reject before touching inaccessible source. */
    f = base_frame; f.pixels = guard;
    reject(f, base_dest, UINT32_MAX, 0, 2, 0, D2R_CINE_COPY_BOUNDS);
    /* Validate full allocation even when the copied rectangle itself fits. */
    d = base_dest; d.capacity = 8192;
    reject(base_frame, d, 0, 0, 2, 0, D2R_CINE_COPY_ACCESS);
    f = base_frame; f.pixels = mapped + 3;
    reject(f, base_dest, 0, 0, 2, 0, D2R_CINE_COPY_ALIAS);
    /* Exact last byte at end of mapping followed by guest guard page. */
    d = (d2r_cine_copy_destination){0x11ff0, 16, 2, 2, 8};
    CHECK(d2r_cine_frame_copy(mem, &base_frame, &d, 0, 0, 0, 2, 0) == D2R_CINE_COPY_OK);
    CHECK(memcmp(mapped + 8176, bgr, 16) == 0);
    /* One-pixel frame exercises last row with no required trailing padding. */
    f = base_frame; f.width = 1; f.height = 1; f.capacity = 4;
    d = (d2r_cine_copy_destination){0x11ffc, 4, 1, 1, 4};
    CHECK(d2r_cine_frame_copy(mem, &f, &d, 0, 0, 99, 2, 0x80000000) == D2R_CINE_COPY_OK);
    CHECK(memcmp(mapped + 8188, bgr, 4) == 0);
    d2r_memory *flat = d2r_mem_create_flat(0x20000);
    CHECK(flat != NULL);
    CHECK(d2r_cine_frame_copy(flat, &base_frame, &base_dest, 0, 0, 2, 2, 0)
          == D2R_CINE_COPY_ACCESS);
    CHECK(d2r_mem_destroy(flat) == 0);
    CHECK(d2r_cine_frame_copy(NULL, &base_frame, &base_dest, 0, 0, 2, 2, 0)
          == D2R_CINE_COPY_INVALID);
    CHECK(d2r_cine_frame_copy(mem, NULL, &base_dest, 0, 0, 2, 2, 0)
          == D2R_CINE_COPY_INVALID);
    CHECK(d2r_cine_frame_copy(mem, &base_frame, NULL, 0, 0, 2, 2, 0)
          == D2R_CINE_COPY_INVALID);
    CHECK(munmap(guard, (size_t)page * 3) == 0);
    CHECK(d2r_mem_destroy(mem) == 0);
    printf("cine frame copy: PASS (%u checks; exact pixels, guards, rejected-write preservation)\n", checks);
    return 0;
}
