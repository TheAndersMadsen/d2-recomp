#ifndef D2R_APPLE_ARENA_H
#define D2R_APPLE_ARENA_H
#include "d2r/address_space.h"
#include <stddef.h>
/* Reserve the production 4-GiB arena, commit/read/write one guest page and
 * release. On release failure retained owns the arena for a retry; do not
 * start the game. Success here still does not prove gameplay memory usage.
 * On reserve failure the message reports the fallback capacity ladder (the
 * largest smaller reservation the host grants); the verdict stays a refusal. */
int d2r_apple_arena_check(d2r_memory **retained, char *message, size_t capacity);
#endif
