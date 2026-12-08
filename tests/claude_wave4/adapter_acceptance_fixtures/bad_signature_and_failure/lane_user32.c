/* BAD: signatures the harness cannot drive (parameters / static). */
#include "fx_common.h"

int d2r_register_user32(int flags) {
    return flags;
}
static void d2r_register_misc(void) {
}
