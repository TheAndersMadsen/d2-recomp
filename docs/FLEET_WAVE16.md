# Fleet wave 16

Preserve all running wave15 ownership, except failed world/save-db/storm tasks are reassigned below. w12-cine remains active. w16-world alone owns canonical build/game and actual boot. w15-build owns build/CI rules. Each task owns its own status/outbox and ignored build directory. Root integrates and commits. No subagents, installs, schedules or git writes. One compiler per agent with nice10 and frozen inputs.

## w16-world (astra)

Owns: Wave11 boot-lead ownership plus runtime/src/misc_adapters.c and corresponding header, runtime/src/pe_image.c, runtime/include/d2r/pe_image.h and their tests

Task: Implement real LoadLibraryExA datafile/resource loading for D2.LNG, then freeze dependencies and rerun single-player-create to next concrete world-entry blocker. Own sole canonical boot. Read w12-boot complete evidence and failed wave14 loader brief (provider capacity, no edits). File exists; flags2 returns0/error126; initial save checksum valid. No fake success, no loader bypass. Preserve canonical library unless relift genuinely needed. Deliver screenshots and exact blocker after tested loader. Previous attempt failed provider capacity without deliverable; retry once under this renewed user request.

## w16-save-db (astra)

Owns: runtime/src/d2s_itemdb.c,d2s_itemdb_test.c; runtime/include/d2r/d2s_itemdb.h; docs/reversing/D2S_ITEMDB.md

Task: Implement txt-backed save item schema using existing Armor/Weapons/Misc/ItemTypes and ItemStatCost parsing inputs and d2s API. Read existing save doc; 113synthetic checks pass but strict real items need db. New standalone module, no d2s/core edits. Test authored fixtures, optional existing private text; no user save changes. Previous attempt failed provider capacity without deliverable; retry once under this renewed user request.

## w16-storm (astra)

Owns: platform/host/storm_harness.c; tools/recomp/run_storm.py; tests/storm_harness_test.py; docs/reversing/STORM_HARNESS.md

Task: Recover inherited Storm harness, verify native game archive read against native MPQ on one existing private archive member. Fix bounded harness/integration bug if demonstrated; frozen private library, no canonical boot. Exact bytes/provenance results, no broad corpus. Previous attempt failed provider capacity without deliverable; retry once under this renewed user request.

## w16-network-memory (astra)

Owns: runtime/src/winsock_adapters.c; runtime/include/d2r/winsock_adapters.h; tests/astra_wave10/winsock_test.c,winsock_verify.py; docs/reversing/adapters/WINSOCK.md

Task: Adopt tested d2r_mem_can_access for socket guest output validation. Reproduce invalid-output receive consuming data or trapping, then fix preflight and add non-consuming receive regression, protected/crosspage/overflow cases. Preserve normal loopback/cancellation. No address_space edits, actual game or remote endpoints.

## w16-crt-routing (astra)

Owns: tools/recomp/pcodelift.py; tools/recomp/test_pcodelift_crt.py; docs/reversing/LIFTER.md

Task: Implement opt-in conditional try_symbol native CRT routing from reviewed34entry override table with lifted fallback retained. w13-fp80-lifter is terminal; preserve its opt-in fp80 path. Use authored direct/indirect/tail/alternate-entry/fallback tests. Do not enable default or modify CPU/CRT runtime/builddriver. Original exact ABI and image gates in CRT.md; no unconditional replacement. Hand world owner tested interface.

## w16-seh-review (astra)

Owns: tests/astra_wave16/seh_contract_test.c; docs/fleet/SEH_INTEGRATION_REVIEW.md

Task: Independent focused review of newly published scope-unwind and handler-chain dispatch. Read full original brief/results and inspect implementation. Test exact callback resume/ownership invalid-context cases with authored tests; deliver actionable concrete findings or scoped approval, not full SEH parity. Runtime source read-only; CPU/lifter routing owned others. No broad audit.

## w16-cof-fixture (flash)

Owns: runtime/src/cof_test.c; docs/fleet/COF_FIXTURE_VERIFICATION.md

Task: Fix documented fixed path build/cof_test_fixture.cof race using unique per-run temporary fixture directory and reliable cleanup; preserve all test assertions. Run two concurrent test instances as real verification, both compilers. No decoder code changes.

## w16-save-test-isolation (flash)

Owns: tests/astra_wave16/save_test_verify.py; docs/fleet/SAVE_TEST_VERIFICATION.md

Task: Package reproducible isolated GCC/Clang normal/sanitized d2s test verification. Prior runner reused common build/d2s_test; use unique frozen inputs and outputs, manifest included. No save runtime source edit (save-db owns newmodule); bounded113check suite, ensure different compilers actually build different binaries.

## w16-test-registration (flash)

Owns: tools/check_test_registration.py; tests/test_test_registration.py; docs/fleet/TEST_REGISTRATION_GAPS.md

Task: Read-only audit of new focused tests versus existing build targets. Produce small stdlib checker and synthetic tests to identify known manual-only new tests with exact runnable commands, no false claim all tests automatically infer. Don't change Makefile/CI (w15-build active), don't run aggregate. Route precise missing registrations via own outbox.

## w16-diagnostics (flash)

Owns: tools/summarize_boot_report.py; tests/test_summarize_boot_report.py; docs/fleet/BOOT_REPORT_SUMMARY.md

Task: Create concise read-only boot report summarizer that exposes status, initial-save presence, last blocker, input-step completion, source drift and screenshot paths, without loading/publishing game bytes. Synthetic fixtures for timeout vs guestexit success distinction; never mark exit0 worldsuccess. Test existing frozen w12 report read-only. No run_boot/boot_probe edits or actual game.

