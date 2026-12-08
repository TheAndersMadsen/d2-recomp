#include "d2r/kernel32_rsrc_adapters.h"
#include <assert.h>

/* Compile as C and C++, link against real C objects. Invalid-handle calls
 * exercise declarations and linkage without creating global heap state. */
int main(void)
{
    assert(D2R_LMEM_DISCARDED == 0x4000u);
    assert(d2r_LocalDiscard(NULL, 0) == 0);
    return 0;
}
