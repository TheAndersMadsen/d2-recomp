/* d2r/ijl11_ordinals.h — opt-in failure-stub registrar for the three
 * ijl11.dll imports Game.exe binds by ordinal (#2 ijlInit, #3 ijlFree,
 * #5 ijlWrite; ABI per docs/fleet/IJL11_ABI.md: __stdcall, callee-pop
 * 4/4/8, int32 IJLERR return, 0 = OK).
 *
 * HONEST FAILURE BODIES, not emulation. Nothing here decodes or encodes a
 * JPEG: ijlInit records an opaque host-side JPEG-core-state cookie for the
 * caller's guest JPEG_CORE_PROPERTIES pointer; ijlWrite always refuses with
 * the IJLERR "unsupported" code; ijlFree releases the cookie idempotently.
 * Decode/encode fidelity is the future libjpeg-turbo-equivalent lane's job
 * (ARCHITECTURE.md §3); until it lands these bodies answer "not supported
 * on this host" in IJLERR terms instead of returning OK for work that was
 * never done. No body writes guest memory, allocates guest arena or calls
 * back into guest code.
 *
 * Registration contract (mirror of d2r_register_audio_stub_dsound_ordinals,
 * audio_stub_adapters.h): d2r_register_audio_stub_ijl11_ordinals() calls
 * d2r_register_shim_ordinal() and must run during frozen process setup,
 * before any guest thread runs (dispatch.h, step 3). Game.exe imports
 * #2/#3/#5 by ordinal only — register by ordinal, never by name. Opt-in:
 * until the registrar runs, the dispatcher traps loudly ("no registered
 * shim") exactly as before. With the import catalogue installed the
 * dispatcher still gates every bind: unverified catalogue rows refuse until
 * the contracts lane graduates #2/#3/#5 to stdcall 4/4/8 (SIDECAR_LOADING.md
 * G5), and a registration whose arity disagrees with the contract traps at
 * bind time. Registry failure can leave only some ordinals registered.
 */
#ifndef D2R_IJL11_ORDINALS_H
#define D2R_IJL11_ORDINALS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* IJLERR values as EAX (the ABI return is a signed int; 0 = IJL_OK).
 * Evidence levels per docs/fleet/IJL11_ABI.md: 0 = OK is binary-verified
 * (FACT) and DOC-INFERENCE-named. The negative numbers are DOC-INFERENCE
 * from the public ijl.h 1.1 header; the numeric value of MEMORY_ERROR is
 * corroborated by the 1.14d image (0xfffffff8 is among the failure
 * constants its bodies return), while -4 is not observed in any of the
 * three bodies — it is the header's documented "unsupported" code, chosen
 * because no body-faithful alternative exists for a host without the
 * codec. Callers must compare against these macros, never against raw
 * int reads of EAX sign. */
#define D2R_IJL_OK                   0x00000000u
#define D2R_IJL_UNSUPPORTED_FUNCTION 0xFFFFFFFCu /* IJLERR (-4), DOC-INFERENCE */
#define D2R_IJL_MEMORY_ERROR         0xFFFFFFF8u /* IJLERR (-8), DOC-INFERENCE + binary-consistent */

/* Opt-in registrar: bind the three honest bodies to the given ijl11.dll
 * ordinals — ijlInit body (1 arg) on init_ord, ijlFree body (1 arg) on
 * free_ord, ijlWrite body (2 args) on write_ord, all D2R_CONV_STDCALL.
 * Returns 0, or -1 for zero/repeated ordinals or registry failure. The
 * verified 1.14d/1.14b mapping is d2r_register_audio_stub_ijl11_ordinals
 * (2, 3, 5); callers must pass exactly the ordinals the import catalogue
 * verified. Later calls replace earlier registrations (including cached
 * bindings). Not thread-safe against running guest threads. */
int d2r_register_audio_stub_ijl11_ordinals(uint32_t init_ord,
                                           uint32_t free_ord,
                                           uint32_t write_ord);

/* Default-boot lane registrar (runtime/src/ijl11_adapters.c, lane
 * "ijl11"): pins the verified 1.14b ordinals and binds the three
 * bodies — exactly d2r_register_audio_stub_ijl11_ordinals(2, 3, 5).
 * Setup-time only. Returns 0 or -1. */
int d2r_register_ijl11(void);

/* Diagnostics: how often the guest reached each body, split by outcome for
 * init (a refused range is a structurally impossible call; exhaustion is
 * the honest IJL_MEMORY_ERROR path), and how many cookies are live. All
 * counters are atomic; increments are the only concurrency the bodies
 * allow. Counts survive shim reset and dispatcher shutdown. */
uint64_t d2r_ijl11_stub_init_calls(void);
uint64_t d2r_ijl11_stub_init_refused(void);
uint64_t d2r_ijl11_stub_init_exhausted(void);
uint64_t d2r_ijl11_stub_write_calls(void);
uint64_t d2r_ijl11_stub_free_calls(void);
uint32_t d2r_ijl11_stub_live_cookies(void);

/* Zero the diagnostic state (counters and cookie table). Requires quiescent
 * guest threads, like every other registration/reset entry point. */
void d2r_ijl11_stub_reset(void);

/* Optional host JPEG writer hook for ijlWrite (#5). When unset (NULL),
 * ijlWrite keeps its default refusal contract (D2R_IJL_UNSUPPORTED_FUNCTION).
 * Returns 0 on success (mapped to D2R_IJL_OK), nonzero on failure. */
typedef int (*d2r_ijl11_write_fn)(void *user, const char *guest_path,
                                  const uint8_t *pixels, uint32_t width,
                                  uint32_t height, uint32_t stride_bytes,
                                  int is_bgr, int bottom_up, int quality);
void d2r_ijl11_set_writer(d2r_ijl11_write_fn fn, void *user);

#ifdef __cplusplus
}
#endif
#endif /* D2R_IJL11_ORDINALS_H */
