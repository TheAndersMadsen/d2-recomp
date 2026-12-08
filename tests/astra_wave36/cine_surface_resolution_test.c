/* Authored evidence for the missing cine surface provider, not a resolver.
 * Exercise public GDI allocation/presentation/lifetime and arena APIs only.
 * No Bink dispatch, decoder, frame-copy pixel oracle, or private game bytes. */
#include "d2r/address_space.h"
#include "d2r/user32shim.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error This evidence test requires assertions
#endif

#define BMI 0x01000000u
#define BITS_OUT (BMI + 2048u)
#define PC 0u
#define RW (D2R_PROT_READ | D2R_PROT_WRITE)

static uint32_t make_dib(d2r_memory *mem, int32_t width, int32_t height,
                         uint16_t bpp, uint32_t *bits) {
    void *header = d2r_mem_host_ptr(mem, BMI, 1064);
    assert(header);
    memset(header, 0, 1064);
    d2r_store32(mem, BMI, 40, PC);
    d2r_store32(mem, BMI + 4, (uint32_t)width, PC);
    d2r_store32(mem, BMI + 8, (uint32_t)height, PC);
    d2r_store16(mem, BMI + 12, 1, PC);
    d2r_store16(mem, BMI + 14, bpp, PC);
    uint32_t dib = d2r_CreateDIBSection(mem, 0, BMI, 0, BITS_OUT, 0, 0);
    *bits = d2r_load32(mem, BITS_OUT, PC);
    return dib;
}

int main(void) {
    d2r_memory *mem = d2r_mem_reserve();
    assert(mem && d2r_mem_is_arena(mem));
    assert(d2r_mem_map(mem, BMI, 4096, RW) == 0);
    d2r_user32_reset();
    d2r_user32_set_memory(mem);
    uint32_t screen = d2r_GetDC(0);
    uint32_t dc = d2r_CreateCompatibleDC(screen);
    assert(screen && dc);

    uint32_t invalid_bits = 123;
    assert(make_dib(mem, 0, -2, 32, &invalid_bits) == 0);
    assert(invalid_bits == 0);
    uint32_t bits8, bits32;
    uint32_t dib8 = make_dib(mem, 5, -2, 8, &bits8);
    uint32_t dib32 = make_dib(mem, 3, -2, 32, &bits32);
    assert(dib8 && dib32 && bits8 && bits32);
    /* Source allocation facts: indexed extent 16, packed extent 24.
     * Page permission queries accept beyond both logical allocations. */
    assert(bits32 == bits8 + 16);
    assert(d2r_mem_can_access(mem, bits8, 16, RW));
    assert(d2r_mem_can_access(mem, bits32, 24, RW));
    assert(d2r_mem_can_access(mem, bits32, 25, RW));
    void *host32 = d2r_mem_host_ptr(mem, bits32, 24);
    assert(host32);

    uint32_t stock = d2r_SelectObject(dc, dib8);
    assert(stock);
    assert(d2r_StretchBlt(screen, 0, 0, 5, 2, dc, 0, 0, 5, 2, 0x00CC0020u));
    d2r_gdi_present_info saved, now;
    uint8_t palette[D2R_GDI_PALETTE_BYTES];
    assert(d2r_gdi_present_snapshot(&saved, palette));
    assert(saved.dib == dib8 && saved.bits_addr == bits8);
    assert(saved.width == 5 && saved.height == 2 && saved.stride == 8);
    assert(saved.bpp == 8 && saved.top_down && saved.present_seq == 1);
    assert(d2r_DeleteObject(dib8) == 0); /* selected object stays live */

    assert(d2r_SelectObject(dc, dib32) == dib8);
    assert(d2r_StretchBlt(screen, 0, 0, 3, 2, dc, 0, 0, 3, 2, 0x00CC0020u));
    assert(d2r_gdi_present_snapshot(&now, palette));
    assert(now.dib == dib8 && now.present_seq == saved.present_seq);
    assert(d2r_DeleteObject(dib8) == 1);
    assert(d2r_DeleteObject(dib8) == 0);
    assert(d2r_SelectObject(dc, dib8) == 0); /* dead object rejected */
    assert(d2r_gdi_present_snapshot(&now, palette));
    assert(now.dib == 0);
    assert(saved.dib == dib8); /* prior snapshot is not a lease */
    assert(d2r_mem_can_access(mem, saved.bits_addr, 16, RW));

    /* host_ptr proves readability only; writable validation is separate. */
    assert(d2r_mem_protect(mem, bits32, 24, D2R_PROT_READ) == 0);
    assert(d2r_mem_host_ptr(mem, bits32, 24) == host32);
    assert(!d2r_mem_can_access(mem, bits32, 24, RW));
    assert(d2r_mem_protect(mem, bits32, 24, RW) == 0);
    assert(d2r_SelectObject(dc, stock) == dib32);
    assert(d2r_DeleteObject(dib32) == 1);
    assert(d2r_mem_host_ptr(mem, bits32, 24) == host32);
    assert(d2r_DeleteDC(dc));
    assert(d2r_ReleaseDC(0, screen));

    d2r_user32_reset();
    assert(d2r_mem_can_access(mem, bits8, 16, RW));
    uint32_t reused_bits;
    uint32_t reused = make_dib(mem, 5, -2, 8, &reused_bits);
    assert(reused && reused_bits == bits8); /* address alone has no identity */
    assert(d2r_DeleteObject(reused));
    assert(d2r_mem_unmap(mem, bits8 & ~4095u, 4096) == 0);
    assert(!d2r_mem_can_access(mem, bits8, 16, RW));
    assert(!d2r_mem_host_ptr(mem, bits8, 16));
    d2r_user32_reset();
    d2r_user32_set_memory(NULL);
    assert(d2r_mem_destroy(mem) == 0);
    puts("cine surface evidence: PASS public-GDI lifecycle / stale mapped address / snapshot-not-lease / RW translation");
    puts("cine surface provider: BLOCKED no native Glide lock owner or public capacity+lease API");
    return 0;
}
