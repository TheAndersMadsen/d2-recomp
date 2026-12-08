/* Opt-in primary execution for game_runtime_session's existing run callback. */
#ifndef D2R_GAME_PRIMARY_H
#define D2R_GAME_PRIMARY_H
#include "game_runtime_session.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct d2r_game_primary d2r_game_primary;
typedef enum d2r_game_primary_result {
    D2R_PRIMARY_SETUP_FAILED = -1,
    D2R_PRIMARY_RETURNED = 0,
    D2R_PRIMARY_STOPPED = 1
} d2r_game_primary_result;
/* Prepare-thread only, before start/adoption: borrow PREPARED runtime, its
 * shared session and dispatch arena; copy entry/arguments. No certification,
 * mappings or guest entry here. Runtime must survive release/destroy. Arena
 * must survive release unless its exclusive owner transfers it below.
 * Exclusive ownership of the fixed main stack/TEB/PEB ranges is required;
 * existing mappings are refused, never adopted. */
d2r_game_primary *d2r_game_primary_create(d2r_game_runtime *, d2r_memory *);
/* One-shot Apple run callback, on the primary caller thread (not prepare
 * owner). Only ordinary RETURNED/STOPPED closure is supported: no cancellation,
 * pthread_exit, longjmp or escaping trap. Reentry/repeat is rejected. Installs
 * a fresh CPU/TEB, binds the borrowed guest session and restores caller TLS.
 * Returns the enum above, NOT guest EAX. Never retires runtime or unmaps memory.
 * Setup region mutations require external serialization against other mapping
 * activity. Children may start only after setup. Owner must use the composition
 * stop bridge/polling and independently wake blocked authored services. */
int d2r_game_primary_run(d2r_apple_session *, void *);
/* Owner only AFTER actual primary join (or proven failed/unattempted start).
 * Read EAX only for RETURNED. A completion flag is not evidence of native join.
 * Returns 1 if run finished, 0 otherwise; never writes EAX for other results. */
int d2r_game_primary_result_read(d2r_game_primary *,
    d2r_game_primary_result *, uint32_t *eax);
/* Optional exclusive arena ownership transfer, owner thread only, AFTER the
 * same proven joins/unstarted exclusion and runtime retirement as release.
 * Consumes *arena_owner (sets NULL); failure leaves ownership unchanged.
 * The pointer must be the unique destruction authority, not a borrowed alias.
 * Shared owners must first consolidate authority and retire ALL other arena
 * users/CPUs/TEBs/raw pointers; an individual borrower cannot authorize this.
 * C cannot discover aliases or establish native joins: the host must do so.
 * Transfer works for healthy and terminal arenas. It does not destroy anything
 * or transfer the runtime/guest session. Only subsequent checked release can
 * discharge ownership; failed destruction retains the adapter as retry handle.
 * Image handles/other aliases become unusable once transferred: on READY they
 * are invalid and must be nulled without destruction. Never free the arena
 * separately after a successful transfer. Not a caller-asserted destroy witness. */
int d2r_game_primary_take_arena(d2r_game_primary *, d2r_memory **arena_owner);
/* Use inside composition release_resources, after actual primary/child/producer/
 * output joins, media release, Apple session destruction and runtime retirement.
 * Owner only. With a borrowed arena, READY means all adapter regions released;
 * then its owner may release image/arena. PENDING before run completion/runtime
 * retirement, FAILED on region or whole-arena destruction failure.
 * Successful releases latch; failed regions remain owned for retry. Unstarted
 * adapter is releasable only with external proof startup is now impossible.
 * With a borrowed terminal arena, FAILED retains the ledger: the exclusive
 * owner must use take_arena before retry. With transferred arena ownership,
 * READY additionally proves checked whole-arena destruction, including attached
 * image metadata. Terminal arenas skip region operations; failed destruction
 * retains all dependencies for retry. Never releases runtime/shared session. */
d2r_apple_completion_status d2r_game_primary_release(d2r_game_primary *);
/* Owner only, after READY, before runtime destruction. NULL is idempotent. */
int d2r_game_primary_destroy(d2r_game_primary **);
#ifdef __cplusplus
}
#endif
#endif
