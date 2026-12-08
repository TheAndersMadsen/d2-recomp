/* d2r/audio_stub_adapters.h — deterministic "unavailable" import adapters for
 * the DirectDraw / DirectSound / Bink / Smacker imports of the 1.14b Game.exe.
 *
 * These are FAILURE stubs for `-w -ns` bring-up, not emulation. Nothing here
 * creates a COM object, decodes a video, plays audio or invokes a guest
 * callback. DirectDraw/DirectSound bodies return failure HRESULTs. Create
 * bodies clear writable, mapped output slots; invalid slots are untouched,
 * and mapped read-only slots raise an arena trap on the attempted store.
 * By default vendor codec bodies return 0 without accessing guest memory. That means
 * no handle for BinkOpen/SmackOpen; other returns need not denote failure.
 * The explicit Bink lifecycle hook below is isolated host harness opt-in.
 * Full contracts, per-import return values and the gating rules are in
 * docs/reversing/adapters/AUDIO_STUBS.md.
 *
 * Registration contract: d2r_register_audio_stubs() calls d2r_register_shim()
 * and therefore must run during frozen process setup, before any guest thread
 * runs (dispatch.h, step 3). Stack bytes come from the import catalogue
 * (metadata/win32-import-contracts.json); the shim's `nargs` is bytes / 4.
 *
 * Coverage is exactly the registered table (d2r_audio_stub_info_at), NOT the
 * declarations in this header and NOT the existence of function bodies:
 *   - ddraw.dll  DirectDrawCreate, DirectDrawEnumerateA  (verified, stdcall)
 *   - binkw32.dll 9 imports, smackw32.dll 6 imports      (partial: stdcall
 *     bytes taken from the exact "_Name@N" decoration only)
 * Imports whose ABI the catalogue does not verify are deliberately left
 * unregistered (d2r_audio_stub_deferred_at): dsound.dll #1/#2 and ijl11.dll
 * #2/#3/#5. The dispatcher then traps loudly by name instead of guessing.
 */
#ifndef D2R_AUDIO_STUB_ADAPTERS_H
#define D2R_AUDIO_STUB_ADAPTERS_H

#include <stddef.h>
#include <stdint.h>
#include "d2r/address_space.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Optional isolated lifecycle harness only; never enable gameplay while frame,
 * copy, wait and sound imports remain stubs. Install/remove with all guest
 * threads quiescent. Callbacks/context must outlive installation; callbacks
 * are serialized by the embedding host. NULL disables. No automatic reset.
 * Host must reset binding and uninstall before destroying its context. */
typedef struct d2r_bink_lifecycle {
    void *context;
    uint32_t (*open)(void *, d2r_memory *, uint32_t file, uint32_t flags);
    void (*close)(void *, d2r_memory *, uint32_t object);
} d2r_bink_lifecycle;
int d2r_audio_set_bink_lifecycle(const d2r_bink_lifecycle *lifecycle);

/* Isolated exact-1.14b frame routing; never installed automatically. This
 * table is copied only if version and ALL six callbacks are valid. Rejection
 * leaves the previous installation intact. NULL removes lifecycle and frames.
 * Successful legacy lifecycle installation (including NULL) removes frames.
 * Setup/replacement/removal require externally serialized, quiescent guest
 * threads. This is an all-or-none installation, not a concurrent atomic API.
 * Setters never register imports, close objects, reset bindings or free context.
 * Reset/close owned sessions and uninstall before destroying provider context.
 *
 * All callbacks use lifecycle.context and must return normally without reentry.
 * do_frame/wait providers MUST use an injected fallible monotonic nanosecond
 * clock; clock failure or reversal is an error, never ready. Copy MUST resolve
 * destination/pitch against a live trusted host surface lock, retaining that
 * lock through copy, with allocation capacity and visible dimensions supplied
 * by its owner. movie_height is only a guest ABI argument, NEVER capacity.
 * Missing clock/lock facts must return -1 without decoding/writing pixels.
 *
 * Host statuses: do_frame/copy: 0 success, -1 error; wait: 0 ready, 1 early,
 * -1 error; next: 0 advanced, 1 held END, -1 error. Any other status also traps.
 * Guest EAX: DoFrame=0, Wait=0/1, Copy=1, Next=incoming EAX. Host failure
 * calls d2r_trap with an import-specific diagnostic and aborts if it returns;
 * no host error enum is exposed as vendor EAX or guest continuation.
 * See metadata/abi/cine_frames_verified.json for bounded ABI evidence.
 * Sound, presentation, vendor wrap and timing parity remain unsupported. */
#define D2R_BINK_PLAYBACK_VERSION 1u
typedef struct d2r_bink_playback {
    uint32_t version;
    d2r_bink_lifecycle lifecycle;
    int (*do_frame)(void *, d2r_memory *, uint32_t object);
    int (*wait)(void *, d2r_memory *, uint32_t object);
    int (*copy)(void *, d2r_memory *, uint32_t object,
                uint32_t destination, int32_t pitch, uint32_t movie_height,
                uint32_t x, uint32_t y, uint32_t flags);
    int (*next)(void *, d2r_memory *, uint32_t object);
} d2r_bink_playback;
int d2r_audio_set_bink_playback(const d2r_bink_playback *playback);


/* HRESULTs returned by the stubs (values from the Windows SDK headers:
 * MAKE_HRESULT(1, facility, code); _FACDD = 0x876, _FACDS = 0x878). */
#define D2R_AUDIO_E_INVALIDARG              0x80070057u
#define D2R_AUDIO_CLASS_E_NOAGGREGATION     0x80040110u
#define D2R_AUDIO_DDERR_NODIRECTDRAWSUPPORT 0x887600DEu /* 876:222 */
#define D2R_AUDIO_DDERR_INVALIDDIRECTDRAWGUID 0x88760231u /* 876:561 */
#define D2R_AUDIO_DSERR_NODRIVER            0x88780078u /* 878:120 */
#define D2R_AUDIO_DSERR_NOAGGREGATION       D2R_AUDIO_CLASS_E_NOAGGREGATION

typedef enum d2r_audio_stub_scope {
    D2R_AUDIO_SCOPE_DDRAW = 0,   /* HRESULT failure; writable Create slot cleared */
    D2R_AUDIO_SCOPE_DSOUND,      /* HRESULT failure; writable Create slot cleared */
    D2R_AUDIO_SCOPE_BINK,        /* default unavailable; optional lifecycle */
    D2R_AUDIO_SCOPE_SMACK,       /* UNIMPLEMENTED: always EAX = 0           */
    D2R_AUDIO_SCOPE_JPEG         /* UNIMPLEMENTED: deferred, never registered */
} d2r_audio_stub_scope;

/* One registered import. `stack_bytes` = nargs * 4 as registered. */
typedef struct d2r_audio_stub_info {
    const char          *dll;          /* as registered, e.g. "ddraw.dll"   */
    const char          *name;         /* exact import name, "_BinkOpen@8"  */
    uint32_t             stack_bytes;  /* callee-pop bytes (stdcall)        */
    d2r_audio_stub_scope scope;
    const char          *contract;     /* one-line documented behaviour     */
} d2r_audio_stub_info;

/* An import intentionally NOT registered, and why. */
typedef struct d2r_audio_stub_deferred {
    const char          *dll;
    uint32_t             ordinal;
    d2r_audio_stub_scope scope;
    const char          *reason;
} d2r_audio_stub_deferred;

/* Register every stub in the table with d2r_register_shim (stdcall, nargs =
 * stack_bytes / 4, exact decorated names for Bink/Smacker). Returns 0, or -1
 * if any registration failed (the rest are still attempted). Idempotent: a
 * repeat call replaces the earlier registrations. Not thread-safe against
 * running guest threads (see header comment). */
int d2r_register_audio_stubs(void);

/* Register only the nine Bink rows from the same table, using the existing
 * callback-aware bodies and stdcall contracts. Leaves DirectDraw, Smacker,
 * DirectSound and all other routes unchanged. Does not publish/reset callbacks.
 * Without callbacks the Bink bodies retain their default zero behavior.
 * Same quiescent setup, replacement and partial-failure rules as the full
 * registrar: attempt every Bink row, return -1 if any fails, no rollback. */
int d2r_register_bink_playback_stubs(void);

/* Opt-in, catalogue-gated: bind the DirectSoundCreate / DirectSoundEnumerateA
 * failure bodies to the given DSOUND ordinals. Call this ONLY after the import
 * catalogue verifies those ordinals (dsound.dll #1/#2 are `unverified` in the
 * 1.14b catalogue, so d2r_register_audio_stubs() does not do it). With the
 * catalogue installed the dispatcher still traps if convention and stack
 * bytes are not stdcall 12 / 8. The emitted table does not encode catalogue
 * status; caller verification is required. Without a catalogue the caller's
 * word stands. Returns 0 or -1 (equal/zero ordinals or registry failure).
 * Registry failure can leave only one ordinal registered. */
int d2r_register_audio_stub_dsound_ordinals(uint32_t create_ordinal,
                                            uint32_t enumerate_ordinal);

/* Table introspection (what d2r_register_audio_stubs registers / refuses). */
uint32_t d2r_audio_stub_count(void);
const d2r_audio_stub_info *d2r_audio_stub_info_at(uint32_t i);
uint32_t d2r_audio_stub_deferred_count(void);
const d2r_audio_stub_deferred *d2r_audio_stub_deferred_at(uint32_t i);

/* Diagnostics: how often the guest reached each stub (index into
 * d2r_audio_stub_info_at), the two opt-in DSOUND bodies (by body name), and
 * the grand total. Counts record calls, including successful optional Bink
 * lifecycle calls and setup calls that require no opened video. Individual
 * counters are atomic; the total is not an atomic snapshot. Counts survive
 * shim reset and dispatcher shutdown. Explicit reset requires quiescent
 * guest threads, including when starting a fresh diagnostic session. */
uint64_t d2r_audio_stub_call_count(uint32_t i);
uint64_t d2r_audio_stub_dsound_create_calls(void);
uint64_t d2r_audio_stub_dsound_enumerate_calls(void);
uint64_t d2r_audio_stub_total_calls(void);
void d2r_audio_stub_reset_counts(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_AUDIO_STUB_ADAPTERS_H */
