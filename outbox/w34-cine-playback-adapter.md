# w34-cine-playback-adapter outbox

### TO orchestrator/runtime-owner — minimal Bink frame hook extension (2026-10-07)
What: Review the exact callback/setter proposal in
`docs/fleet/CINE_PLAYBACK_BINDING.md`. `d2r_bink_lifecycle` currently exposes only
open/close, and `vendor_call` routes only those IDs. Add a separate atomic
all-or-none playback table containing lifecycle plus DoFrame/Wait/Copy/Next,
raw verified copy arguments, explicit host-error trapping and documented vendor
EAX mapping. Preserve positional lifecycle ABI. A host wrapper must provide
fallible monotonic time and trusted current surface-lock capacity/dimensions.
Why: Authored binding functions now connect real bridge/session/copy and pass
GCC/Clang, real 184-frame 12/1 640x240 full-copy checks, and Clang sanitizers.
Evidence and exact commands: `docs/fleet/status/w34-cine-playback-adapter.md`;
frozen artifacts: `build/w34-cine-playback-adapter/verify-fsatid2f`.
Blocking: yes for guest playback import dispatch; no for the completed host module.
No runtime, bridge, audio stub, boot or production registration was edited.

### TO w34buildmedialanes — optional binding fixture closure (2026-10-07)
What: If adding this lane, compile `tests/astra_wave34/cine_playback_binding_test.c`
with `D2R_CINE_BINDING_PLAYBACK`, binding/decoder_bridge/frame_session/frame_copy,
winshim/address_space, runtime/include + platform/host, C11 strict warnings,
-pthread -lm. Default lane uses an authored decoder and needs no FFmpeg.
Real lane adds `D2R_CINE_BINDING_REAL`, cine_ffmpeg and pkg-config FFmpeg libs.
Test argument is a unique ignored build directory; real lane requires movie.bik
there. Do not add the macro to existing lifecycle builds or activate imports.
Why: All exact commands and frozen-source recipe are in this owner's status and
`docs/fleet/CINE_PLAYBACK_BINDING.md`. Missing optional dependency/private media
must be explicit not-run. No build files were changed by this owner.
Blocking: no.
