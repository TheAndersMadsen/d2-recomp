/* d2r/socket_stub_adapters.h — guest import adapters: WS2_32.dll (by ordinal)
 * as an always-offline Winsock stub.
 *
 * Game.exe 1.14b imports 24 WS2_32 entries by ordinal only. The stub models
 * a Windows machine whose Winsock layer starts but has NO network: no host
 * socket is ever created, no DNS/host lookup is made, nothing is sent or
 * received, and nothing blocks. Every operation that would need a network
 * fails with the documented Winsock error; the pure helpers (htons, ntohs,
 * inet_addr, inet_ntoa, __WSAFDIsSet, WSAGet/SetLastError) behave normally.
 * This file contains no host-socket code and includes no socket headers.
 *
 * Registration contract (d2r/dispatch.h §3):
 *   * call d2r_register_socket_stubs() during frozen process setup — after
 *     d2r_dispatch_init(), before the first guest thread runs; registration
 *     is not serialized against guest execution;
 *   * ordinals can only be registered with d2r_register_shim_ordinal():
 *     d2r_register_shim() rejects a NULL/empty name, so it cannot express an
 *     ordinal import. Every row is __stdcall with nargs = stack_bytes / 4;
 *   * rows carry an explicit PROOF TIER and only non-pending rows are
 *     registered:
 *       - D2R_SOCKET_PROOF_DUAL: catalogue-backed arity plus retained
 *         caller-side corroboration from the bounded conservative review
 *         (SOCKETS.md §Proof), conditional on the recovered P-code and
 *         internal-return summaries. 7 rows.
 *       - D2R_SOCKET_PROOF_CATALOGUE: verified SDK signatures and public
 *         export evidence, without an accepted caller-side proof. 17 rows.
 *         Export ordinals alone cannot promote a row to DUAL.
 *       - D2R_SOCKET_PROOF_PENDING: not registered. A guest that reaches
 *         one traps ("no registered shim") — an honest, loud failure. The
 *         tier exists so a future catalogue demotion has somewhere to go;
 *         nothing is ever silently bound and no arity is doctored.
 *   * registration alone does not bypass the contract catalogue: with a
 *     catalogue installed, the dispatcher also traps on an import whose
 *     contract is "unknown". Binding therefore needs BOTH a non-pending
 *     row here and the catalogue row the abi_contracts lane maintains;
 *     the tests prove both gates.
 *
 * Model (documented in SOCKETS.md):
 *   * WSAStartup(…) succeeds (policy D2R_SOCKET_STARTUP_ACCEPT, default),
 *     counts, and fills WSADATA; WSACleanup balances it.
 *   * Before the first WSAStartup (or after the last WSACleanup) every
 *     network operation fails with WSANOTINITIALISED (10093).
 *   * After WSAStartup every network operation fails with WSAENETDOWN
 *     (10050): SOCKET_ERROR / INVALID_SOCKET / NULL as documented.
 *   * Policy D2R_SOCKET_STARTUP_REFUSE makes WSAStartup return
 *     WSASYSNOTREADY (10091) and never initialise, so the same operations
 *     fail with WSANOTINITIALISED.
 *   * Failure paths write the thread's last-error (the same TEB.LastError
 *     slot GetLastError reads, as on Windows) and never touch guest output
 *     buffers; successes of the pure helpers leave last-error alone.
 */
#ifndef D2R_SOCKET_STUB_ADAPTERS_H
#define D2R_SOCKET_STUB_ADAPTERS_H

#include <stdint.h>

#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Winsock constants (real values). */
#define D2R_SOCKET_ERROR        (-1)
#define D2R_INVALID_SOCKET      0xFFFFFFFFu
#define D2R_INADDR_NONE         0xFFFFFFFFu

#define D2R_WSAEFAULT           10014u
#define D2R_WSAENOTSOCK         10038u
#define D2R_WSAENETDOWN         10050u
#define D2R_WSASYSNOTREADY      10091u
#define D2R_WSAVERNOTSUPPORTED  10092u
#define D2R_WSANOTINITIALISED   10093u

/* 32-bit WSADATA layout (sizeof == 400). */
#define D2R_WSADATA_SIZE            400u
#define D2R_WSADATA_OFF_VERSION     0u
#define D2R_WSADATA_OFF_HIGHVERSION 2u
#define D2R_WSADATA_OFF_DESCRIPTION 4u    /* char[257] */
#define D2R_WSADATA_OFF_STATUS      261u  /* char[129] */
#define D2R_WSADATA_OFF_MAXSOCKETS  390u
#define D2R_WSADATA_OFF_MAXUDPDG    392u
#define D2R_WSADATA_OFF_VENDORINFO  396u
#define D2R_WSA_VERSION_HIGH        0x0202u /* highest version offered: 2.2 */

typedef enum d2r_socket_startup_policy {
    D2R_SOCKET_STARTUP_ACCEPT = 0, /* WSAStartup succeeds, network is down */
    D2R_SOCKET_STARTUP_REFUSE = 1  /* WSAStartup -> WSASYSNOTREADY         */
} d2r_socket_startup_policy;

/* One adapter-table row. `proof` is the evidence tier of the stdcall
 * arity (see the registration contract above); only rows above
 * D2R_SOCKET_PROOF_PENDING are registered. */
typedef struct d2r_socket_stub_adapter {
    uint16_t     ordinal;   /* WS2_32 ordinal (as imported by Game.exe)   */
    const char  *name;      /* public API name this ordinal is bound to    */
    d2r_shim_fn  fn;
    uint8_t      nargs;     /* stack dwords; stdcall                       */
    uint8_t      proof;     /* evidence tier: D2R_SOCKET_PROOF_* below      */
} d2r_socket_stub_adapter;

/* Evidence tiers for d2r_socket_stub_adapter.proof. */
#define D2R_SOCKET_PROOF_PENDING    0 /* unverified: never registered      */
#define D2R_SOCKET_PROOF_CATALOGUE  1 /* abi_contracts handoff verified    */
#define D2R_SOCKET_PROOF_DUAL       2 /* + derived from the shipped binary */

/* The 24 ordinals imported by the observed 1.14b Game.exe (sorted by
 * ordinal). *count receives the row count. */
const d2r_socket_stub_adapter *d2r_socket_stub_table(uint32_t *count);

/* Register every non-pending row (proof above PENDING) with
 * d2r_register_shim_ordinal("WS2_32.dll", ...). Pending rows are
 * deliberately left unregistered (guest calls to them trap). Returns the
 * number registered, or -1 if any registration failed. */
int d2r_register_socket_stubs(void);

/* Choose the WSAStartup policy (default ACCEPT). Setup-time only. */
void d2r_socket_stub_set_startup_policy(d2r_socket_startup_policy policy);

/* Diagnostics (tests). `startup_depth` is the live WSAStartup nesting. */
typedef struct d2r_socket_stub_stats {
    uint64_t failures;       /* operations that returned a Winsock error  */
    uint32_t startup_depth;
} d2r_socket_stub_stats;
d2r_socket_stub_stats d2r_socket_stub_get_stats(void);

/* Forget WSAStartup depth, counters and per-thread inet_ntoa buffers, and
 * restore the default policy (tests; the arena may have been recreated). */
void d2r_socket_stub_reset(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_SOCKET_STUB_ADAPTERS_H */
