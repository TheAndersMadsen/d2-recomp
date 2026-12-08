#include "apple_primary_host.h"
#include "d2r/dispatch.h"
#include <stdio.h>

extern const d2r_target g_d2r_targets[];
extern const uint32_t g_d2r_target_count;
extern const d2r_import_contract g_d2r_import_contracts[];
extern const uint32_t g_d2r_import_contract_count;

/* MAC_FIRST_RUN gap A2: the first executable on any platform that links the
 * authored primary host (d2rapple_primary_host) and the real translated game
 * (game114b) together. Native linkage only — no guest target is entered, no
 * PE is mapped and no instruction is interpreted; the boot-owned consumer
 * that actually runs the game remains gap A1's remaining step. */
int main(void) {
    if (!g_d2r_target_count || !g_d2r_import_contract_count) return 1;
    /* Force actual archive members from BOTH sides into the native link: the
     * game's generated metadata tables and the authored admission boundary
     * (referenced, never called here). */
    const volatile void *targets = g_d2r_targets;
    const volatile void *contracts = g_d2r_import_contracts;
    int (*volatile bridge)(d2r_apple_primary_host **, d2r_apple_resources *,
                           const d2r_game_launch_spec *, const d2r_video_backend *,
                           uint32_t, d2r_apple_lifecycle *, d2r_apple_user32_input *,
                           char *, size_t) = d2r_apple_primary_host_prepare;
    if (!targets || !contracts || !bridge) return 1;
    printf("apple combined archive: PASS (%u targets, %u import contracts; "
           "primary host + translated game in one executable, native linkage only)\n",
           g_d2r_target_count, g_d2r_import_contract_count);
    return 0;
}
