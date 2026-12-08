/* d2r/ordinal_bindings.h — census-exact ordinal-keyed import bindings for
 * the DLLs that the 1.14d Game.exe imports ENTIRELY BY ORDINAL.
 *
 * IMPORT_CENSUS.md (wave 44) found 29 ordinal imports across exactly three
 * DLLs, verified against priv/game/1.14d/Game.exe with tools/recomp/pe.py:
 * WS2_32.dll (24), DSOUND.dll (#1/#2) and ijl11.dll (#2/#3/#5). Name-keyed
 * registries cannot see those thunks: d2r_register_shim() rejects a NULL
 * name, and the ordinal arm is scattered across socket_stub_adapters.c
 * (WS2_32 rows) and the audio-stub deferred table (dsound/ijl11). This
 * module is the single map, and its table is enforced to cover exactly the
 * binary's ordinal surface (parity test, ORDINAL_BINDINGS.md).
 *
 * Per-DLL contract:
 *   * WS2_32.dll — identity rows only: {ordinal, canonical name, nargs}
 *     with fn == NULL. d2r_ordinal_binding_resolve() produces the handler
 *     from the offline socket-stub table, requiring an exact name↔ordinal↔
 *     arity agreement between the two tables (any drift fails loudly with
 *     -1). Registration stays owned by the socket lanes:
 *     d2r_register_socket_stubs() (offline) and d2r_register_winsock()
 *     (live) already bind every ordinal, and re-registering from here would
 *     silently REPLACE live bodies with offline stubs — so init() does not
 *     touch WS2_32.dll.
 *   * DSOUND.dll — catalogue-verified identities: #1 = DirectSoundCreate
 *     (stdcall/12), #2 = DirectSoundEnumerateA (stdcall/8) per
 *     metadata/win32-import-contracts.json. The bodies stay owned by the
 *     audio-stub lane; d2r_ordinal_bindings_register_dsound() mirrors the
 *     d2r_register_audio_stub_dsound_ordinals contract and delegates to it.
 *   * ijl11.dll — #2/#3/#5 have OBSERVED ordinals but an unverified ABI
 *     ("No name or stack cleanup is inferred", catalogue notes). Their rows
 *     carry direct failure bodies with proof D2R_ORDINAL_PROOF_PENDING:
 *     nothing registers them, so a guest reach still traps loudly instead
 *     of guessing a stack cleanup. They are in the table so coverage stays
 *     exactly the binary's and the future ijl11 lane has the map.
 *
 * Registration contract (d2r/dispatch.h §3): d2r_ordinal_bindings_init()
 * calls d2r_register_shim_ordinal() and must run during frozen process
 * setup, after d2r_dispatch_init() and the owning lanes' registrations,
 * before the first guest thread runs. It is idempotent (later registrations
 * replace earlier ones). Not thread-safe against running guest threads.
 */
#ifndef D2R_ORDINAL_BINDINGS_H
#define D2R_ORDINAL_BINDINGS_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Evidence tier of a row's calling convention / arity, mirroring the
 * d2r_socket_stub_adapter tiers. Only rows above PENDING may be bound. */
#define D2R_ORDINAL_PROOF_PENDING    0 /* ordinal observed, ABI unverified   */
#define D2R_ORDINAL_PROOF_CATALOGUE  1 /* metadata ABI row verified          */

/* Census-verified dsound.dll ordinals (1.14d Game.exe; catalogue evidence:
 * sealed callsites 0x005122ae / 0x00512703 + bundled-dsound export table). */
#define D2R_ORDINAL_DSOUND_CREATE    1u /* DirectSoundCreate    , stdcall/12 */
#define D2R_ORDINAL_DSOUND_ENUMERATE 2u /* DirectSoundEnumerateA, stdcall/8  */

/* One ordinal-only import identity. `dll` uses the import-table spelling
 * ("WS2_32.dll", "DSOUND.dll", "ijl11.dll"); lookups are case-insensitive
 * on the DLL like the dispatcher. `fn` != NULL marks a direct handler in
 * ordinal_bindings.c; `fn` == NULL with `name` != NULL resolves through the
 * owning lane's name-keyed table; `nargs` is stack dwords (0 = unknown). */
typedef struct d2r_ordinal_binding {
    const char *dll;
    uint16_t    ordinal;
    const char *name;      /* canonical API name; NULL = unknown identity  */
    d2r_shim_fn fn;        /* direct handler; NULL = identity-only row     */
    uint8_t     nargs;
    uint8_t     proof;     /* D2R_ORDINAL_PROOF_*                          */
} d2r_ordinal_binding;

/* Result of resolving an ordinal import to a bindable handler. */
typedef struct d2r_ordinal_resolve {
    d2r_shim_fn fn;        /* handler to register; NULL = nothing bindable */
    const char *name;      /* canonical name; NULL for unknown identities  */
    uint8_t     nargs;
    uint8_t     proof;
} d2r_ordinal_resolve;

/* The census table: every ordinal import of WS2_32.dll / DSOUND.dll /
 * ijl11.dll in 1.14d Game.exe, sorted by DLL then ordinal. *count receives
 * the row count. */
uint32_t d2r_ordinal_binding_count(void);
const d2r_ordinal_binding *d2r_ordinal_binding_at(uint32_t i);

/* Row for dll!#ordinal, or NULL when the binary does not import it (this
 * includes well-known ordinals the exe never imports, e.g. WS2_32 #7
 * getsockopt). NULL dll is never found. */
const d2r_ordinal_binding *d2r_ordinal_binding_find(const char *dll,
                                                    uint32_t ordinal);

/* Resolve dll!#ordinal to a handler. Returns 0 and fills *out (out may be
 * NULL to just check). Returns -1 — with *out zeroed — when the ordinal is
 * not imported by this binary, or when the row's identity disagrees with
 * the owning lane's table (a parity bug, reported loudly, never guessed
 * around). For DSOUND rows fn stays NULL: bind through
 * d2r_ordinal_bindings_register_dsound(). */
int d2r_ordinal_binding_resolve(const char *dll, uint32_t ordinal,
                                d2r_ordinal_resolve *out);

/* Register the DirectSoundCreate / DirectSoundEnumerateA failure bodies on
 * the given dsound.dll ordinals. Mirrors d2r_register_audio_stub_dsound_
 * ordinals (the single owner of those bodies): refuses zero or equal
 * ordinals with -1, otherwise registers both via d2r_register_shim_ordinal
 * and returns 0; a registry failure can leave only one ordinal registered.
 * With a contract catalogue installed, the dispatcher still refuses to bind
 * unless the catalogue says stdcall 12 / 8 for those ordinals. */
int d2r_ordinal_bindings_register_dsound(uint32_t create_ordinal,
                                         uint32_t enumerate_ordinal);

/* Bind what the census found and the ABI verifies, in one call for the
 * boot lane: dsound.dll #1/#2 (the D2R_ORDINAL_DSOUND_* constants, checked
 * against this table before use). WS2_32.dll is deliberately not touched
 * (the socket lanes own it; see the header comment) and ijl11.dll stays
 * unregistered (ABI unverified). Returns 0, or -1 when the table drifted
 * from the documented mapping or a registration failed. Idempotent. */
int d2r_ordinal_bindings_init(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_ORDINAL_BINDINGS_H */
