/* Independently authored host-only registrar: no game-derived input. */
#include "d2r/dispatch.h"
#include <stdlib.h>
#include <string.h>
static uint32_t d2r_control_a(d2r_cpu *cpu, const uint32_t *args) {
    (void)cpu; (void)args; return 0;
}
static uint32_t d2r_control_b(d2r_cpu *cpu, const uint32_t *args) {
    (void)cpu; (void)args; return 0;
}
void d2r_register_misc(void) {
    static unsigned d2r_calls;
    const char *mode = getenv("D2R_CONTROL_MODE");
    if (!mode) mode = "stable";
    unsigned call = d2r_calls++;
    if (!strcmp(mode, "exit")) exit(0);
    if (call && !strcmp(mode, "exit_second")) exit(0);
    if (call && !strcmp(mode, "empty_second")) return;
    d2r_register_shim("KERNEL32.dll", "Sleep",
                      call && !strcmp(mode, "swap_body") ? d2r_control_b : d2r_control_a,
                      1, D2R_CONV_STDCALL);
}
