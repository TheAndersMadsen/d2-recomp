# Fleet wave 13: integration successors

This roster supersedes only explicitly assigned terminal wave12 paths. Still-running wave12 CRT, boot, adapters, names-check, licenses, saves, cine, mixer, portability, queue and build-evidence retain ownership. Only w12-boot owns actual boot/canonical builds. Root alone integrates/commits. Each agent owns its own status/outbox and ignored build directory. No subagents, schedules, installations or git writes. One nice10 compiler per agent, frozen inputs and unique outputs. Finish bounded concrete deliverables.

## w13-fp80-lifter — gpt-6-astra

Predecessor: w12-fp80.

Owned: tools/recomp/pcodelift.py; tools/recomp/test_pcodelift*.py; tools/recomp/test_x87_regressions.py; runtime/include/d2r/cpu.h; runtime/src/cpu.c,cpu_test.c; docs/reversing/LIFTER.md.

Task: Integrate published fp80 bridge into an opt-in emitted path. Close actual emitted-path gap vectors rather than standalone arithmetic only. Preserve default behavior until evidence supports switching. Handle sticky EXC/C1 boundaries, direct FIST and compare signaling correctly; document unsupported operations. Read w12-fp80 outbox fully and wave11 lifter work. Do not edit fp80 implementation (read-only tested dependency). Run supported/gap suites on frozen inputs and report exact before/after counts.

## w13-app-session — gpt-6-astra

Predecessor: w12-apple.

Owned: All w12-session and w12-apple owned paths (union, excluding docs/THIRD_PARTY.md) in docs/FLEET_WAVE12.md.

Task: Integrate now-complete game_session frame API with Apple main-thread presentation and borrowed USER32 input. This agent jointly owns former session and Apple paths to close their integration seam. Read both complete status/outbox reports. Implement actual portable wiring and cooperative lifecycle tests. Boot owns runtime/PE startup; publish exact init/run/checkpoint/stop seam to boot, do not fabricate guest launch. No Apple SDK/device claims from Linux mocks; keep launch gate honest.

## w13-seh — gpt-6-astra

Predecessor: w12-seh.

Owned: runtime/include/d2r/seh.h; runtime/src/seh.c,seh_test.c; docs/reversing/SEH.md.

Task: Implement the next bounded guest SEH dispatch behavior above the completed scope-unwind helper. Preserve advance-before-callback fix and test. Full dispatch missing: choose justified handler-chain walking/disposition semantics with synthetic guest memory. CPU/lifter owned w13-fp80-lifter; no peer modifications. Document exact resume callback contract, no claims of fully integrated exception handling.

## w13-difftest — gpt-6-astra

Predecessor: w12-difftest.

Owned: tools/recomp/difftest/**; docs/reversing/DIFFTEST.md,SEEDED_ACCEPTANCE.md.

Task: Complete inherited difftest integration review, prioritizing HL-003 incomplete references/HL-004 missing x87 stub returns/HL-005 overlapping decode. Read all existing evidence and predecessor cache fix. Reproduce one concrete unresolved issue and fix general harness behavior with negative control; supply valid interior-entry guest state rather than claiming equivalence from matching faults. Bounded oracle only; no lifter/cpu edits.

## w13-drlg — gpt-6-astra

Predecessor: w12-drlg.

Owned: platform/host/drlg_harness.c; tools/recomp/run_drlg.py; tests/drlg_harness_test.py; docs/reversing/DRLG_HARNESS.md.

Task: Trace residual level30 5x5 collision patch native flags5 versus oracle1. Prior held-active279 vs sequential254 differences, fresh level30 50vs25; avoid repeating entire work. Align oracle asset hashes and preset identifier/phase before attributing translation fault. Deliver exact cause or smallest valid mismatch trace. Actual boot/canonical builds forbidden; private harness only.

## w13-network — gpt-6-astra

Predecessor: net-winsock.

Owned: Wave11 net-winsock ownership in docs/FLEET_WAVE11.md; docs/fleet/NET_PROTOCOL_ACCEPTANCE.md.

Task: Prepare native Winsock package for actual game session: review registration/teardown requirements against current code, fix a demonstrated remaining lifecycle issue if found. Existing two-process30ordinal and256cancellation tests passed. Review protocol acceptance draft: distinguish original baseline from recomp proof, do not require client opcode to appear unchanged in server direction without factual support. No actual boot or remote network, no catalogue edits; provide exact local Host/Join integration steps to boot owner.

## w13-gfx — gpt-6-astra

Predecessor: gfx-harness.

Owned: platform/host/gfx_harness.c; tools/recomp/run_gfx.py; tests/gfx_harness_test.py; docs/reversing/GFX_HARNESS.md; runtime/src/d2gfx_driver.c,d2gfx_driver_test.c; runtime/include/d2r/d2gfx_driver.h.

Task: Investigate w12-session outbox's native D2Gfx zero-handle failure. Confirm actual source paths and no ownership conflict before editing. Implement smallest return/error contract correction with synthetic regression, inspect frame capture integration. Never mask guest rendering failure with synthetic success. Private builds only.

## w13-map-assets — zai-coding-plan/glm-5.3-flash

Predecessor: w12-map-assets.

Owned: runtime/src/dt1.c, dt1_test.c, ds1.c, ds1_test.c; runtime/include/d2r/dt1.h, ds1.h; docs/reversing/MAP_ASSETS.md.

Task: Recover inherited DT1/DS1 decoding package; run existing synthetic tests both compilers using private builds. Fix bounded straightforward regression, validate deterministic dimensions/index bounds. Real private data optional; don't publish game assets. Escalate format ambiguity to root. Previous wave12 attempt failed with provider request rate limit and no result; this is one bounded retry. Preserve any partial changes. Do not retry yourself or spawn replacements if rate limited.

## w13-unit-assets — zai-coding-plan/glm-5.3-flash

Predecessor: w12-unit-assets.

Owned: runtime/src/cof.c, cof_test.c, animdata.c, animdata_test.c, unitcomp.c, unitcomp_test.c; runtime/include/d2r/cof.h, animdata.h, unitcomp.h; docs/reversing/UNIT_ASSETS.md.

Task: Verify inherited COF/AnimData/unit composition package; focused existing tests and one real-data smoke if already available. Fix mechanical parser/test problems only; no speculative animation semantics. Keep exact evidence and owned-file list. Previous wave12 attempt failed with provider request rate limit and no result; this is one bounded retry. Preserve any partial changes. Do not retry yourself or spawn replacements if rate limited.

## w13-xcheck — zai-coding-plan/glm-5.3-flash

Predecessor: w12-xcheck.

Owned: tools/xcheck/**; tests/xcheck/**; docs/research/prior-art/abyssengine.md; metadata/prior-art/abyssengine.toml.

Task: Finish reproducible decoder cross-check packaging from predecessor12tests. Rerun synthetic suite, verify classified unsupported cases are not counted as passes. Fix small test/CLI reporting problems; avoid1.4GB real corpus and downloads. No engine rewrite. Previous wave12 attempt failed with provider request rate limit and no result; this is one bounded retry. Preserve any partial changes. Do not retry yourself or spawn replacements if rate limited.

