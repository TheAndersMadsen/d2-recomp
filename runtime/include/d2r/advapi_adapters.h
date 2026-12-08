/* d2r/advapi_adapters.h — guest-import adapters for ADVAPI32.dll.
 *
 * d2r_register_advapi() registers native bodies (via d2r_register_shim) for
 * the 19 ADVAPI32 imports in metadata/win32-import-contracts.json: the
 * registry family Game.exe uses on its boot path and the service/SID/user
 * APIs it touches at startup. Every body marshals exactly like the x86
 * callee it replaces — the dwords above the return address — and reads or
 * writes guest memory only through the guarded address-space API, so a bad
 * guest pointer yields ERROR_NOACCESS instead of a host fault.
 *
 * Result-code discipline (the part that is easy to get wrong):
 *   - Reg* functions return their LSTATUS directly and NEVER touch
 *     LastError (that is the Win32 contract).
 *   - BOOL/handle-returning functions (service APIs, GetUserNameA) return
 *     0 and publish the failure through d2r_SetLastError().
 *   - In/out sizes (lpcbData, pcbBuffer) are byte counts for the registry
 *     and CHARACTER counts including the NUL for GetUserNameA, written on
 *     success, on ERROR_MORE_DATA / ERROR_INSUFFICIENT_BUFFER (the size
 *     needed) and left alone on any other failure.
 *
 * Backing store: the existing winshim registry (d2r_Reg*). The base
 * (tier-1) adapter installs no persistence hook and touches no files;
 * hosts that want persistence call d2r_registry_set_persist() themselves.
 *
 * ---------------------------------------------------------------------------
 * Tier 2 — the real registry surface (d2r_advapi_ext_register)
 *
 * The tier-1 delete/enum bodies are pinned by tests/claude_wave4/
 * advapi_test.c to the original "no delete primitive / no enumeration"
 * behaviour of the winshim registry (delete of an existing target refuses
 * with ERROR_ACCESS_DENIED; RegEnumValueA reports end-of-list for every
 * index). They are kept byte-for-byte compatible.
 *
 * d2r_advapi_ext_register() re-registers the registry family with REAL
 * semantics on top of the same winshim tree, plus the names the tier-1
 * table does not carry:
 *
 *   - RegEnumKeyExA/W: real subkey enumeration (creation order, Win32
 *     index semantics, ERROR_NO_MORE_ITEMS exhaustion).
 *   - RegEnumValueA: real value enumeration (same discipline).
 *   - RegQueryInfoKeyA/W: subkey/value counts and max-name/data lengths.
 *   - RegDeleteKeyA/W, RegDeleteValueA/W: real deletes. A deleted name is
 *     hidden from every adapter-visible operation (queries, opens, enum,
 *     info) until re-created; legacy keys can only be deleted when the
 *     adapter sees no subkeys (ERROR_KEY_HAS_CHILDREN otherwise).
 *   - RegFlushKey: re-issues the persistence notification for every value
 *     in the flushed subtree (needs persistence routed through
 *     d2r_advapi_set_persist, see below).
 *   - RegOpenKeyExW / RegDeleteKeyW / RegDeleteValueW: UTF-16LE parity
 *     with the A-variants (names are Latin-1-mappable; ASCII is exact).
 *   - AllocateAndInitializeSid / CheckTokenMembership: deterministic
 *     standard-user answers (a fixed non-NULL SID token, never a member).
 *
 * Registration is last-wins per name (d2r_register_shim contract): a host
 * opts into the real surface by calling d2r_register_advapi() and then
 * d2r_advapi_ext_register(). The base table must be registered too — the
 * extension relies on it for RegCloseKey, GetUserNameA and FreeSid.
 *
 * Fidelity: the extension maintains a shadow index of the tree from every
 * operation that flows through this module (guest imports, and — when
 * routed — the persistence save hook). Values written by raw host calls
 * (d2r_registry_import / d2r_RegSetValueExA without this module) are NOT
 * in the index: they stay queryable through the winshim core but are
 * invisible to enumeration until re-set through the adapter. Hosts should
 * seed boot state with d2r_advapi_import() (tracked) instead of
 * d2r_registry_import().
 *
 * Coverage is NOT the same as header declarations: the tables returned by
 * d2r_advapi_entries() (tier 1) and d2r_advapi_ext_entries() (tier 2) are
 * the authoritative lists of what is registered, and
 * docs/reversing/adapters/ADVAPI.md + docs/fleet/ADVAPI_ADAPTERS.md record
 * which bodies are real, which are deliberate "unsupported" statuses and
 * why.
 *
 * Threading: registration follows dispatch.h (quiescent, before guest
 * threads run). The shims themselves are thread-safe (winshim serialises
 * the registry; key-handle accounting and the shadow index are atomic or
 * adapter-internal under the winshim lock discipline of single-threaded
 * guest dispatch).
 */
#ifndef D2R_ADVAPI_ADAPTERS_H
#define D2R_ADVAPI_ADAPTERS_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/dispatch.h"
#include "d2r/winshim.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Number of ADVAPI32 imports d2r_register_advapi() binds (tier 1: the
 * catalogue rows). */
#define D2R_ADVAPI_SHIM_COUNT 19u

/* Number of imports d2r_advapi_ext_register() binds (tier 2: the real
 * registry family + W parity + the SID pair). */
#define D2R_ADVAPI_EXT_SHIM_COUNT 20u

/* Win32 status codes not already in winshim.h (real values). */
#define D2R_ERROR_NOACCESS                       998u
#define D2R_ERROR_NO_MORE_ITEMS                  259u
#define D2R_ERROR_SERVICE_DOES_NOT_EXIST         1060u
#define D2R_ERROR_FAILED_SERVICE_CONTROLLER_CONNECT 1063u
#define D2R_ERROR_KEY_HAS_CHILDREN               1010u

/* RegCreateKeyEx lpdwDisposition (real values: CREATED_NEW is 1). */
#define D2R_REG_CREATED_NEW_KEY     1u
#define D2R_REG_OPENED_EXISTING_KEY 2u

/* User name reported by GetUserNameA (fixed, deterministic). */
#define D2R_ADVAPI_USER_NAME "player"

/* Fixed non-NULL PSID token returned by AllocateAndInitializeSid. Guests
 * only pass it back to CheckTokenMembership / FreeSid; it is never a
 * guest address. */
#define D2R_ADVAPI_FAKE_SID 0x53494421u

/* One registered import. stack_bytes is the stdcall argument size the shim
 * is registered with (nargs * 4). Tier-1 values must equal the catalogue's;
 * tier-2 values for names the catalogue lacks (W variants, the SID pair)
 * follow the Win32 prototypes (see docs/fleet/ADVAPI_ADAPTERS.md). */
typedef struct d2r_advapi_entry {
    const char *name;
    uint32_t    stack_bytes;
    d2r_conv    conv;
} d2r_advapi_entry;

/* Register every tier-1 ADVAPI32 shim. Returns 0, or -1 if
 * d2r_register_shim refuses one (registry full / bad arguments).
 * Idempotent: registering again replaces the earlier bindings. */
int d2r_register_advapi(void);

/* The tier-1 registration table (D2R_ADVAPI_SHIM_COUNT entries); *count
 * may be NULL. For checkers and tests. */
const d2r_advapi_entry *d2r_advapi_entries(size_t *count);

/* Register the tier-2 (real-semantics) registry surface. Same contract as
 * d2r_register_advapi(); call it AFTER the base registration. */
int d2r_advapi_ext_register(void);

/* The tier-2 registration table (D2R_ADVAPI_EXT_SHIM_COUNT entries). */
const d2r_advapi_entry *d2r_advapi_ext_entries(size_t *count);

/* Persistence with an accurate shadow index: installs wrapped hooks into
 * the winshim registry that feed this module's index (so enumeration sees
 * host-side mutations) before forwarding to `save`/`load`. Mutually
 * exclusive with d2r_registry_set_persist (one hook slot; last call
 * wins). RegFlushKey notifications require this routing. */
void d2r_advapi_set_persist(d2r_reg_save_fn save, d2r_reg_load_fn load,
                            void *user);

/* Tracked create-or-update in the winshim path format
 * "ROOT\subkey\Value" (d2r_registry_import + shadow-index update), so
 * boot-time seeding stays visible to enumeration. */
int d2r_advapi_import(const char *path, uint32_t type, const uint8_t *data,
                      uint32_t len);

/* Forget the adapter's open-key accounting and the shadow index. Call
 * alongside d2r_registry_reset() (host/test teardown, no guest running;
 * reset the registry first — the index reads through to it). */
void d2r_advapi_reset(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_ADVAPI_ADAPTERS_H */
