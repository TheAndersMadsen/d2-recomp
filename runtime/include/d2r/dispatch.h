/* d2r/dispatch.h — runtime glue between lifted code, IAT thunks and shims.
 *
 * Lifted code (tools/recomp/pcodelift.py) resolves every computed control
 * transfer — CALLIND, BRANCHIND, tail jumps, direct CALLs to addresses that
 * were not lifted — through d2r_dispatch()/d2r_call_extern() in cpu.c.
 * Those binary-search the generated {address -> lifted fn} table
 * (targets.c, from tools/recomp/build_game.py). Everything that misses the
 * table lands in this module's resolver:
 *
 *   * synthetic IAT thunk addresses (0xFFF00000+, LOADER.md §3) are mapped
 *     to the import they stand for (d2r_pe_thunk_lookup on every image
 *     added with d2r_dispatch_add_image) and from there to a native shim
 *     registered by DLL + name (or ordinal). The shim call is marshaled
 *     exactly like the x86 callee it replaces: arguments are the dwords
 *     above the return address on the guest stack, the result goes to EAX,
 *     the return address is popped into EIP and — for __stdcall imports —
 *     the callee pops its own arguments;
 *   * anything else traps loudly with the target, the calling pc, the
 *     nearest lifted function (f_XXXXXXXX+0xNN) and the import name when
 *     the target is a thunk without a shim.
 *
 * It also implements winshim's thread contract (d2r_thread_entry_hook,
 * declared in d2r/winshim.h): a guest thread runs on the native pthread
 * winshim created, with the arena stack + TEB winshim installed.
 *
 * Contract with winshim / the platform shell (LIFTER.md §9):
 *   1. d2r_dispatch_init(mem, g_d2r_targets, g_d2r_target_count) once;
 *   2. d2r_pe_load(...) then d2r_dispatch_add_image(img);
 *   3. d2r_register_shim(...) for every import with a native body
 *      while guest threads are quiescent, before guest execution;
 *   4. d2r_thread_setup_main(...) on the main thread, then
 *      d2r_call_guest(...) to enter guest code.
 * Initialization, image/contract changes, shim registration/replacement and
 * reset require external serialization with guest execution. Concurrent
 * calls use the frozen tables; the cache does not make table mutation safe.
 * Keep the arena, images, targets and contracts alive until workers and all
 * callbacks finish. See d2r_dispatch_shutdown for the required teardown order.
 */
#ifndef D2R_DISPATCH_H
#define D2R_DISPATCH_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/cpu.h"
#include "d2r/pe_image.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- shims ---------------------------------------------------------------- */

typedef enum d2r_conv {
    D2R_CONV_STDCALL = 0, /* callee pops nargs dwords (WINAPI)        */
    D2R_CONV_CDECL   = 1  /* caller pops (msvcrt-style, varargs)      */
} d2r_conv;

#define D2R_SHIM_MAX_ARGS 16u

/* A native import body. `args[i]` is the i-th dword argument (guest stack
 * [ESP+4+4i] at the call). The return value lands in EAX; shims needing
 * EDX:EAX or ST0 results write `c` directly. Shims may read further
 * (vararg) dwords with d2r_shim_arg(). The calling thread's context is
 * also available as d2r_current_cpu(). */
typedef uint32_t (*d2r_shim_fn)(d2r_cpu *c, const uint32_t *args);

/* `nargs` is the number of stack DWORDS the shim reads (= the contract's
 * stack_bytes / 4, NOT the C parameter count: PtInRect takes a RECT* and a
 * by-value POINT = 3 dwords / 12 bytes). For cdecl varargs it is the fixed
 * part; read the rest with d2r_shim_arg(). */

/* Register a shim for DLL!name (case-insensitive DLL and exact name, as in
 * the import table) or DLL!#ordinal. nargs <= D2R_SHIM_MAX_ARGS. Later
 * registrations for the same import replace earlier ones (including
 * bindings already cached). Returns 0, or -1 on bad arguments / full
 * registry. Thread-safe. */
int d2r_register_shim(const char *dll, const char *name, d2r_shim_fn fn,
                      uint32_t nargs, d2r_conv conv);
int d2r_register_shim_ordinal(const char *dll, uint32_t ordinal,
                              d2r_shim_fn fn, uint32_t nargs, d2r_conv conv);
/* Body grade of a registration (HLE_AUDIT P3#6: the stub level is declared,
 * not inferred). full = real behaviour; diag = diagnostic-grade seam with a
 * documented deviation (logging stubs, refused families); stub = deliberately
 * unavailable with documented failure values. Every non-full dispatch of the
 * entry logs one "UN_IMPL <DLL>!<name>" line (d2r_stub_notice, deduped per
 * entry), so a run can be diffed on which unimplemented takeovers fired. */
typedef enum d2r_shim_level {
    D2R_SHIM_FULL = 0,
    D2R_SHIM_DIAG = 1,
    D2R_SHIM_STUB = 2
} d2r_shim_level;
/* The same registrations with the takeover's provenance (HLE_AUDIT rule 1:
 * every HLE takeover states a reason). `lane` names the adapter lane that
 * owns the takeover; `reason` states why it exists — its bring-up contract
 * or documented failure values — in place of a source comment; `level`
 * declares the body grade above. All three are copied into the registry
 * entry ("" / D2R_SHIM_FULL when NULL) and read back through
 * d2r_dispatch_shim_view; lane <= 31 and reason <= 159 bytes, else -1.
 * The plain forms above register with an empty lane/reason, level full. */
int d2r_register_shim_ex(const char *dll, const char *name, d2r_shim_fn fn,
                         uint32_t nargs, d2r_conv conv,
                         const char *lane, const char *reason,
                         d2r_shim_level level);
int d2r_register_shim_ordinal_ex(const char *dll, uint32_t ordinal,
                                 d2r_shim_fn fn, uint32_t nargs, d2r_conv conv,
                                 const char *lane, const char *reason,
                                 d2r_shim_level level);

/* Read-back view of one registration: the reason trail any host can audit
 * (the boot probe interposes only its own lanes; game_primary and the Apple
 * binding have no interposed layer and read here). */
typedef struct d2r_shim_view {
    char dll[32];
    char name[64];      /* "" for ordinal registrations               */
    uint32_t ordinal;
    uint32_t nargs;
    d2r_conv conv;
    char lane[32];      /* "" when the registration did not state one */
    char reason[160];   /* "" when the registration did not state one */
    d2r_shim_level level; /* declared body grade (full when unstated)  */
} d2r_shim_view;
/* Number of live registrations (registry order; d2r_register_shim is
 * last-wins, so a replaced import keeps its original slot). */
uint32_t d2r_dispatch_shim_count(void);
/* Copy registration `index` (< d2r_dispatch_shim_count()) into *out.
 * Returns 0, or -1 for NULL / out-of-range (output untouched). Thread-safe. */
int d2r_dispatch_shim_view(uint32_t index, d2r_shim_view *out);
/* Forget every registration and binding (tests). */
void d2r_shim_reset(void);

/* ---- import ABI contracts (metadata/win32-import-contracts.json) ---------- */

typedef enum d2r_contract_conv {
    D2R_CONTRACT_STDCALL = 0,
    D2R_CONTRACT_CDECL   = 1,
    D2R_CONTRACT_UNKNOWN = 2
} d2r_contract_conv;

typedef struct d2r_import_contract {
    const char *dll;          /* lowercase "kernel32.dll"                  */
    const char *name;         /* NULL for ordinal identities               */
    uint16_t    ordinal;
    uint8_t     conv;         /* d2r_contract_conv                         */
    int16_t     stack_bytes;  /* fixed argument bytes; -1 variadic/unknown */
} d2r_import_contract;

/* Install the contract catalogue (table referenced, not copied; NULL/0 to
 * remove). With a catalogue installed, binding an import:
 *   - traps if the import has no contract or an unknown/invalid convention;
 *   - traps if the registered shim disagrees (convention, or stdcall
 *     nargs*4 != stack_bytes);
 *   - pops exactly stack_bytes for stdcall, 0 for cdecl (any arity).
 * Without a catalogue (unit tests) the registration alone decides.
 * tools/recomp/build_game.py generates g_d2r_import_contracts[] (contracts.c). */
void d2r_dispatch_set_contracts(const d2r_import_contract *table,
                                uint32_t count);

/* i-th dword argument of the import currently executing (0-based), for
 * vararg shims (wsprintfA, ...). */
uint32_t d2r_shim_arg(d2r_cpu *c, uint32_t i);

/* ---- process / image wiring ----------------------------------------------- */

/* Install the lifted-function table and the unresolved-target resolver;
 * remember `mem` as the process arena (thread entry needs it). This does not
 * reset an earlier process. Shut it down before initializing another one. */
void d2r_dispatch_init(d2r_memory *mem, const d2r_target *targets,
                       uint32_t count);
d2r_memory *d2r_dispatch_memory(void);

/* Quiescent process teardown; idempotent. The caller MUST:
 * 1. Prevent new guest entries/callbacks; stop and join all guest workers and
 *    drain callbacks. This function does not stop threads or establish that
 *    quiescence, and must not be called inside a guest call or shim.
 * 2. On every surviving host thread bound to this arena (including main),
 *    call d2r_teb_install(NULL) WHILE THE ARENA STILL LIVES. Only that thread
 *    can unbind its TEB. Worker thread cleanup must finish before step 3.
 * 3. Call this function under external serialization with all dispatch APIs.
 *    It drops images/cache/registrations/contracts, arena reference, targets,
 *    unresolved hook, CPU trap hook/user, stats and this thread's current CPU.
 *    It neither frees images/arena nor resets Winshim/adapter/PE allocator state.
 * 4. Explicitly clear every caller-owned CPU (at least cpu.mem and registers),
 *    raw arena/TEB pointer, callback context and adapter reference. External
 *    pointers cannot be enumerated by the dispatcher. Clear the arena trap
 *    hook/user separately if their lifetime ends before an arena-destroy retry.
 * 5. Destroy images/arena, checking results. Failed objects remain owned;
 *    retry ordinary failures only. Terminal arenas remain terminal and can
 *    only be destroyed. Successful arena release invalidates ALL attached
 *    image handles: clear them without dereferencing or destroying them again.
 * Reinitialize and reinstall hooks/tables only after the prior process has
 * been released. Caller-owned cleanup handles must survive a destroy failure.
 */
void d2r_dispatch_shutdown(void);

/* Quiescent unregister, before destroying an image. Drops every registration
 * of img and all cached bindings without dereferencing img. Returns 0 if found,
 * -1 for NULL/not registered. Does not destroy img or reset thunk allocation.
 * On PE destroy failure, retain the unregistered handle for cleanup; re-register
 * only if the arena is healthy and guest execution is deliberately resumed. */
int d2r_dispatch_remove_image(const d2r_pe_image *img);

/* Make an image's synthetic IAT thunks resolvable. Up to 8 images. */
int d2r_dispatch_add_image(const d2r_pe_image *img);

/* Images loaded while guest threads run: a translated module behind
 * LoadLibraryA (d2r/translated_module.h). The list above is frozen once the
 * guest runs; this one may grow and shrink at any time. A live image is
 * looked up only where the registry lock is already held (the binding
 * path), so an image is never read after d2r_dispatch_remove_live_image
 * returns, and a removal resets nothing: every cached binding in the
 * process stays as it was. An image belongs to one of the two lists, never
 * both. Up to 8 live images; d2r_dispatch_shutdown drops them. Returns 0,
 * or -1 for NULL, a duplicate or a full registry. */
int d2r_dispatch_add_live_image(const d2r_pe_image *img);
/* Returns 0 if found, -1 for NULL/not registered. Does not destroy img:
 * the caller does that after this returns. */
int d2r_dispatch_remove_live_image(const d2r_pe_image *img);

/* Human-readable description of a guest address into buf: "f_00401000+0x1c",
 * "thunk 0xfff00570 = KERNEL32.dll!GetTickCount [shim]", ... */
void d2r_dispatch_describe(uint32_t addr, char *buf, size_t n);

/* Counters (diagnostics / tests). */
typedef struct d2r_dispatch_stats {
    uint64_t shim_calls;     /* successful native shim invocations       */
    uint64_t unresolved;     /* traps raised by the resolver             */
} d2r_dispatch_stats;
d2r_dispatch_stats d2r_dispatch_get_stats(void);

/* ---- entering guest code ----------------------------------------------------- */

/* Return-address sentinel pushed by d2r_call_guest (top guard page: never a
 * valid code address). */
#define D2R_GUEST_RET_SENTINEL 0xFFFFFFF8u

/* Call guest function `target` like an x86 caller would: push args
 * right-to-left and a sentinel return address on the guest stack at ESP,
 * run it (lifted fn or shim), then restore ESP to its entry value (works
 * for stdcall and cdecl callees alike). Returns EAX. Sets the per-thread
 * current cpu for the duration. Traps if the callee did not return through
 * the sentinel (EIP mismatch = stack imbalance). Legacy/unbound CPUs only;
 * bound cooperative CPUs must consume d2r_call_guest_ex outcomes. */
uint32_t d2r_call_guest(d2r_cpu *c, uint32_t target, const uint32_t *args,
                        uint32_t nargs);

typedef enum d2r_guest_outcome {
    D2R_GUEST_RETURNED = 0,
    D2R_GUEST_STOPPED = 1
} d2r_guest_outcome;
/* EAX output is written only on RETURNED. STOPPED is never inferred from EAX.
 * Both outcomes restore ESP/current CPU; only RETURNED checks the sentinel. */
d2r_guest_outcome d2r_call_guest_ex(d2r_cpu *c, uint32_t target,
    const uint32_t *args, uint32_t nargs, uint32_t *eax);
/* Explicit native audit declaration; ordinary registration clears capability.
 * Only audited ordinary-return cleanup paths may use this API. USER32 and
 * production CRT replacements have not been audited and must not use it.
 * The _ex form carries the same provenance (lane/reason/level) as
 * d2r_register_shim_ex. */
int d2r_register_cooperative_shim(const char *dll, const char *name,
    d2r_shim_fn fn, uint32_t nargs, d2r_conv conv, uint32_t abi);
int d2r_register_cooperative_shim_ex(const char *dll, const char *name,
    d2r_shim_fn fn, uint32_t nargs, d2r_conv conv, uint32_t abi,
    const char *lane, const char *reason, d2r_shim_level level);

/* The context of the guest code running on this thread (NULL outside). */
d2r_cpu *d2r_current_cpu(void);

/* Optional hook for dynamically mapped translated modules (dynamic_module.h):
 * called by resolver() after IAT thunk binding misses and before trapping.
 * Returning nonzero indicates the call was handled. NULL clears. */
typedef int (*d2r_dynamic_dispatch_fn)(d2r_cpu *c, uint32_t target, uint32_t pc);
void d2r_dispatch_set_dynamic_hook(d2r_dynamic_dispatch_fn fn);

/* ---- threads ------------------------------------------------------------------- */

/* Main thread, per LOADER.md §2: commit the 1 MiB stack at 0x00200000 and
 * the TEB/PEB pages (0x7FFDE000 / 0x7FFDF000), install the arena TEB, init
 * `c` (d2r_cpu_init), point ESP at 0x002FF000 and FS_OFFSET at the TEB.
 * Returns 0 or -1 (mapping conflict). */
#define D2R_MAIN_STACK_LIMIT 0x00200000u
#define D2R_MAIN_STACK_BASE  0x00300000u
#define D2R_MAIN_ESP         0x002FF000u
#define D2R_MAIN_TEB         0x7FFDE000u
#define D2R_PEB              0x7FFDF000u
int d2r_thread_setup_main(d2r_cpu *c, d2r_memory *mem);

/* winshim's CreateThread trampoline contract (d2r/winshim.h): run
 * ThreadProc `start_address`(parameter) as __stdcall on the calling native
 * thread, using the arena TEB winshim installed (d2r_teb_current(): `self`
 * = TEB linear address, `stack_base` = top of the committed guest stack)
 * and the arena from d2r_dispatch_init. Returns the guest exit code (EAX).
 * Traps if the dispatcher is not initialized or the thread has no arena
 * TEB/stack. Implemented in dispatch.c. */
uint32_t d2r_thread_entry_hook(uint32_t start_address, uint32_t parameter);

/* Build an opt-in production binding for d2r_thread_group_begin_stop (winshim.h).
 * Returns 0, or -1 for NULL arguments (output unchanged). Does not begin a group,
 * bind primary CPUs, or certify CreateThread imports. The descriptor is copied
 * by begin_stop; session, dispatch tables and arena must survive barrier COMPLETE
 * and successful group_end, including BUSY/INCOMPLETE retries. The group's arena
 * must be the initialized dispatch arena. Entry uses the installed worker TEB,
 * a fresh session-bound CPU and explicit RETURNED/STOPPED ordinary unwind.
 * Winshim owns TEB restoration and stack/TEB release. Legacy entry is unchanged.
 */
struct d2r_thread_stop_binding;
int d2r_dispatch_worker_binding(d2r_guest_session *session,
    struct d2r_thread_stop_binding *binding);

#ifdef __cplusplus
}
#endif
#endif /* D2R_DISPATCH_H */
