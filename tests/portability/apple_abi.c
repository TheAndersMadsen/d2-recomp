/* Compiled, never executed, with --target=arm64-apple-ios16. */
#include <float.h>
#include <stdint.h>
#include "d2r/cpu.h"
#include "d2r/fp80.h"
#include "d2r/teb.h"
_Static_assert(sizeof(void *) == 8, "Apple ARM64 host pointers");
_Static_assert(sizeof(uint32_t) == 4, "guest address width");
_Static_assert(sizeof(long double) == 8 && LDBL_MANT_DIG == 53, "Apple long double is binary64");
_Static_assert(sizeof(d2r_u128) == 16, "integer fp80 carrier");
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "guest byte order");
