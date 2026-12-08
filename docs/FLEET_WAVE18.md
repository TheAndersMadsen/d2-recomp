# Fleet wave 18

w18-decoder-mismatch completed: DC6 oracle flip limitation confirmed. Successor w18-dc6-classification (Flash) owns tools/xcheck/abyss_xcheck.c and tests/xcheck/ for explicit unsupported classification and authored regressions. Native decoders stay unchanged.

w17-map-write completed during launch. Successor w18-map-selection (Astra) owns its DRLG harness/runner/test/doc paths and traces blank.dt1 selection/earlier activation behind the remaining 25 collision differences. Boot/canonical builds remain exclusively w17-world.

w17-file-preflight completed during launch. Follow-up w18-file-fixture (Flash) owns tests/claude_wave4/kernel32_files_test.c and docs/reversing/adapters/KERNEL32_FILES.md to integrate corrected invalid-buffer expectations; w18-build should read its outbox and register tests/astra_wave17/file_access_test.c. Runtime adapter remains unchanged by this follow-up.

Six existing wave16/17 tasks retain ownership. w17-world alone owns boot and canonical game builds. Root integrates/commits. All tasks own their own status/outbox and build directories. No recursive delegation, installations, schedules or git writes. One nice10 compiler per agent, frozen dependencies and unique outputs. Supersedes terminal owners only.

## w18-apple-startup (astra)

Owned: platform/apple/apple_session.c, platform/apple/apple_session.h, platform/apple/app_main.c, platform/apple/checks/app_entry_test.c, platform/apple/checks/session_test.c

Mission: Read w13-app-session and w15-app-audio results and Apple launch gate. Implement one concrete missing startup/lifecycle prerequisite for eventual real PE startup, with authored contract tests. Keep launch gate closed until actual prerequisites satisfied; do not fake boot success. Audio and arena dependencies read-only. No device availability assumptions.

## w18-seh (astra)

Owned: runtime/src/seh.c, runtime/include/d2r/seh.h, runtime/src/seh_test.c

Mission: Read w13-seh and w16-seh-review including outstanding context ownership concerns. Implement a demonstrated missing validation or helper lifecycle semantic required for safe guest exception handling; preserve explicit unsupported full guest resume. Focus concrete regression plus fix, no global CPU/lifter edits or success stubs.

## w18-decoder-mismatch (astra)

Owned: tools/xcheck/ (only if necessary), tests/xcheck/ (only if necessary), runtime/src/dcc.c, runtime/src/dcc_test.c

Mission: Investigate the single genuine rc2 decoder mismatch in retained build/abyss-harvest/real-final history; read w15-xcheck-sample results. Bounded one-member differential analysis, determine if native DCC bug or oracle limitation; repair only owned decoder if proved, with synthetic regression. If mismatch belongs another decoder, produce exact proposal instead of editing unowned source. No broad corpus sweep or downloads.

## w18-fp80-lifter (astra)

Owned: tools/recomp/pcodelift.py, tools/recomp/test_pcodelift_fp80.py, docs/reversing/LIFTER.md

Mission: Read w13-fp80-lifter and w16-crt-routing reports fully. Advance one remaining exact fp80 instruction lowering gap with authored semantic tests if supported by existing runtime. Preserve CRT opt-in routing and root emit_main_tu NameError fix (undefined liftd removed). Do not enable defaults, alter CRT route tests/runtime or claim full determinism. If no safe bounded gap, report exact blocker with evidence.

## w18-build (flash)

Owned: Makefile, tools/check_all.sh, platform/host/host.mk, docs/BUILD.md, docs/fleet/FLEET_STATUS.md

Mission: Take over terminal w15-build. Root fixed pcodelift emit_main_tu NameError and both compiler focused suites pass. Locate existing private CMake (build/apple-shell/tools-venv/bin/cmake), configure PATH for fresh frozen aggregate verification without installations. Read active w16-test-registration outbox for exact requested registrations, implement clear missing registrations only. One fresh aggregate with frozen inputs and hashes, nice10 single compiler at time; report real failures/drift. No canonical game builds.

## w18-wave-fixtures (flash)

Owned: tests/astra_wave18/wav_verify.py, docs/fleet/WAV_VERIFICATION.md

Mission: Package and run isolated GCC/Clang normal/sanitized existing wavfile test suite with unique outputs, dependency hash manifest and exact result. No runtime source edits. Inspect existing test's output path use; only own runner can isolate cwd. Avoid claiming actual game audio.

## w18-dc6-fixtures (flash)

Owned: tests/astra_wave18/dc6_verify.py, docs/fleet/DC6_VERIFICATION.md

Mission: Package and run isolated existing DC6 focused tests GCC/Clang normal/sanitized using frozen source snapshot and unique outputs. Record precise coverage and retained authored fixtures; no binary asset publishing, no decoder source edits or broad corpus.

## w18-storm-check (flash)

Owned: tests/astra_wave18/storm_verify.py, docs/fleet/STORM_INTEGRATION_VERIFICATION.md

Mission: Independently verify terminal w16-storm scratch overlap repair using its exact retained bounded archive member comparison. Read report and source, freeze dependencies and rerun relevant focused tests; record exact hashes and no fake full archive coverage. Do not modify storm harness, run_storm or canonical library.

## w18-network-check (flash)

Owned: tests/astra_wave18/network_memory_verify.py, docs/fleet/NETWORK_MEMORY_VERIFICATION.md

Mission: Independently rerun terminal w16-network-memory protected-buffer/non-consuming-receive regressions and normal loopback under GCC/Clang/sanitizers in private outputs. Read full prior findings including missing pre-fix dynamic proof. Scope localhost authored tests only, no actual game Host/Join claims. No Winsock runtime edits.

## w18-cine-check (flash)

Owned: tests/astra_wave18/cine_verify.py, docs/fleet/CINE_INTEGRATION_VERIFICATION.md

Mission: Verify terminal w12-cine lifecycle changes with bounded authored tests and existing private sample if available. Freeze dependencies, both compilers warning clean, use private outputs; record actual sample frames/audio checks separately from game playback (not wired). No FFmpeg installation, no cine runtime changes.
