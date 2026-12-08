/* Authored headless native-driver timing workload; no game data. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/d2gfx_driver.h"
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static _Thread_local d2r_teb *teb;
d2r_teb *d2r_teb_current(void) { return teb; }
d2r_teb *d2r_teb_install(d2r_teb *t) { d2r_teb *old = teb; teb = t; return old; }
static uint64_t ns(clockid_t clock) {
    struct timespec t;
    if (clock_gettime(clock, &t)) abort();
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
static void bench(d2r_cpu *c, const char *name, uint32_t slot, uint32_t ecx,
                  uint32_t edx, const uint32_t *args, uint32_t nargs, uint32_t n) {
    uint64_t w = ns(CLOCK_MONOTONIC), t = ns(CLOCK_THREAD_CPUTIME_ID);
    for (uint32_t i = 0; i < n; ++i) {
        d2r_reg_put(c, D2R_REG_ECX, 4, ecx);
        d2r_reg_put(c, D2R_REG_EDX, 4, edx);
        d2r_call_guest(c, d2r_d2gfx_native_va(slot), args, nargs);
    }
    t = ns(CLOCK_THREAD_CPUTIME_ID) - t; w = ns(CLOCK_MONOTONIC) - w;
    d2r_d2gfx_info info;
    d2r_d2gfx_get_info(&info);
    uint8_t pixel = d2r_load8(c->mem, info.fb_va, 0);
    printf("%s %u %.3f %.3f %u\n", name, n, (double)w/n, (double)t/n, pixel);
}
int main(void) {
    d2r_memory *m = d2r_mem_reserve();
    if (!m) return 2;
    int rw = D2R_PROT_READ | D2R_PROT_WRITE;
    if (d2r_mem_map(m, 0x72c000u, 4096, rw) || d2r_mem_map(m, 0x7c0000u, 4096, rw)
        || d2r_mem_map(m, 0x10000u, 4096, rw)) return 2;
    d2r_cpu c;
    d2r_dispatch_init(m, NULL, 0);
    if (d2r_thread_setup_main(&c, m) || d2r_d2gfx_install(m, NULL, 0, D2R_D2GFX_MODES_DEFAULT) < 0) return 2;
    d2r_reg_put(&c, D2R_REG_ECX, 4, 1);
    d2r_reg_put(&c, D2R_REG_EDX, 4, 1);
    if (d2r_call_guest(&c, d2r_d2gfx_native_va(3), NULL, 0) != 1) return 2;
    d2r_d2gfx_info info; d2r_d2gfx_get_info(&info);
    if (info.width != 800 || info.height != 600) return 2;
    d2r_store32(m, 0x10000u, 0, 0); d2r_store32(m, 0x10004u, 0, 0);
    d2r_store32(m, 0x10008u, 799, 0); d2r_store32(m, 0x1000cu, 599, 0);
    bench(&c, "driver_fill_799x599", 44, 0x10000u, 123u, NULL, 0, 1000);
    uint32_t line[] = {799, 599, 124};
    bench(&c, "driver_line_800_pixels", 48, 0, 0, line, 3, 3000);
    bench(&c, "driver_present_800x600_no_backend", 8, 0, 0, NULL, 0, 500);
    d2r_d2gfx_uninstall(m);
    d2r_dispatch_shutdown();
    return d2r_mem_destroy(m) != 0;
}
