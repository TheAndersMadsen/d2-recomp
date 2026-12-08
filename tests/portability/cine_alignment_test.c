/* The public byte-buffer API imposes no uint32_t source alignment. */
#include "cine.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    _Alignas(4) uint8_t bytes[8] = {0, 0x12, 0x34, 0x56, 0x78, 0, 0, 0};
    uint32_t out = 0, expected;
    memcpy(&expected, bytes + 1, sizeof expected);
    d2r_cine_blit(&out, 1, 1, bytes + 1, 1, 1);
    assert(out == expected);
    puts("cine unaligned byte source: PASS");
    return 0;
}
