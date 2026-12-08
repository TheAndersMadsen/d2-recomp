/* w80-tcpip: boot_probe link inputs for registration-order/failure tests.
 * Replaces run_boot.py's generated boot_lanes.c and the lifted game tables
 * with authored stand-ins; no game code. W80_LANES selects the lane table:
 *   0 production order: socket_stub, then winsock
 *   1 reversed: winsock, then socket_stub (stubs would override winsock)
 *   2 winsock registrar fails (-1)
 *   3 winsock lane absent (build links no winsock source at all) */
#include "d2r/address_space.h"
#include "d2r/dispatch.h"

typedef struct d2r_boot_lane {
    const char *name;
    const char *status;
    int (*reg)(d2r_memory *mem);
} d2r_boot_lane;

int d2r_register_socket_stubs(void);
static int lane_socket_stub(d2r_memory *mem) { (void)mem; return d2r_register_socket_stubs(); }
#if W80_LANES == 0 || W80_LANES == 1
int d2r_register_winsock(void);
static int lane_winsock(d2r_memory *mem) { (void)mem; return d2r_register_winsock(); }
#endif
#if W80_LANES == 2
static int lane_winsock_fails(d2r_memory *mem) { (void)mem; return -1; }
#endif

const d2r_boot_lane g_d2r_boot_lanes[] = {
#if W80_LANES == 0
    {"socket_stub", "linked", lane_socket_stub},
    {"winsock", "linked", lane_winsock},
#elif W80_LANES == 1
    {"winsock", "linked", lane_winsock},
    {"socket_stub", "linked", lane_socket_stub},
#elif W80_LANES == 2
    {"socket_stub", "linked", lane_socket_stub},
    {"winsock", "linked", lane_winsock_fails},
#else
    {"socket_stub", "linked", lane_socket_stub},
    {"winsock", "no-register-function", 0},
#endif
};
const uint32_t g_d2r_boot_lane_count = sizeof g_d2r_boot_lanes / sizeof g_d2r_boot_lanes[0];

static void entry_unused(d2r_cpu *c) { (void)c; }
const d2r_target g_d2r_targets[] = {{0x00401000u, entry_unused}};
const uint32_t g_d2r_target_count = 1;
const d2r_import_contract g_d2r_import_contracts[1];
const uint32_t g_d2r_import_contract_count = 0;
