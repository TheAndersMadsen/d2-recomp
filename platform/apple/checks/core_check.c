/* Synthetic integration: memory, CPU, raster, palette, pthread linkage. */
#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/raster.h"
#include "d2r/video_driver.h"
#include "d2r/winshim.h"

#include <stdio.h>

int main(void) {
    d2r_memory *mem = d2r_mem_create(4096);
    if (!mem) return 1;
    d2r_cpu cpu;
    d2r_cpu_init(&cpu, mem);
    d2r_store32(mem, 128, 0x12345678u, 0);
    int ok = d2r_load32(mem, 128, 0) == 0x12345678u;
    ok = ok && d2r_GetCurrentThreadId() != 0;

    d2r_palette pal = {{0}};
    pal.c[17] = 0xff332211u;
    uint8_t indices[2] = {0, 0};
    uint32_t rgba[2] = {0};
    d2r_surface surf;
    d2r_surface_init(&surf, 2, 1, 2, indices);
    d2r_raster_rect fill = {-1, 0, 2, 1};
    ok = ok && d2r_raster_fill(&surf, sizeof indices, &fill, 17) == D2R_RASTER_OK;
    ok = ok && indices[0] == 17 && indices[1] == 0;
    d2r_rect rect = {0, 0, 2, 1};
    d2r_palette_apply_rect(&pal, &surf, rgba, 2, &rect);
    ok = ok && rgba[0] == 0xff332211u && rgba[1] == 0;

    d2r_mem_destroy(mem);
    if (!ok) {
        fputs("apple core contracts: FAIL\n", stderr);
        return 1;
    }
    puts("apple core contracts: PASS (memory, CPU, raster, palette, threads)");
    return 0;
}
