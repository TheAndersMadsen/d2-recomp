#include "apple_arena.h"
#include <stdio.h>
int main(void) {
    d2r_memory *retained = NULL;
    char message[256];
    int ok = d2r_apple_arena_check(&retained, message, sizeof message);
    puts(message);
    if (retained) (void)d2r_mem_destroy(retained);
    return ok ? 0 : 1;
}
