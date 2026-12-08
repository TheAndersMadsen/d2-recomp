/* d2r/address_space.h — flat emulated 32-bit linear address space.
 *
 * Production model (ARCHITECTURE §4): on 64-bit hosts the whole 4 GiB linear
 * space is one PROT_NONE mmap reservation (MAP_NORESERVE where available).
 * Regions are committed explicitly with d2r_mem_map(), re-protected with
 * d2r_mem_protect() and released with d2r_mem_unmap(). Every access goes
 * through the guarded load/store helpers, which validate bounds AND page
 * permissions against a 4 KiB-granularity shadow page table and route all
 * violations to the trap hook. Trapping never relies on SIGSEGV handlers, so
 * guard pages behave identically everywhere — including sanitizer builds.
 *
 * Permissions use the D2R_PROT_* bits. The arena is data-only: lifted code is
 * native C, nothing fetches instructions from the arena, so D2R_PROT_EXEC is
 * tracked in the shadow (for fidelity/queries) but is never requested from
 * the host — important on iOS where W+X mappings are unavailable.
 *
 * Two constructors:
 *   d2r_mem_reserve()  production: full 4 GiB arena, nothing committed.
 *   d2r_mem_create(s)  legacy convenience: reserve + commit [0, s) RW so old
 *                      callers keep byte-exact semantics (d2r_mem_size()
 *                      still bounds every access). Falls back to a calloc
 *                      backend when a 4 GiB reservation is impossible; all
 *                      functions then degrade to bounds-only checks.
 */
#ifndef D2R_ADDRESS_SPACE_H
#define D2R_ADDRESS_SPACE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Shadow page (4 KiB) protection bits, shared by map/protect/query. */
#define D2R_PROT_NONE  0x0u
#define D2R_PROT_READ  0x1u
#define D2R_PROT_WRITE 0x2u
#define D2R_PROT_EXEC  0x4u
#define D2R_PROT_MASK  0x7u

typedef struct d2r_trap_info {
    uint32_t    addr;    /* faulting linear address                  */
    uint32_t    pc;      /* original opcode address (0 if unknown)   */
    uint32_t    width;   /* access width in bytes                    */
    int         is_write;
    const char *what;    /* human-readable trap reason               */
} d2r_trap_info;

typedef void (*d2r_trap_fn)(const d2r_trap_info *info, void *user);

typedef struct d2r_memory d2r_memory;

/* Legacy constructor: commits [0, size) read/write. d2r_mem_size() == size
 * continues to bound every access exactly like the M0 arena did.
 * Residual limitation: if initial mapping AND subsequent arena destruction
 * fail, this legacy API cannot return cleanup ownership with its NULL failure
 * result. Production must use reserve/map/destroy with an explicit owner. */
d2r_memory *d2r_mem_create(uint32_t size);

/* Production constructor: the full 4 GiB linear space, nothing committed.
 * Returns NULL if metadata allocation or reservation fails (e.g. 32-bit).
 * Metadata is allocated before reservation; NULL retains no reservation. */
d2r_memory *d2r_mem_reserve(void);

/* Arena destruction also releases attached loader records. Returns 0 on
 * success; -1 on host munmap failure, retaining mem and all owners for retry.
 * Requires external quiescence, all surviving threads' arena TEBs unbound and
 * dispatch/raw/CPU references cleared BEFORE calling. Does not do those tasks.
 * On success all attached image handles are invalid; null them without calling
 * their destructors. On failure keep cleanup handles; terminal status persists. */
/* Also returns -1 without destruction while an admission scope is active. */
int d2r_mem_destroy(d2r_memory *mem);

/* Terminal host rollback failure. Queries return false/NULL, guarded accesses
 * trap, and region operations return D2R_MEM_FAILED until arena destruction.
 * Previously obtained host pointers must no longer be used. */
#define D2R_MEM_FAILED (-2)
int d2r_mem_failed(const d2r_memory *mem);

/* Intrusive arena lifetime ownership, used by loaders. Attach once; detach
 * before releasing early. release must only free metadata, not access mem.
 * These operations, like region mutations, require external serialization. */
typedef struct d2r_mem_owner {
    struct d2r_mem_owner *next;
    void (*release)(struct d2r_mem_owner *owner);
} d2r_mem_owner;
void d2r_mem_attach_owner(d2r_memory *mem, d2r_mem_owner *owner);
void d2r_mem_detach_owner(d2r_memory *mem, d2r_mem_owner *owner);

/* Internal: forces the calloc fallback backend regardless of host. Used by
 * self-tests to cover both code paths; not part of the production surface. */
d2r_memory *d2r_mem_create_flat(uint32_t size);

/* 1 when `mem` is backed by the mmap reservation (map/protect/unmap and
 * permission checks available), 0 for the calloc fallback backend. */
int d2r_mem_is_arena(const d2r_memory *mem);

/* Commit [addr, addr+size) (4 KiB-rounded outward) with `prot`. Newly mapped
 * 4 KiB pages read as zero. Fails (-1) without side effects if any page in
 * the range is already mapped with different protection; mapping over pages
 * with identical protection is a no-op (idempotent). Host rollback failure
 * instead returns D2R_MEM_FAILED and invalidates the arena; no rollback or
 * free/mapped state is then promised. This applies to all region operations. */
int d2r_mem_map(d2r_memory *mem, uint32_t addr, uint32_t size, int prot);

/* Change protection of an already-committed range (4 KiB-rounded outward).
 * Fails if any page in the range is unmapped. Region operations and queries
 * honor the exact legacy create(size) limit before rounding to pages. */
int d2r_mem_protect(d2r_memory *mem, uint32_t addr, uint32_t size, int prot);

/* Release a committed range back to the trap-on-touch guard state. Backing
 * discard for empty host pages is best effort; live neighbors are retained. */
int d2r_mem_unmap(d2r_memory *mem, uint32_t addr, uint32_t size);

/* 1 when every 4 KiB page overlapping [addr, addr+len) is committed. */
int d2r_mem_is_mapped(const d2r_memory *mem, uint32_t addr, uint32_t len);

/* Nontrapping range predicate: 1 if [addr, addr+len) is in bounds and every
 * overlapping guest page is committed with ALL requested D2R_PROT_* bits.
 * NONE queries commitment only; unknown bits, NULL mem and failed backends
 * return 0. Empty ranges succeed at any in-bounds address (including the
 * legacy one-past-end), without requiring a mapped page. Flat storage is RW,
 * never EXEC; EXEC queries arena shadow metadata, not native executability.
 * Does not touch guest bytes, invoke traps, or change memory/protections.
 * Callers must serialize mapping/protection changes through the subsequent
 * access; this query neither pins memory nor makes asynchronous I/O safe by
 * itself. Existing host_ptr still requires READ even for a WRITE-only range. */
int d2r_mem_can_access(const d2r_memory *mem, uint32_t addr, uint32_t len,
                       int prot);

/* 1 when [addr, addr+len) is entirely untouched guard space (no committed
 * page overlaps it) — the precondition d2r_pe_load checks before mapping. */
int d2r_mem_is_free(const d2r_memory *mem, uint32_t addr, uint32_t len);

/* Host pointer for a validated (bounds-checked, fully mapped and readable)
 * range — for fast bulk ops (section copies, memmove, LUT scans). NULL when
 * the range is not fully accessible. The caller must honor the page
 * protections: writes through the pointer require mapped write permission. */
void *d2r_mem_host_ptr(d2r_memory *mem, uint32_t addr, uint32_t len);

/* Legacy setter: unchanged outside an admission scope. Inside a scope it
 * rejects replacement (including identical pairs) and latches admission off.
 * Use try_set_trap to observe rejection: 0 success, -1 locked/invalid. */
void d2r_mem_set_trap(d2r_memory *mem, d2r_trap_fn trap, void *user);
int d2r_mem_try_set_trap(d2r_memory *mem, d2r_trap_fn trap, void *user);

/* Optional, single-scope memory callback admission. No CPU/SEH dependency or
 * default enablement. Serialized, trusted host bookkeeping, not a sandbox.
 * The live catch supplies a stable context and a returning participant:
 * PROBE verifies the declared boundary is live; CLOSE consumes it only after
 * normal owner epilogues; RETIRE consumes it and retires abandoned owners.
 * Return 0 for success, nonzero for failure (without boundary mutation).
 * The participant must not reenter memory APIs or escape. Its context and
 * trap user data must remain stable; C cannot verify an actual live setjmp or
 * prevent arbitrary callback longjmp. All escapes must reach this catch.
 * The participant exclusively owns boundary consumption. No probe can prove
 * native catch liveness or immutable pointee contents; these are host duties.
 * Tokens/context must outlive the scope; tokens expire at memory destruction.
 * No nesting on the same memory; separate memories have independent scopes. */
typedef enum d2r_mem_recovery_action {
    D2R_MEM_RECOVERY_PROBE,
    D2R_MEM_RECOVERY_CLOSE,
    D2R_MEM_RECOVERY_RETIRE
} d2r_mem_recovery_action;
typedef int (*d2r_mem_recovery_fn)(void *catch_user,
                                    d2r_mem_recovery_action action);
typedef struct d2r_mem_recovery_token {
    const d2r_memory *memory;
    uint64_t generation;
} d2r_mem_recovery_token;

/* begin compares the exact current non-NULL callback/user, verifies PROBE,
 * freezes setters/destruction, and returns a nonwrapping token. Failures leave
 * out untouched. 0 success, -1 invalid/busy/mismatch/participant failure.
 * ready is a mandatory gate BEFORE optional owner entry: 1 only for the exact
 * memory/token, healthy scope, no pending callback and successful PROBE.
 * CPU/memory binding and other escape paths remain the integrator's duty.
 * A fault in a rejected, pending, or failed-PROBE scope aborts through the
 * default trap; nested memory traps are unsupported. Valid memory accesses
 * are not an owner-entry gate and still require callers to check ready. */
int d2r_mem_recovery_begin(d2r_memory *mem, d2r_trap_fn expected,
    void *expected_user, d2r_mem_recovery_fn participant, void *catch_user,
    d2r_mem_recovery_token *out);
int d2r_mem_recovery_ready(d2r_memory *mem, d2r_mem_recovery_token token);
/* Normal close invokes CLOSE; pending memory escape cannot close normally.
 * At the surviving catch call recover BEFORE CPU/owner reuse. It invokes
 * RETIRE, then releases the scope, including a mutation-rejected scope.
 * recover also handles declared non-memory escapes. No implicit longjmp
 * detection: pending means callback entered without observed return.
 * Failure keeps scope locked for explicit retry/terminal handling. Neither
 * operation may be called from inside a running trap or participant.
 * No guest resume, state restoration, cleanup, or async-signal safety. */
int d2r_mem_recovery_close(d2r_memory *mem, d2r_mem_recovery_token token);
int d2r_mem_recovery_recover(d2r_memory *mem, d2r_mem_recovery_token token);

uint8_t  d2r_load8(d2r_memory *mem, uint32_t addr, uint32_t pc);
uint16_t d2r_load16(d2r_memory *mem, uint32_t addr, uint32_t pc);
uint32_t d2r_load32(d2r_memory *mem, uint32_t addr, uint32_t pc);

void d2r_store8(d2r_memory *mem, uint32_t addr, uint8_t v, uint32_t pc);
void d2r_store16(d2r_memory *mem, uint32_t addr, uint16_t v, uint32_t pc);
void d2r_store32(d2r_memory *mem, uint32_t addr, uint32_t v, uint32_t pc);

/* memmove semantics; overlapping ranges are legal. */
void d2r_copy(d2r_memory *mem, uint32_t dst, uint32_t src, uint32_t n,
              uint32_t pc);

void d2r_mem_write_proto_seed(d2r_memory *mem, uint32_t addr,
                              const void *data, uint32_t n, uint32_t pc);
uint32_t d2r_mem_size(const d2r_memory *mem);

#ifdef __cplusplus
}
#endif
#endif /* D2R_ADDRESS_SPACE_H */
