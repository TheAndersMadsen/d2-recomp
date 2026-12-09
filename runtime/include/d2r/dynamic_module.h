/* d2r/dynamic_module.h — translated dynamic (VirtualAlloc-relocated) modules.
 *
 * Blizzard's custom `.mod` loader in Game.exe (Warden client) unpacks and
 * relocates code into a freshly allocated VirtualAlloc region, protects pages,
 * and calls FlushInstructionCache before invoking the module entry point.
 *
 * This lane observes FlushInstructionCache / VirtualFree(MEM_RELEASE):
 *   - before guest execution, the host binds each translated `.mod` build it
 *     carries: name, SHA-256 of the canonical un-relocated mapped image (with
 *     any resolved IAT pointers zeroed), canonical base VA used during lifting,
 *     mapped size, and sorted `{canonical_va -> fn}` targets;
 *   - on FlushInstructionCache inside a VirtualAlloc region whose header and
 *     relocation table parse cleanly, the lane copies the mapped bytes, applies
 *     the inverse base relocation, computes SHA-256, and registers the live
 *     instance only when digest and mapped size match a bound definition;
 *   - untranslated modules are never executed: they are logged with their
 *     full SHA-256 digest and refused, causing any control transfer into them
 *     to trap loudly through the dispatcher;
 *   - calls into a registered live region map `(target - live_base) +
 *     canonical_base`, save the previous `d2r_mod_base(c)`, set `live_base`,
 *     invoke the lifted target, and restore `d2r_mod_base(c)` on return.
 */
#ifndef D2R_DYNAMIC_MODULE_H
#define D2R_DYNAMIC_MODULE_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/cpu.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Dynamic translated builds one process may carry. */
#define D2R_DM_MAX_MODULES 8u

typedef struct d2r_dynamic_module_def {
    const char *name;           /* human name, e.g. "warden-maiev" (1..63 chars) */
    const char *sha256_hex;     /* 64 hex chars: canonical un-relocated SHA-256  */
    uint32_t    canonical_base; /* base VA passed to the lifter (e.g. 0x12000000u) */
    uint32_t    mapped_size;    /* expected header mapped_size (hdr[0])          */
    const d2r_target *targets;  /* sorted {canonical_va -> lifted fn}            */
    uint32_t    target_count;   /* > 0                                           */
} d2r_dynamic_module_def;

/* Bind the dynamic translated builds this process carries; replaces any prior
 * binding. Setup/teardown with no live instances loaded (unless unbinding via
 * d2r_dynamic_module_unbind). count == 0 clears bindings and hooks.
 * Returns 0, or -1 with `error` filled on invalid input or live instances. */
int d2r_dynamic_module_bind(const d2r_dynamic_module_def *defs, uint32_t count,
                            char *error, size_t error_size);

/* Forget every binding and live instance, and clear runtime hooks.
 * Call during quiescent teardown alongside d2r_dispatch_shutdown(). */
void d2r_dynamic_module_unbind(void);

uint32_t d2r_dynamic_module_bound(void);
uint32_t d2r_dynamic_module_loaded(void);

typedef struct d2r_dynamic_module_stats {
    uint32_t bound;
    uint32_t loaded;
    uint32_t registered;
    uint32_t unregistered;
    uint32_t refused;
} d2r_dynamic_module_stats;
d2r_dynamic_module_stats d2r_dynamic_module_get_stats(void);

/* Copy last diagnostic notice into `buf` (returns length, or -1 if none). */
int d2r_dynamic_module_last_notice(char *buf, size_t cap);

#ifdef __cplusplus
}
#endif
#endif /* D2R_DYNAMIC_MODULE_H */
