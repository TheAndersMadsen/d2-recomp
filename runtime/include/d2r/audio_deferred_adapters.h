/* d2r/audio_deferred_adapters.h — default-boot binding for the deferred
 * DSOUND/ijl11 ordinals (audio_stub_adapters.c g_deferred). The bodies
 * already exist (the audio_stub DirectSoundCreate/EnumerateA failure
 * stubs and the ijl11 honest-failure bodies); this lane binds them to
 * the verified 1.14b Game.exe ordinals so the boot preflight resolves
 * the whole IAT:
 *
 *   dsound.dll #1 -> DirectSoundCreate   (stdcall, 12 B, verified row)
 *   dsound.dll #2 -> DirectSoundEnumerateA (stdcall, 8 B, verified row)
 *   ijl11.dll  #2 -> ijlInit             (stdcall, 4 B, verified row)
 *   ijl11.dll  #3 -> ijlFree             (stdcall, 4 B, verified row)
 *   ijl11.dll  #5 -> ijlWrite            (stdcall, 8 B, verified row)
 *
 * Registration only — no new bodies. The catalogue rows are verified
 * (metadata/win32-import-contracts.json: dsound ordinal 1/2 and ijl11
 * ordinal 2/3/5), so the contract-gated dispatcher admits the bindings.
 * Ownership split (impl-seams wave 44): this lane binds the DSOUND
 * pair; the ijl11 trio is registered by its bodies' own TU
 * (runtime/src/ijl11_adapters.c, lane "ijl11", d2r_register_ijl11).
 */
#ifndef D2R_AUDIO_DEFERRED_ADAPTERS_H
#define D2R_AUDIO_DEFERRED_ADAPTERS_H

#ifdef __cplusplus
extern "C" {
#endif

/* Bind the five ordinals through the existing audio_stub/ijl11
 * registrars. Setup-time only (before guest execution). Returns 0, or
 * -1 if any registration failed. Safe to call once per process. */
int d2r_register_audio_deferred(void);

#ifdef __cplusplus
}
#endif
#endif /* D2R_AUDIO_DEFERRED_ADAPTERS_H */
