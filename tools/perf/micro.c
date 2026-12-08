/* Authored runtime cost probes; no game code or assets. C11, gcc/clang. */
#define _POSIX_C_SOURCE 200809L
#include "d2r/dispatch.h"
#include "d2r/teb.h"
#include "d2r/raster.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static _Thread_local d2r_teb *teb;
d2r_teb *d2r_teb_current(void) { return teb; }
d2r_teb *d2r_teb_install(d2r_teb *t) { d2r_teb *old = teb; teb = t; return old; }
static volatile uint64_t sink;
static uint64_t ns(clockid_t clock) {
    struct timespec t;
    if (clock_gettime(clock, &t)) abort();
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}
static void result(const char *name, uint64_t n, uint64_t wall, uint64_t cpu) {
    uint64_t end_cpu = ns(CLOCK_THREAD_CPUTIME_ID);
    uint64_t end_wall = ns(CLOCK_MONOTONIC);
    printf("%s %" PRIu64 " %.3f %.3f %" PRIu64 "\n", name, n,
           (double)(end_wall - wall) / n, (double)(end_cpu - cpu) / n, sink);
}
#define START uint64_t wall = ns(CLOCK_MONOTONIC), cpu = ns(CLOCK_THREAD_CPUTIME_ID)
#define DONE(name, count) result(name, count, wall, cpu)

static void target(d2r_cpu *c) {
    d2r_reg_put(c, D2R_REG_EAX, 4, d2r_reg_get(c, D2R_REG_EAX, 4) + 1u);
}
static uint32_t tick(d2r_cpu *c, const uint32_t *a) {
    (void)c; (void)a; return 123u;
}
static uint32_t parity_xor(uint32_t x) {
    x ^= x >> 4; x &= 15u;
    return (0x9669u >> x) & 1u;
}

int main(int argc, char **argv) {
    uint32_t n = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : 2000000u;
    if (n < 1000u) return 2;
    d2r_memory *m = d2r_mem_reserve();
    if (!m || d2r_mem_map(m, 0x10000u, 0x20000u, D2R_PROT_READ | D2R_PROT_WRITE)) return 2;
    d2r_cpu c;
    d2r_cpu_init(&c, m);
    uint32_t v = 1;
    { START;
      for (uint32_t i = 0; i < n; ++i) {
          uint32_t a = 0x10000u + ((i & 1023u) * 4u);
          d2r_store(m, a, 4, v, 0);
          v = (uint32_t)d2r_load(m, a, 4, 0) * 1664525u + 1013904223u;
      }
      sink = v; DONE("memory_generic_pair", n); }
    v = 1;
    { START;
      for (uint32_t i = 0; i < n; ++i) {
          uint32_t a = 0x10000u + ((i & 1023u) * 4u);
          d2r_store32(m, a, v, 0);
          v = d2r_load32(m, a, 0) * 1664525u + 1013904223u;
      }
      sink = v; DONE("memory_width_pair", n); }
    /* Lower bound only: permissions/translation are outside this loop. */
    volatile uint32_t *native = d2r_mem_host_ptr(m, 0x10000u, 4096u);
    v = 1;
    { START;
      for (uint32_t i = 0; i < n; ++i) {
          native[i & 1023u] = v;
          v = native[i & 1023u] * 1664525u + 1013904223u;
      }
      sink = v; DONE("memory_native_pair_lower_bound", n); }
    d2r_reg_put(&c, D2R_REG_ESP, 4, 0x20000u);
    { START;
      for (uint32_t i = 0; i < n; ++i) {
          uint32_t sp = (uint32_t)d2r_reg_get(&c, D2R_REG_ESP, 4) - 4u;
          d2r_reg_put(&c, D2R_REG_ESP, 4, sp);
          d2r_store(m, sp, 4, i, 0);
          sink = d2r_load(m, sp, 4, 0);
          d2r_reg_put(&c, D2R_REG_ESP, 4, sp + 4u);
      }
      DONE("stack_push_pop", n); }
    for (uint32_t x = 0; x < 256; ++x)
        if (parity_xor(x) != ((d2r_popcount(x, 1) & 1u) == 0)) return 3;
    { uint64_t sum = 0; v = 1; START;
      for (uint32_t i = 0; i < n; ++i) {
          v = v * 1664525u + 1013904223u;
          sum += (d2r_popcount(v & 255u, 4) & 1u) == 0;
      }
      sink = sum; DONE("parity_popcount", n); }
    { uint64_t sum = 0; v = 1; START;
      for (uint32_t i = 0; i < n; ++i) {
          v = v * 1664525u + 1013904223u;
          sum += parity_xor(v & 255u);
      }
      sink = sum; DONE("parity_xor", n); }
    { uint64_t sum = 0; v = 1; START;
      for (uint32_t i = 0; i < n; ++i) {
          uint32_t b = v * 1664525u + 1013904223u, r = v + b;
          sum += r < v; sum += ((~(v ^ b) & (v ^ r)) >> 31);
          sum += r == 0; sum += r >> 31;
          sum += ((v ^ b ^ r) >> 4) & 1u;
          sum += (d2r_popcount(r & 255u, 4) & 1u) == 0;
          v = b;
      }
      sink = sum; DONE("six_add_flags", n); }
    { double value = 1.0; START;
      for (uint32_t i = 0; i < n; ++i)
          value = d2r_f80_to_d(d2r_d_to_f80(value)) + 0.125;
      sink = d2r_d2bits(value); DONE("x87_double_bridge_pair", n); }
    d2r_target *table = calloc(16384u, sizeof *table);
    if (!table) return 2;
    for (uint32_t i = 0; i < 16384u; ++i)
        table[i] = (d2r_target){0x400000u + i * 16u, target};
    d2r_dispatch_init(m, table, 16384u);
    { START;
      for (uint32_t i = 0; i < n; ++i) d2r_dispatch(&c, 0x412340u, 0);
      sink = d2r_reg_get(&c, D2R_REG_EAX, 4); DONE("dispatch_repeated_16k", n); }
    v = 1;
    { START;
      for (uint32_t i = 0; i < n; ++i) {
          v = v * 1664525u + 1013904223u;
          d2r_dispatch(&c, 0x400000u + ((v >> 16) & 16383u) * 16u, 0);
      }
      sink = d2r_reg_get(&c, D2R_REG_EAX, 4); DONE("dispatch_random_16k", n); }
    /* Real PE import descriptors, deterministic zero-argument shim. */
    if (argc > 2) {
        FILE *f = fopen(argv[2], "rb");
        if (!f || fseek(f, 0, SEEK_END)) return 2;
        long size = ftell(f);
        if (size <= 0 || size > UINT32_MAX || fseek(f, 0, SEEK_SET)) return 2;
        uint8_t *data = malloc((size_t)size);
        if (!data || fread(data, 1, (size_t)size, f) != (size_t)size) return 2;
        fclose(f);
        d2r_pe_image *img;
        if (d2r_pe_load(m, data, (uint32_t)size, 0, &img)) return 2;
        free(data);
        d2r_dispatch_add_image(img);
        d2r_register_shim("KERNEL32.dll", "GetTickCount", tick, 0, D2R_CONV_STDCALL);
        uint32_t va = 0;
        for (uint32_t i = 0; i < d2r_pe_thunk_count(img); ++i) {
            const d2r_pe_thunk *t = d2r_pe_thunk_at(img, i);
            if (!strcmp(t->name, "GetTickCount")) va = d2r_load32(m, t->iat_slot, 0);
        }
        if (!va) return 2;
        d2r_store32(m, 0x1fffcu, 0x1234u, 0);
        { START;
          for (uint32_t i = 0; i < n; ++i) {
              d2r_reg_put(&c, D2R_REG_ESP, 4, 0x1fffcu);
              d2r_dispatch(&c, va, 0);
          }
          sink = d2r_dispatch_get_stats().shim_calls; DONE("import_bound_tick", n); }
    }
    const uint32_t pixels = 800u * 600u, frames = 500u;
    uint8_t *src = malloc(pixels), *dst = malloc(pixels);
    uint32_t *rgba = malloc(pixels * sizeof *rgba);
    if (!src || !dst || !rgba) return 2;
    for (uint32_t i = 0; i < pixels; ++i) src[i] = (uint8_t)i;
    d2r_surface ss = {.w=800, .h=600, .pitch=800, .indices=src};
    d2r_surface ds = {.w=800, .h=600, .pitch=800, .indices=dst};
    d2r_raster_rect rect = {0, 0, 800, 600};
    { START;
      for (uint32_t i = 0; i < frames; ++i)
          if (d2r_raster_blit(&ds, pixels, 0, 0, &ss, pixels, &rect, NULL)) return 2;
      sink = dst[123]; DONE("raster_800x600_opaque_frame", frames); }
    d2r_raster_blit_options options = {NULL, 1, 0};
    { START;
      for (uint32_t i = 0; i < frames; ++i)
          if (d2r_raster_blit(&ds, pixels, 0, 0, &ss, pixels, &rect, &options)) return 2;
      sink = dst[123]; DONE("raster_800x600_transparent_frame", frames); }
    d2r_palette pal;
    memset(&pal, 0, sizeof pal);
    { START;
      for (uint32_t i = 0; i < frames; ++i) d2r_palette_apply(&pal, src, rgba, pixels);
      sink = rgba[123]; DONE("palette_800x600_frame", frames); }
    free(src); free(dst); free(rgba); free(table);
    /* Process teardown owns the loaded image; avoid measuring teardown. */
    return 0;
}
