/* Opt-in activation bookkeeping only; no guest or host control transfer. */
#ifndef D2R_SEH_ACTIVATION_H
#define D2R_SEH_ACTIVATION_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D2R_SEH_ACTIVATION_LIMIT 256u
#define D2R_SEH_RECOVERY_LIMIT 256u

typedef struct d2r_seh_activation_registry d2r_seh_activation_registry;
typedef struct d2r_seh_activation_token {
    const d2r_seh_activation_registry *registry;
    uint64_t generation;
} d2r_seh_activation_token;

/* Separate namespace from owner tokens; copies become stale together. */
typedef struct d2r_seh_recovery_mark {
    const d2r_seh_activation_registry *registry;
    uint64_t generation;
} d2r_seh_recovery_mark;

typedef enum d2r_seh_activation_result {
    D2R_SEH_ACTIVATION_OK = 0,
    D2R_SEH_ACTIVATION_INVALID,
    D2R_SEH_ACTIVATION_FOREIGN_CPU,
    D2R_SEH_ACTIVATION_FOREIGN_REGISTRY,
    D2R_SEH_ACTIVATION_STALE,
    D2R_SEH_ACTIVATION_BOUNDS,
    D2R_SEH_ACTIVATION_ORDER,
    D2R_SEH_ACTIVATION_EXHAUSTED
} d2r_seh_activation_result;

/* Public layout only for caller-owned storage; all fields are module-private.
 * Start with = {0}, initialize exactly once, never copy/move/reset the object.
 * Registry and CPU identity storage must outlive ALL tokens, including stale
 * ones. Serialize all access. Use one registry per CPU/guest-stack lifetime;
 * a CPU identity is a stable object address, never a guest address. */
typedef struct d2r_seh_activation_entry {
    uint64_t generation;
    uint32_t low;
    uint64_t high;
} d2r_seh_activation_entry;
typedef struct d2r_seh_recovery_entry {
    uint64_t generation;
    size_t owner_depth;
} d2r_seh_recovery_entry;
struct d2r_seh_activation_registry {
    const d2r_seh_activation_registry *self;
    const void *cpu;
    uint32_t stack_low;
    uint64_t stack_high;
    uint64_t last_generation;
    size_t depth;
    d2r_seh_activation_entry entries[D2R_SEH_ACTIVATION_LIMIT];
    uint64_t last_recovery_generation;
    size_t recovery_depth;
    d2r_seh_recovery_entry recovery[D2R_SEH_RECOVERY_LIMIT];
};

/* Bounds are half-open byte ranges, high <= 2^32. No memory is accessed. */
d2r_seh_activation_result d2r_seh_activation_init(
    d2r_seh_activation_registry *registry, const void *cpu,
    uint32_t stack_low, uint64_t stack_high);

/* Enter requires the current top as parent, or NULL for an empty registry.
 * Each entry receives a fresh nonzero generation (never reused or wrapped).
 * low/high is a trusted allowed saved-ESP range, inside the registry stack.
 * Overlapping ranges are permitted: bounds do not establish exact ownership.
 * Capture the returned token with the saved context at its actual owner.
 * out must be separate writable storage, not registry/parent storage. Errors
 * leave it and the registry unchanged. No registration or EIP inference. */
d2r_seh_activation_result d2r_seh_activation_enter(
    d2r_seh_activation_registry *registry, const void *cpu,
    const d2r_seh_activation_token *parent, uint32_t low, uint64_t high,
    d2r_seh_activation_token *out);

/* Validate an explicit saved owner, including ancestors while children live.
 * saved_esp must be inside that owner's allowed range. A selecting SEH
 * registration is intentionally not an input. Success proves only declared
 * bookkeeping liveness, not a live native pad or an enterable EIP. */
d2r_seh_activation_result d2r_seh_activation_validate(
    const d2r_seh_activation_registry *registry, const void *cpu,
    d2r_seh_activation_token owner, uint32_t saved_esp);

/* Normal return: top only. Invalidation: retire owner AND all descendants.
 * Invalidation performs no unwind/cleanup; caller must coordinate resources.
 * Neither operation restores CPU state. Stale/foreign/error calls do nothing.
 * Retiring all entries never resets the generation counter. */
d2r_seh_activation_result d2r_seh_activation_leave(
    d2r_seh_activation_registry *registry, const void *cpu,
    d2r_seh_activation_token owner);
d2r_seh_activation_result d2r_seh_activation_invalidate(
    d2r_seh_activation_registry *registry, const void *cpu,
    d2r_seh_activation_token owner);
/* Optional host recovery protocol. Before calling code that can escape, the
 * live recovery destination marks its current owner prefix (possibly empty).
 * Keep the returned mark and mutable recovery state in stable storage across
 * setjmp/longjmp. out must not alias registry storage. Marks nest in call order;
 * every successful mark must be closed or retired before its host extent ends.
 * mark does NOT install setjmp, wrap callbacks, or enable owner registration. */
d2r_seh_activation_result d2r_seh_recovery_mark_current(
    d2r_seh_activation_registry *registry, const void *cpu,
    d2r_seh_recovery_mark *out);

/* Ordinary completion: only the newest mark, with exactly its saved owner
 * prefix remaining. Live descendants or younger marks yield ORDER unchanged.
 * Returning CPU/memory/unresolved callbacks do not retire anything themselves. */
d2r_seh_activation_result d2r_seh_recovery_close(
    d2r_seh_activation_registry *registry, const void *cpu,
    d2r_seh_recovery_mark mark);

/* At a surviving host catch site, BEFORE any owner validation or registry/CPU
 * reuse, explicitly retire everything entered since mark. Preserves its owner
 * prefix; consumes mark and all younger marks, even at equal/empty depth.
 * Can instead be called immediately before a guaranteed nonreturning escape
 * to that exact boundary. Never continue abandoned wrappers after retirement.
 * Owner leave/invalidate also stales marks whose preserved owners are removed.
 * Stale/foreign/error calls do nothing. Generations never wrap or reset.
 * No arbitrary longjmp detection, host-resource cleanup, guest restoration or
 * native guest resume. Not async-signal-safe: recover to safe host code first.
 * All permitted escape paths must cooperate before enabling wrapper tracking;
 * errors require an explicit terminal/integration decision, never blind reuse. */
d2r_seh_activation_result d2r_seh_recovery_retire(
    d2r_seh_activation_registry *registry, const void *cpu,
    d2r_seh_recovery_mark mark);

#ifdef __cplusplus
}
#endif
#endif
