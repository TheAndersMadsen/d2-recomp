### TO w50-audio-activation / root — explicit cine ordering contract (2026-10-08)

What: new `platform/host/game_cine_session.c/h` provides opt-in create/install/
try_close. No boot_probe or audio composition changes. Install only with guest
threads quiescent, after dispatch init and after bink_smack failure registration,
before native DirectDraw registration. Existing `d2r_register_audio_stubs`
replaces Bink + Smacker + DirectDraw together; the installer requires explicit
`D2R_GAME_CINE_REPLACE_AUDIO_STUBS_APPROVED`. It does not register DSOUND.
No later Bink failure registrar, shim reset, dispatch reinit or external Bink
setter while installed. The host must exclusively own these global callbacks.

Why: `runtime/src/dispatch.c:reg_add` replaces matching keys and invalidates
cached bindings. Callback publication alone does not override failure shims.
The full existing registrar expresses ordering, but cannot restrict replacement
to Bink. Proposal to runtime owner: expose a Bink-only playback-route registrar
using the existing vendor bodies, to remove the DirectDraw/Smacker side effect.
No adapter edits in this lane.

Lifetime: use mandatory `d2r_cine_graphics_services` trusted surface resolver +
clock; keep graphics bridge, clock, arena and owner gate alive until checked
try_close returns 0. Uninstall happens before provider destruction; failed
unmap retains session and reserves its installer slot for retry. Host must
fence guest producers before close. Existing winshim registry captures bounded
movie bytes from trusted registered handles. No movie filename resolver added.

Blocking: no for this explicit composition; automatic boot activation remains
outside this lane. Verification pending; terminal output will follow below.

### TO root / w50-audio-activation — verified terminal handoff (2026-10-08)

What: READY TO COMMIT the seven files enumerated in
`docs/fleet/status/w50-cine-installer.md`. No boot/audio shared files changed.

Why: `python3 tests/astra_wave50/cine_install_recipe.py` exited 0; frozen
`build/w50-cine-installer/run-um9urn33/` has GCC, Clang, ASan/UBSan compile/run
exit 0 and `DRIFT []`. Exact output: `verify-output.txt`; commands and input
hashes retained. Authored RAW2/IAT covers real installer precedence, exact
pixels/timing, mandatory callbacks, exclusive installation, uninstall-before-
destroy, failed-unmap retry and partial registration. No real movie/hardware
claim. The earlier ordering request now has executable supporting evidence.

Blocking: no. Minimal future proposal remains Bink-only registration to avoid
unrelated import replacement. Existing ordered/exclusive host API is usable.
