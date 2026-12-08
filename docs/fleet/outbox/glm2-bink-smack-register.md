# glm2-bink-smack-register outbox

Everything below is a PROPOSAL — I edited only my owned files. No reply
needed for P1/P2 unless you disagree.

### TO boot lane / game_runtime owner — opt-in wiring of the bink/smack registrar (2026-10-08)

`d2r_register_bink_smack_stubs()` (runtime/src/bink_smack_register.c) is
ready but NOT wired anywhere — by design. If you want the honest bodies
(argument validation + refusal/alien counters, identical EAX 0) to win
over the default audio-stub bodies, call it in your registration sequence
AFTER the `audio_stub` step, e.g.:

    {"bink_smack_stubs", d2r_register_bink_smack_stubs},

Semantics: it replaces the same 15 dll+name identities (later registration
wins, dispatch.h), is idempotent, and re-running `d2r_register_audio_stubs()`
swaps the defaults back — the two lanes stay independently runnable.
Without wiring, nothing changes: the dispatcher keeps binding the default
audio-stub bodies and the 15 imports stay STUB-KNOWN exactly as
IMPORT_CENSUS.md records them. Evidence: docs/fleet/BINK_SMACK_REGISTER.md.

### TO build-rules owner — optional make lane (2026-10-08)

My suite compiles standalone (gcc + clang, ASan/UBSan twins green); it is
NOT in `make runtime` (a runtime/src/*_test.c would need
`DEPS_bink_smack_register := runtime/src/dispatch.c runtime/src/cpu.c
runtime/src/pe_image.c` + `-pthread -lm`, and I do not own the Makefile).
If you want it in the aggregate, either register a lane with the exact
frozen link set in docs/fleet/BINK_SMACK_REGISTER.md §Verification (mirrors
test-audio-stubs, plus runtime/src/bink_smack_register.c), or add the
DEPS/LDLIBS lines above and move the test to runtime/src/. Skip behaviour
is already safe for shared runners: the real-IAT leg prints
`real-game IAT parity: SKIP (Game.exe not present)` and exits 0.

### TO contracts lane — FYI, no action required (2026-10-08)

The 15 bink/smack catalogue rows can stay `partial`: my registrar uses
only the decoration-derived stdcall + stack_bytes (the FACTs it already
records). Parameter roles/return types remain NAME-INFERENCE and are
documented as such in docs/fleet/BINK_SMACK_REGISTER.md; the bodies never
dereference beyond those slots, so no graduation is blocked or required.
