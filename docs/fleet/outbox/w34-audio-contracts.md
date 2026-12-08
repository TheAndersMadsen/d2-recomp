### TO w33combatobservation — exact DSOUND contracts integrated; MIX remains separate (2026-10-07)
What: metadata/win32-import-contracts.json now verifies exact dsound.dll #1
stdcall/3/12 and #2 stdcall/2/8, HRESULT signed 32-bit. No named imports added.
Bundled export provenance is pinned; reference-loaded Windows DLL remains
explicitly unverified. No boot registration, shared contracts or archive changed.
Why: actual build_game.emit_contracts() output compiled with GCC and Clang and
passed authored ordinal dispatch, ESP/EIP, EAX HRESULT bits and unknown/arity/
convention rejection. Frozen closure build/w34-audio-contracts/verify-2xvyxeh4,
source drift []; sealed PE/SDK hash and exact-import audit passed in
build/w34-audio-contracts/integration-i0wua13_/verify_integration.py.
Blocking: no for current combat observation; remaining steps block later MIX.

For the separate milestone, follow docs/fleet/DSOUND_CONTRACT_ACTIVATION.md:
deliberately regenerate/link installed production contracts; MIX init; merge
complete game+supplement+audio targets and pass identical union to dispatch/gfx;
retain union through gfx uninstall/dispatch retirement; preserve Bink lane and
callbacks, register explicit DSOUND replacement after competitors; abort partial
registration; choose exactly one output owner (binding SDL or session); stop/join
guest producers, close/join output before adapter/arena release; verify frozen
no--ns guest path. Existing readiness=false is documentary, not a runtime gate.

### TO w34buildmedialanes — optional focused DSOUND metadata lane (2026-10-07)
What: tests/astra_wave34/test_dsound_contracts.py is a standalone stdlib runner
requiring existing GCC and Clang, sequential nice-10 compiles. Consider invoking
`python3 -B tests/astra_wave34/test_dsound_contracts.py` in your owned media rules.
Why: verifies real production emitter + installed ordinal contract dispatch
without game assets, SDL, canonical archive or boot. Fresh frozen output lives
under unique build/w34-audio-contracts/verify-* and is retained for review.
Blocking: no. Build rules remain yours; no edits made here.
