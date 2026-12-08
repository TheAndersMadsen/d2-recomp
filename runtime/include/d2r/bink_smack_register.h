/* d2r/bink_smack_register.h — opt-in honest failure-stub registrar for the
 * fifteen binkw32.dll / smackw32.dll imports that Game.exe 1.14d binds BY
 * NAME (9 Bink + 6 Smacker, SIDECAR_ABI.md must-implement subset).
 *
 * HONEST FAILURE BODIES, not emulation. Nothing here decodes a frame,
 * blits a pixel, creates a surface or a sound object, or calls back into
 * guest code. Every body returns the code the guest already gets from the
 * default audio-stub table — EAX = 0, which is the documented diagnostic 0:
 * the "no handle / no surface / nothing done" answer — plus argument
 * validation and per-row diagnostics the default bodies do not have:
 *   - OPEN rows validate the caller's name/GUID pointer (NULL or an
 *     unmapped range is counted as a refusal; it can never open);
 *   - OBJECT rows count "alien" nonzero handles — this registrar never
 *     issues one, so a nonzero handle cannot have come from here;
 *   - COPY rows validate the destination pointer and never write guest
 *     memory (no blit happens, and a "successful" copy that produced no
 *     pixels is not claimed).
 * All semantic labels are NAME-INFERENCE from public Bink/Smacker API
 * naming (docs/fleet/SIDECAR_ABI.md honesty classes); the stdcall byte
 * counts come from the exact decorated import names (FACT). The
 * FFmpeg-API-equivalent lane (ARCHITECTURE.md §3) replaces these bodies.
 *
 * Relationship to d2r_register_audio_stubs (audio_stub_adapters.h): both
 * register the same fifteen dll+name identities. Registration is a
 * replacement, not an error — the later registrar wins, including cached
 * bindings (dispatch.h). Opting in swaps the default bodies for these;
 * re-running d2r_register_audio_stubs() swaps back. Neither call resets
 * the other's counters, and d2r_shim_reset() unregisters both.
 *
 * Registration contract (mirror of d2r_register_audio_stub_ijl11_ordinals,
 * ijl11_ordinals.h): d2r_register_bink_smack_stubs() calls
 * d2r_register_shim() and must run during frozen process setup, before any
 * guest thread runs (dispatch.h, step 3). Idempotent. With the import
 * catalogue installed the dispatcher still gates every bind: the fifteen
 * catalogue rows are "partial" stdcall/@N, so a registration whose arity
 * disagrees with its own decoration is refused here, and a contract
 * disagreement traps at bind time. Registry failure can leave only some
 * names registered.
 */
#ifndef D2R_BINK_SMACK_REGISTER_H
#define D2R_BINK_SMACK_REGISTER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What each stub row does with its arguments (honesty class, NAME-INFERENCE
 * except the byte counts). The EAX contract is identical for every kind:
 * always 0 — the documented diagnostic "nothing happened" value. */
typedef enum d2r_bink_smack_kind {
    D2R_BSMACK_OPEN = 0,  /* returns 0/NULL handle; name/GUID ptr validated */
    D2R_BSMACK_OBJECT,    /* handle-arg call; no-op; alien handles counted  */
    D2R_BSMACK_COPY,      /* dst ptr validated; never writes guest memory   */
    D2R_BSMACK_SET        /* config plug; args inspected, never dereferenced */
} d2r_bink_smack_kind;

/* One registered import: the exact decorated name Game.exe imports. */
typedef struct d2r_bink_smack_stub_info {
    const char          *dll;         /* "binkw32.dll" / "smackw32.dll"    */
    const char          *name;        /* exact import name, "_BinkOpen@8"  */
    uint32_t             stack_bytes; /* callee-pop bytes (== @N, 4*nargs) */
    d2r_bink_smack_kind  kind;
    const char          *contract;    /* one-line documented behaviour     */
} d2r_bink_smack_stub_info;

/* Register the fifteen honest bodies by name (stdcall, nargs = @N / 4).
 * Returns 0, or -1 if any registration failed (the rest are still
 * attempted) or a table self-check fails (a name whose @N decoration does
 * not equal 4*nargs — refuse loudly, never guess a stack cleanup).
 * Replaces same-name registrations (e.g. the default audio-stub bodies).
 * Not thread-safe against running guest threads. */
int d2r_register_bink_smack_stubs(void);

/* Table introspection: exactly the fifteen imported names, each once.
 * d2r_bink_smack_stub_at(i) returns NULL for i >= 15. */
uint32_t d2r_bink_smack_stub_count(void);
const d2r_bink_smack_stub_info *d2r_bink_smack_stub_at(uint32_t i);

/* Diagnostics: how often the guest reached each body (index into
 * d2r_bink_smack_stub_at), how many calls were refused because a required
 * pointer argument was NULL/unmapped (OPEN/COPY), and how many carried a
 * nonzero handle this registrar can never have issued (OBJECT/COPY).
 * All counters are atomic; increments are the only concurrency the bodies
 * allow. Counts survive shim reset and dispatcher shutdown. */
uint64_t d2r_bink_smack_stub_calls(uint32_t i);
uint64_t d2r_bink_smack_stub_refusals(void);
uint64_t d2r_bink_smack_stub_alien_handles(void);

/* Zero the diagnostic state (per-row calls, refusals, alien handles).
 * Requires quiescent guest threads, like every registration/reset entry
 * point. Registration is not touched. */
void d2r_bink_smack_stub_reset(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_BINK_SMACK_REGISTER_H */
