/* Bounded guest SEH helpers; not a complete Windows exception dispatcher. */
#ifndef D2R_SEH_H
#define D2R_SEH_H
#include "d2r/address_space.h"

#define D2R_SEH_END3 UINT32_MAX
#define D2R_SEH_END4 (UINT32_MAX - 1u)
#define D2R_SEH_MAX_SCOPES 4096u

typedef struct d2r_seh_scope {
    uint32_t entries;    /* guest address of first 12-byte scope record */
    uint32_t count;      /* trusted, validated table extent */
    uint32_t level;      /* guest address of mutable current scope index */
    uint32_t end;        /* END3 or END4, encoded signed sentinel */
    uint32_t frame;      /* registration address, passed through to callback */
    uint32_t ebp;        /* established guest frame base, passed through */
} d2r_seh_scope;

typedef enum d2r_seh_result {
    D2R_SEH_OK = 0,
    D2R_SEH_INVALID,
    D2R_SEH_MEMORY,
    D2R_SEH_CALLBACK_FAILED,
    D2R_SEH_STATE_CHANGED,
    D2R_SEH_UNHANDLED,
    D2R_SEH_NONCONTINUABLE,
    D2R_SEH_UNSUPPORTED,
    D2R_SEH_BAD_DISPOSITION,
    D2R_SEH_RESUME_RETURNED
} d2r_seh_result;

/* Callback executes one finally funclet, returning zero on normal return.
 * It sees the enclosing level already stored in guest memory. It must supply
 * the guest calling convention, preserve the caller's guest registers, and
 * implement any nested/collided exception dispatch itself. No implicit CPU,
 * thread, or native landing-pad state is kept here. */
typedef int (*d2r_seh_finally_fn)(void *user, uint32_t handler,
                                  uint32_t frame, uint32_t ebp);

/* Unwind up to, excluding, target (an ancestor index or the end sentinel).
 * entries holds little-endian {parent, filter, handler} words. Only zero
 * filter entries run during unwind. EH4 callers must decode/validate their
 * table and skip its 16-byte header before entering this API.
 *
 * Preflight rejects bad paths without writes/callbacks. Table, descriptor,
 * memory mappings and permissions must remain stable for the entire call;
 * level must not overlap the table. Caller serializes access to this frame.
 * A returning callback that changes level stops traversal with STATE_CHANGED.
 * Callback failure leaves level advanced (cleanup must never run twice).
 * Memory writes use the arena trap policy; if a write trap returns, MEMORY
 * is returned without executing that scope's handler. This is NOT a complete
 * _local_unwind2/4 override: nested registration and AbnormalTermination
 * state, cookie checks, and non-local transfers belong to the integration.
 */
d2r_seh_result d2r_seh_local_unwind(d2r_memory *mem,
    const d2r_seh_scope *scope, uint32_t target,
    d2r_seh_finally_fn run_finally, void *user);

#define D2R_SEH_CHAIN_END UINT32_MAX
#define D2R_SEH_MAX_FRAMES 256u
#define D2R_SEH_FLAG_NONCONTINUABLE 1u

typedef enum d2r_seh_disposition {
    D2R_SEH_CONTINUE_EXECUTION = 0,
    D2R_SEH_CONTINUE_SEARCH = 1,
    D2R_SEH_NESTED_EXCEPTION = 2,
    D2R_SEH_COLLIDED_UNWIND = 3
} d2r_seh_disposition;

typedef struct d2r_seh_chain {
    uint32_t head;        /* guest address of this thread's FS:[0] slot */
    uint32_t stack_low;   /* inclusive registration storage bound */
    uint64_t stack_high;  /* exclusive bound, at most 2^32 */
    uint32_t max_frames;  /* 1..MAX_FRAMES; exhaustion is INVALID */
    uint32_t flags;       /* immutable exception flags; only 0 or 1 supported */
} d2r_seh_chain;

/* Adapter owns the exception record and mutable saved context through user.
 * It validates their guest layouts and invokes native lifted handler code with
 * the guest ABI (record, registration, context, dispatcher-context). No arena
 * address is a host function pointer. Return zero and write disposition on
 * normal handler return; nonzero means CALLBACK_FAILED. These are registration
 * dispositions, NOT __except filter results (-1/0/1). A returning adapter must
 * restore its temporary guest call state, preserve chain storage, and keep
 * exception flags equal to chain.flags. Nested dispatch is not supplied here. */
typedef int (*d2r_seh_handler_fn)(void *user, uint32_t handler,
                                 uint32_t frame, uint32_t *disposition);

/* Called only for a valid ContinueExecution of a continuable exception.
 * frame identifies the selecting registration, NOT the destination owner.
 * Restore the adapter's saved (possibly handler-modified) exception context
 * and transfer to its EIP with its ESP/registers/flags, without guest CALL or
 * scope/global unwind. Resolve the live destination CPU/stack/pad separately;
 * release abandoned host bookkeeping. Successful transfer MUST NOT return.
 * Any return is RESUME_RETURNED, never success; caller must stop normal guest
 * execution on this error. user/context storage must survive the transfer. */
typedef void (*d2r_seh_resume_fn)(void *user, uint32_t frame);

/* Bounded first-pass registration search over guest {previous, handler} pairs.
 * Preflight validates the entire chain before callbacks: readable aligned
 * records within stack bounds, nonzero handler, no overlap/cycle, bounded
 * length. Head storage may not overlap a record. Empty chain is UNHANDLED.
 * After each successful callback, any changed head/link/handler yields
 * STATE_CHANGED before another handler or resume. Returning successful handlers
 * are also checked for changes to every descriptor field before its reuse.
 * Changes are not rolled back; callback failure takes precedence.
 * ContinueSearch walks outward; ContinueExecution invokes resume. Dispositions
 * 2/3 and flags other than NONCONTINUABLE are UNSUPPORTED; other dispositions
 * are BAD_DISPOSITION. No callbacks for invalid preflight/unsupported flags.
 * Descriptor lifetime, mappings and permissions must stay stable, with serialized
 * access. Transient edits restored before callback return are not detected.
 * This helper never changes FS:[0] or retires a scope. No CPU/fault/CRT wiring.
 */
d2r_seh_result d2r_seh_dispatch(d2r_memory *mem, const d2r_seh_chain *chain,
    d2r_seh_handler_fn handler, d2r_seh_resume_fn resume, void *user);
#endif
