/* video_pixel_contract_test.c — pins the d2r_palette entry contract that
 * runtime/include/d2r/video_driver.h documents and
 * docs/fleet/VIDEO_PIXEL_CONTRACT.md records:
 *
 *   d2r_rgba_pack(r,g,b,a) == (a<<24)|(b<<16)|(g<<8)|r  (value 0xAABBGGRR)
 *   whose little-endian memory bytes are R,G,B,A (not B,G,R,A).
 *
 * Wave 41 context: the old header comment claimed LE 0xAABBGGRR had
 * B,G,R,A / Metal BGRA8Unorm byte order. All four channels here are
 * distinct so any swap or shift error trips a check. CPU-side contract
 * only — this proves the packed value/byte layout a backend's raw upload
 * copies, not any GPU sampling result (no Metal/GPU parity is claimed).
 * Header-only: no link-time dependency beyond the static inline helpers.
 */
#include "d2r/video_driver.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond) do {                                                  \
        if (!(cond)) {                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
            failures++;                                                   \
        }                                                                 \
    } while (0)

int main(void) {
    /* Four distinct channels: any channel swap or bit-shift error shows
     * up in every group below. */
    const uint8_t r = 0x11, g = 0x22, b = 0x44, a = 0x88;
    const uint32_t c = d2r_rgba_pack(r, g, b, a);

    /* Value contract: a<<24 | b<<16 | g<<8 | r. */
    CHECK(c == 0x88442211u);
    CHECK(d2r_rgba_r(c) == 0x11);
    CHECK(d2r_rgba_g(c) == 0x22);
    CHECK(d2r_rgba_b(c) == 0x44);
    CHECK(d2r_rgba_a(c) == 0x88);

    /* Bit-position boundaries: r owns bits 0-7, a owns bits 24-31. */
    CHECK(d2r_rgba_pack(0x12, 0, 0, 0) == 0x00000012u);
    CHECK(d2r_rgba_pack(0, 0x34, 0, 0) == 0x00003400u);
    CHECK(d2r_rgba_pack(0, 0, 0x56, 0) == 0x00560000u);
    CHECK(d2r_rgba_pack(0, 0, 0, 0x78) == 0x78000000u);

    /* Accessor extremes. */
    CHECK(d2r_rgba_pack(0, 0, 0, 0) == 0x00000000u);
    CHECK(d2r_rgba_pack(0xFF, 0xFF, 0xFF, 0xFF) == 0xFFFFFFFFu);
    CHECK(d2r_rgba_r(0xFFFFFFFFu) == 0xFF && d2r_rgba_g(0xFFFFFFFFu) == 0xFF &&
          d2r_rgba_b(0xFFFFFFFFu) == 0xFF && d2r_rgba_a(0xFFFFFFFFu) == 0xFF);
    CHECK(d2r_rgba_r(0x00000000u) == 0 && d2r_rgba_g(0x00000000u) == 0 &&
          d2r_rgba_b(0x00000000u) == 0 && d2r_rgba_a(0x00000000u) == 0);

    /* Memory byte order of one entry — what a backend's raw upload
     * (e.g. SDL_UpdateTexture of the uint32 array) copies: R,G,B,A on a
     * little-endian host, A,B,G,R on big-endian. This is the assertion
     * the corrected header comment must satisfy. */
    uint8_t bytes[4];
    memcpy(bytes, &c, sizeof bytes);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    CHECK(bytes[0] == 0x11 && bytes[1] == 0x22 &&
          bytes[2] == 0x44 && bytes[3] == 0x88);
#elif defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    CHECK(bytes[0] == 0x88 && bytes[1] == 0x44 &&
          bytes[2] == 0x22 && bytes[3] == 0x11);
#else
# error "unknown byte order: cannot pin the memory-byte contract"
#endif

    if (failures == 0)
        printf("video_pixel_contract: all checks passed\n");
    else
        printf("video_pixel_contract: %d check(s) FAILED\n", failures);
    return failures ? 1 : 0;
}
