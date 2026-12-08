# Fleet wave 19

w17-world completed with D2.LNG fixed. Successor w19-world-target (Astra) now exclusively owns boot/canonical build, probe/runner and bounded indirect-target recovery; next executed transfer 00464d65 to00464d6c. w18-map-selection completed; successor w19-map-phase (Astra) owns its DRLG harness/runner/tests/doc to compare collision sampling phases. w19-session-verification failed provider rate limit; root ran a fresh 174-input snapshot with GCC/Clang/sanitizer session/audio checks all passing, no live drift, evidence build/root-session-yqz7e12u/.

Retain all active wave17/18 ownership. Supersede only terminal w18 Apple/fp80 owners. w17-world exclusively owns boot/canonical builds; w18-build owns aggregate. Root integrates. All agents own own status/outbox and build paths. No gitwrites, subagents, installations or schedules; one nice10 compiler and frozen unique outputs.

## w19-apple-completion (astra)

Owned: platform/apple/app_main.c, platform/apple/apple_session.c, platform/apple/apple_session.h, platform/apple/checks/app_entry_test.c, platform/apple/checks/session_test.c

Task: Implement main-thread detection/reaping of naturally completed session workers and expose run result before eventual guest launch. Read full w18-apple-startup status/outbox and w15-app-audio context. Prior checkpoint fix enforces active run-callback TLS ownership; preserve it and all audio/lifecycle invariants. app_main currently only reaps completion at quit. Provide authored app/session regression for natural completion, single join, error result and shutdown. Keep real launch gate closed; do not wire unsupported guest startup or claim device run.

## w19-fisttp-decoded (astra)

Owned: tools/recomp/pcodelift.py, tools/recomp/test_pcodelift_fp80.py, docs/reversing/LIFTER.md

Task: Validate newly completed w18-fp80-lifter FISTTP lowering against a real decoded instruction template (existing private exports or locally authored instruction bytes via installed decoder). Read entire predecessor status/outbox. Prior authored160newcases/223boundaries,419exact allpass bothcompilers; default411+8knowngaps; actual decoder layouts unverified. Preserve CRT opt-in routes and root standalone main fix. Fix demonstrated bounded template mismatch only, retaining exact byte/width/source gates, guarded stores/TOP/C1 semantics. No installs, no runtime modifications, no canonical builds. If Ghidra needed load ghidra-analysis skill. Private game-derived code only build/, authored fixtures may tracked.

## w19-async-preflight (astra)

Owned: runtime/src/winshim.c, runtime/include/d2r/winshim.h, runtime/src/winshim_test.c, tests/astra_wave19/async_preflight_test.c

Task: Implement one demonstrated asynchronous file-buffer permission preflight gap from w17-file-preflight outbox and w12-adapters report. Read predecessor obligations in full. Sync adapter fixed protected output using d2r_mem_can_access, but async writable preflight remains unresolved. Trace actual shim async read path; reproduce protected buffer causing consumption/trap if present, then reject before accepting/consuming IO with tested event/completion ownership. Do not invent regression or claim full async lifetime parity. Keep port-token generations, concurrency and quiescent reset explicitly scoped. Don't edit kernel32_files_adapters or address_space. Read-only owned live inputs while other agents freeze; no canonical build.

## w19-seh-doc (flash)

Owned: docs/reversing/SEH.md

Task: Apply precise w18-seh outbox documentation followup after reading header/tests: successful callback descriptor edits STATE_CHANGED before reuse, edits not rolledback, callbackfailurepriority, transient restored edits not detected, caller lifetime/mapping/serialization obligations, unorderedrecords allowed. Preserve outstanding production savedcontext ownership/live activation/CPUFSstack transfer limitations. Verify doc links/references and consistency; no runtime source changes or full resume claims.

## w19-crt-regression (flash)

Owned: tests/astra_wave19/crt_verify.py, docs/fleet/CRT_POST_LIFTER_VERIFICATION.md

Task: Verify existing w16 CRT route regression remains intact after w18 FISTTP emitter additions. Read w16-crt-routing/w18-fp80-lifter reports. Freeze exact dependencies first (w19-fisttp-decoded may write emitter); run focused test_pcodelift_crt.py using separate GCC/Clang outputs, existing routing direct/indirect/tail/fallback contracts. Package reproducible unique runner and evidence hashes. No lifter/runtime source changes, broad tests, default enablement or game execution claims.

## w19-session-verification (flash)

Owned: tests/astra_wave19/session_verify.py, docs/fleet/SESSION_CHECKPOINT_VERIFICATION.md

Task: Independently verify published w18-apple-startup owner-only checkpoint fix against current frozen PE dependency closure. Read predecessor exact report/verify.sh; its earlier snapshots had PE dependency drift, so freeze current inputs and run targeted session/audio tests GCC/Clang/Clangsan private output. Snapshot before w19-apple-completion changes if possible; clearly report hashes and drift, don't race sharedoutputs. No Apple source/buildrule edits. No device/fulllaunch claims. This is narrow integration check, aggregate remains w18-build.
