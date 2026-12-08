/* d2r/translated_module.h — running a translated second image behind
 * LoadLibraryA / GetProcAddress / FreeLibrary.
 *
 * Decision ADR-004 (docs/ARCHITECTURE.md §2a): the Battle.net version module
 * Diablo II downloads (CheckRevision.dll) runs as C translated ahead of time
 * with the game's own pipeline, never as x86. The game still extracts the
 * module to its temp folder and calls LoadLibraryA on that file. This lane
 * makes that call load the translated build, and nothing else:
 *
 *   - before the guest runs, the host binds each translated build it
 *     carries: the module's name, the sha256 of the exact bytes that were
 *     translated, and the tables tools/recomp/build_game.py emitted for it;
 *   - LoadLibraryA of a file named like a bound module reads the file,
 *     hashes it, and maps it only when the digest is the bound one. Every
 *     other request fails as it always did (ERROR_MOD_NOT_FOUND), nothing
 *     is mapped, and the host is told why;
 *   - the image is mapped at its preferred base for its data only. Nothing
 *     in the file is ever executed: a call to an address in its range
 *     reaches the translated C through the dispatcher's one target table
 *     (merged at init, d2r_translated_module_merge_tables), or traps as any
 *     unknown address does;
 *   - the entry point runs on the calling guest thread, nested, through
 *     d2r_call_guest_ex — the way callbacks and thread procedures enter
 *     guest code.
 *
 * Every function is C11, setup-only unless stated, and never touches a
 * host library loader. The contract in full — who binds what and when, the
 * gate, the entry-point rule, the single-table decision and what is never
 * done — is docs/reversing/TRANSLATED_MODULE.md.
 */
#ifndef D2R_TRANSLATED_MODULE_H
#define D2R_TRANSLATED_MODULE_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/cpu.h"
#include "d2r/dispatch.h"
#include "d2r/pe_image.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Translated builds one process may carry. */
#define D2R_TM_MAX_MODULES 8u

/* Win32 values this lane passes and reports. */
#define D2R_TM_DLL_PROCESS_ATTACH    1u
#define D2R_TM_DLL_PROCESS_DETACH    0u
#define D2R_TM_ERROR_PROC_NOT_FOUND  127u  /* an import nothing answers        */
#define D2R_TM_ERROR_BAD_EXE_FORMAT  193u  /* not an image this runtime maps   */
#define D2R_TM_ERROR_DLL_INIT_FAILED 1114u /* the entry point refused attach   */
#define D2R_TM_ERROR_GEN_FAILURE     31u   /* the image could not be unmapped  */

/* What the host binds: one translated build. All pointers are borrowed and
 * must outlive the binding; the lane copies nothing but the digest and the
 * name. This is what tools/recomp/build_game.py emits for an image. */
typedef struct d2r_translated_module_def {
    const char *name;         /* base name the guest loads it by, e.g.
                               * "CheckRevision.dll": no folder, 1..63 chars */
    const char *sha256_hex;   /* 64 hex digits: the digest of the exact bytes
                               * that were translated (the build's gate)   */
    const d2r_target *targets;            /* sorted {address -> lifted fn}    */
    uint32_t target_count;                /* > 0                              */
    const d2r_import_contract *contracts; /* the image's import contracts     */
    uint32_t contract_count;              /* > 0                              */
} d2r_translated_module_def;

/* Declare the translated builds this process carries; replaces any earlier
 * set. Setup only, with the guest quiescent: call it before the first guest
 * entry and after every loaded instance was freed. Every table is checked
 * (targets strictly increasing with a body; contracts well-formed; two
 * modules may not share a name). count 0 carries nothing and the module
 * adapters answer exactly as they did before this lane existed. Returns 0,
 * or -1 with `error` filled (untouched tables, nothing bound changes). */
int d2r_translated_module_bind(const d2r_translated_module_def *modules,
                               uint32_t count, char *error, size_t error_size);

/* Forget every binding. Quiescent only: it destroys any instance still
 * loaded without running an entry point, so a host calls it after the
 * dispatcher was shut down. Frees the merged tables. Idempotent. */
void d2r_translated_module_unbind(void);

/* Bound builds, and instances of them loaded in any arena right now. */
uint32_t d2r_translated_module_bound(void);
uint32_t d2r_translated_module_loaded(void);

/* The dispatcher's single tables, with every bound module merged in.
 * Setup only, once per binding and before d2r_dispatch_init /
 * d2r_dispatch_set_contracts. With nothing bound the outputs are the
 * game's own tables, pointer for pointer. Otherwise the targets are one
 * new sorted table (the game's entries untouched and first whenever the
 * addresses allow it) and the contracts are the game's followed by every
 * module contract the game's table lacks; a module contract the game's
 * table already holds must agree with it (convention and stack bytes), and
 * no module target may share an address with a game target or with another
 * module's, else -1 with `error` naming the clash. The lane owns the merged
 * tables until d2r_translated_module_unbind; the dispatcher may keep
 * pointing at them, so shut it down first. */
typedef struct d2r_translated_module_tables {
    const d2r_target *targets;
    uint32_t target_count;
    const d2r_import_contract *contracts;
    uint32_t contract_count;
} d2r_translated_module_tables;
int d2r_translated_module_merge_tables(const d2r_target *game_targets,
                                       uint32_t game_target_count,
                                       const d2r_import_contract *game_contracts,
                                       uint32_t game_contract_count,
                                       d2r_translated_module_tables *out,
                                       char *error, size_t error_size);

/* What the host can show. Every refused load writes one line: it is kept
 * as the last notice, counted, and either handed to this hook or, when no
 * hook is set, printed on stderr as "d2r-translated-module: <line>". The
 * hook runs on the guest's thread without the lane's lock held; it must
 * not call back into this lane. The line for a file that is not the
 * translated build begins "a module was requested that this build does not
 * carry". NULL clears the hook. */
typedef void (*d2r_translated_module_notice_fn)(const char *line, void *user);
void d2r_translated_module_set_notice_hook(d2r_translated_module_notice_fn fn,
                                           void *user);
/* Copy the last notice into `buf` (NUL-terminated, truncated to fit);
 * returns its full length, or -1 when there was none. Any thread. */
int d2r_translated_module_last_notice(char *buf, size_t cap);

typedef struct d2r_translated_module_stats {
    uint32_t bound;      /* builds bound right now                        */
    uint32_t loaded;     /* instances live in any arena                   */
    uint32_t loads;      /* LoadLibraryA calls that mapped an instance    */
    uint32_t frees;      /* FreeLibrary calls that unmapped one           */
    uint32_t refused;    /* LoadLibraryA calls of a bound name that failed */
} d2r_translated_module_stats;
d2r_translated_module_stats d2r_translated_module_get_stats(void);

/* ---- the KERNEL32 module-handle seam -------------------------------------
 * misc_adapters.c owns LoadLibraryA, GetModuleHandleA, GetModuleFileNameA,
 * GetProcAddress and FreeLibrary. For a name that is neither a present
 * module nor the process image, or a handle that is none of its kinds, it
 * asks this lane through one hook table; d2r_translated_module_bind
 * installs it and d2r_translated_module_unbind removes it. Without a hook
 * table (this lane's object not linked, nothing bound) those adapters run
 * exactly the code they ran before. */

typedef struct d2r_translated_module_hooks {
    /* LoadLibraryA(path): the handle (the image's base), or 0 with the last
     * error set. 0 without a last error is not an outcome. */
    uint32_t (*load_library)(d2r_cpu *c, const char *path);
    /* GetModuleHandleA(path) for a loaded instance: its base, else 0. */
    uint32_t (*module_handle)(const char *path);
    /* GetModuleFileNameA(handle): copies the path the guest loaded it by
     * into `out` and returns its length, or -1 when the handle is not this
     * lane's. */
    int (*module_file_name)(uint32_t handle, char *out, size_t cap);
    /* GetProcAddress(handle, name | ordinal): the export's address, or 0
     * with ERROR_PROC_NOT_FOUND to report. *not_ours is set when the handle
     * is not this lane's and the answer is meaningless. */
    uint32_t (*proc_address)(uint32_t handle, const char *name,
                             uint32_t ordinal, int by_ordinal, int *not_ours);
    /* FreeLibrary(handle): 1 freed or still held, 0 failed (last error
     * set), -1 when the handle is not this lane's. */
    int (*free_library)(d2r_cpu *c, uint32_t handle);
} d2r_translated_module_hooks;

/* Defined by the KERNEL32 module-handle adapters (runtime/src/misc_adapters.c):
 * the hook table they consult from then on. Host configuration like a shim
 * registration: set while the guest is quiescent, read by every guest
 * thread, kept by d2r_misc_reset(). Returns 0, or -1 for a table with a
 * missing member (nothing changes). */
int d2r_misc_set_module_hooks(const d2r_translated_module_hooks *hooks);

#ifdef __cplusplus
}
#endif
#endif /* D2R_TRANSLATED_MODULE_H */
