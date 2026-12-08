#ifndef D2R_EXCEL_GUEST_CALLBACKS_H
#define D2R_EXCEL_GUEST_CALLBACKS_H

#include "d2r/cpu.h"
#include "d2r/excel_compile.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Standalone, UNINSTALLED bridge. No image/address defaults or ownership of
 * guest objects, memory, CPU, session, stack or scratch. Before binding, the
 * caller must validate its image, these three entry ABIs and the two slot
 * identities against that image. A dispatch target/certificate is NOT image
 * validation. The 1.14b mapping/ABI audit is a separate upstream obligation.
 *
 * Requires one externally serialized host thread, a session-bound CPU and
 * frozen, cooperatively audited dispatch closure. Only ordinary returns and
 * cooperative stops are supported. Aborting traps remain fatal; returning
 * trap hooks, longjmp, cancellation and pthread_exit through this bridge are
 * unsupported. Never reuse this context/CPU after an escaping trap.
 *
 * Caller keeps all borrowed resources live until callbacks unwind and this
 * context is destroyed, and serializes mapping/table/CPU/session changes.
 * Scratch must be exclusively borrowed, disjoint from ALL live guest data
 * (including object backing storage), and unused by other callback contexts.
 * Guest type17 must consume/copy the string synchronously, never retain its
 * address. Scratch bytes are unspecified after a call and reused next call.
 * Caller certifies stack bounds and sufficient space for the whole closure.
 */
typedef struct d2r_excel_guest_config {
    d2r_cpu *cpu;
    uint32_t packed_slot, string_slot;
    uint32_t register_packed, register_string, lookup_packed;
    uint32_t scratch, scratch_size; /* 1..65536 bytes, includes trailing NUL */
    uint32_t stack_low, stack_high; /* exclusive high; current guest stack */
} d2r_excel_guest_config;

typedef enum d2r_excel_guest_status {
    D2R_EXCEL_GUEST_OK = 0,
    D2R_EXCEL_GUEST_ARGUMENT,
    D2R_EXCEL_GUEST_BINDING,
    D2R_EXCEL_GUEST_RANGE,
    D2R_EXCEL_GUEST_REENTRANT,
    D2R_EXCEL_GUEST_STOPPED
} d2r_excel_guest_status;

typedef struct d2r_excel_guest_callbacks d2r_excel_guest_callbacks;

/* NULL on invalid config/allocation failure, without guest writes. Config is
 * copied; CPU memory/session identities are pinned, object pointers are not.
 * Creation does not register targets, certify code, activate an image or clear
 * stop state. Slot contents may be zero until their owning loader creates them.
 */
d2r_excel_guest_callbacks *d2r_excel_guest_callbacks_create(
    const d2r_excel_guest_config *config);
/* Quiescent only; frees host context, never guest storage. NULL is harmless. */
void d2r_excel_guest_callbacks_destroy(d2r_excel_guest_callbacks *bridge);
/* Borrowed callback table, valid until destroy. Missing/filter hooks are NULL.
 * Accepts only auxiliary=0 and exact (type,offset,slot): (10,0,packed),
 * (17,0,string), (13,2,packed). Whole schema/driver validation and scratch
 * preflight remain caller obligations. register row is intentionally unused.
 * Cell/value are valid host objects; cell is NUL-terminated and value must
 * not alias bridge/CPU state or guest storage. Type10 input is compiler's
 * padded LE code, checked against cell, and stays unchanged on success.
 * Type17/13 publish guest EAX only on successful RETURNED. UINT32_MAX is a
 * valid result/miss. Every failure leaves value unchanged, returns nonzero,
 * and latches failure (no reset/retry/fallback, no guest rollback).
 * Reentry poisons the outer call too. Every ordinary outcome restores the
 * complete outer register file, leaving shared session stop state intact.
 */
const d2r_excel_callbacks *d2r_excel_guest_callbacks_table(
    const d2r_excel_guest_callbacks *bridge);
d2r_excel_guest_status d2r_excel_guest_callbacks_status(
    const d2r_excel_guest_callbacks *bridge);
/* Conservative: true once any dispatch was attempted, including lookup.
 * After failure, owner must abort the load/clean up possibly mutated objects;
 * creating another context is not permission to replay on those objects. */
int d2r_excel_guest_callbacks_entered(const d2r_excel_guest_callbacks *bridge);

#ifdef __cplusplus
}
#endif
#endif
