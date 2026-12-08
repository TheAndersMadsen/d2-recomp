# Fleet wave 45 — 2026-10-08

## Root integration ownership and later assignments

Root owns the narrow `runtime/src/kernel32_rsrc_adapters.c` unused-wrapper removal made after w45-resource_finish hit its provider rate limit. The inherited header and new linkage test are recorded in that lane's status; this does not transfer unrelated resource implementation work.

Later assignments are recorded in [archive recovery](W45_ARCHIVE_RECOVERY_TASK.md), [audio cleanup repair](W45_AUDIO_CLEANUP_TASK.md), and [nonleaf triage](W45_NONLEAF_TRIAGE_TASK.md). These are task provenance, not assertions of current liveness. Archive recovery does not authorize boot execution.

Build-registration succession: w46-excel_register owns Makefile for the focused Excel test, as listed in [wave 46](FLEET_WAVE46.md). The completed w45-build_audit snapshot does not imply coverage of unregistered new tests. Audio regression succession is recorded in [independent review](W46_AUDIO_REVIEW_TASK.md).

Six Codex Astra and six GLM 5.3 Flash delegated workers. Predecessor live thread/native checks showed no remaining workers. Root integrates and commits; only boot_tail boots, only build_audit runs a frozen aggregate. Preserve inherited dirty changes. Shared rules: docs/FLEET.md and docs/fleet/README.md.

## w45-boot_tail (astra)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-boot_tail-r1`

Owned: docs/fleet/W45_BOOT.md; own status/outbox and ignored build/w45-boot_tail/.

Sole boot owner. Recover current accepted lift/boot instructions and ENCODEPOINTER_FLS_DESIGN handoff. Run at most two bounded180s diagnostic boots with sealed dependencies, 1.14b first, 1.14d only separately. Determine whether 0068c9c9->0068c9fa transfer is resolved by current lift. No behavioral encoding guess, no injected memory, no shared generated-library rebuild. Private build/w45-boot_tail only. Report concrete blocker and authentic captures; do not equate exit0 with gameplay.

## w45-excel_compiler (astra)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-excel_compiler-r1`

Owned: runtime/src/excel_compile.c, runtime/include/d2r/excel_compile.h, tests/astra_wave45/excel_compile_test.c, docs/fleet/EXCEL_COMPILE.md; own status/outbox and ignored build/w45-excel_compiler/.

Implement recovered typed TXT-to-bin compiler incrementally from D2COMMON_SCHEMA. Prior native compiler lane is no longer live and files were absent. 36 matching strides do NOT establish behavioral equivalence. Implement primitive writes/defaults plus explicit linker callback interfaces, reject unsupported types; validate simplest real reference tables with exact version/provenance. No claim all36 unless every byte matched. Formula bytecode/custom callbacks are explicit unresolved gaps. Preserve schemas/holes/u32header. No derived binary bytes in tracked files.

## w45-excel_semantics (astra)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-excel_semantics-r1`

Owned: docs/fleet/W45_EXCEL_SEMANTICS.md; own status/outbox and ignored build/w45-excel_semantics/.

Support compiler with focused analysis of unresolved defaults, row filtering, linker order and callback semantics in recovered schema evidence. Production readonly. Read D2COMMON_SCHEMA and existing private exports first. Use ghidra-analysis skill if native analysis needed. Choose highest-impact uncertainty, produce experimentally grounded facts and authored minimal cases; deliver compiler owner outbox, no invented fullcompiler specification.

## w45-difftest_recovery (astra)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-difftest_recovery-r1`

Owned: tools/recomp/difftest/, tests/glm_wave2/callee_stubs_test.py, docs/fleet/CALLEE_STUBS.md; own status/outbox and ignored build/w45-difftest_recovery/.

Take sole ownership interrupted callee-stubs dirty changes across emu/harness/image/run/scale. Inspect inherited diff, preserve it, finish meaningful nonleaf oracle support and tests without weakening comparator. Existing verdict taxonomy retained; classify unsupported x87 accurately. No sweeping game retranslation; bounded authored regressions then a small real known corpus. Report exact delta and verification.

## w45-runtime_review (astra)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-runtime_review-r1`

Owned: tests/astra_wave45/runtime_integration_test.c, docs/fleet/W45_RUNTIME_REVIEW.md; own status/outbox and ignored build/w45-runtime_review/.

Review current committed worker rollback/runtime-stop/audio retirement integration from wave43 actual files/status. Production readonly. Find one consequential integration gap and reproduce with real components; avoid duplicate old fixtures and avoid speculative safety claims. Verify current lifecycle retains resources on incomplete cleanup. Provide minimal concrete fix proposal if any.

## w45-asset_remaining (astra)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-asset_remaining-r1`

Owned: docs/fleet/W45_ASSET_REMAINING.md; own status/outbox and ignored build/w45-asset_remaining/.

Analyze remaining 7 decoder-suspect and2 unresolved assets from ASSET_SWEEP_FULL reports. Production readonly, preserve corrupted/repack classification vs actual decoder defects. Existing corpus/private files only, budget capped. Choose one concrete decoder issue with independent comparison and minimal authored regression design. No huge re-extraction, no copyright bytes in tracked files.

## w45-dt1_full (flash)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-dt1_full-r1`

Owned: tests/glm_wave45/dt1_full_pixel_test.py, docs/fleet/W45_DT1_FULL.md; own status/outbox and ignored build/w45-dt1_full/.

Finish bounded exhaustive DT1 pixel comparison using existing pixel harness, all available262v7.6 plus6v4.1 sets. Inspect existing status first; reuse valid completed evidence rather than rerun needlessly. Report exact files/tiles/pixels and mismatches, missing corpus SKIP explicit. Runtime decoder readonly, private goldenbytes only.

## w45-dcc_tail (flash)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-dcc_tail-r1`

Owned: docs/fleet/DCC_REMAINDER.md, tests/glm_wave45/dcc_tail_test.py; own status/outbox and ignored build/w45-dcc_tail/.

Resume existing DCC_REMAINDER pending tail with existing resumable driver/state. Inspect existing completion first. Do not duplicate completed files; bounded runtime and extraction budget, persist exact progress; independent decoder agreement only where actually compared. Decoder production readonly. Separate decode coverage from pixel equivalence.

## w45-tbl_verify (flash)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-tbl_verify-r1`

Owned: tests/glm_wave45/tbl_real_test.py, docs/fleet/W45_TBL_VERIFY.md; own status/outbox and ignored build/w45-tbl_verify/.

Verify current tbl.c against available real language tables and authored collision/Unicode cases. Read existing TBL reports/status and don't repeat completed fullanalysis. No guessed CRC/hash semantics; expose unresolved fields honestly. Budget-capped existing MPQ helper only, no runtime edits; exact identity and known strings or independent reader comparisons.

## w45-resource_finish (flash)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-resource_finish-r1`

Owned: runtime/include/d2r/kernel32_rsrc_adapters.h, tests/glm_wave45/resource_header_test.c, docs/fleet/W45_RESOURCE_FINISH.md; own status/outbox and ignored build/w45-resource_finish/.

Review inherited dirty resource header and completed resource adapter implementation/status. Finish declaration consistency and narrow actual C/C++ link test with real implementation, preserve inherited changes. No other runtime writes. Identify missing LocalAlloc/resource integration via concrete evidence; avoid invented support.

## w45-build_audit (flash)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-build_audit-r1`

Owned: docs/fleet/W45_BUILD_AUDIT.md; own status/outbox and ignored build/w45-build_audit/.

Sole aggregate coordinator. Freeze current tracked+intended source closure, preserve provenance then run bounded serial existing make/test acceptance once; no shared build outputs. Inspect prior scripts and skip repeated huge corpus sweeps. Report failures vs missing private fixtures separately. Do not modify Makefile/tests to hide failures. No boot. Provide exact dependency-correct commit candidates from completed stable files.

## w45-ownership (flash)

Task: `node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave45-20261008-w45-ownership-r1`

Owned: docs/fleet/W45_OWNER_INDEX.md; own status/outbox and ignored build/w45-ownership/.

Reconcile wave45 ownership against roster and current source files. Read previous WAVE44_MANIFEST proposals. Write exact ownership/dependency map and stale handoffs; no claims liveness from files. Only root task statuses authoritative. Identify missing test registrations as proposals to build coordinator, no tools/Makefile modifications. Check links, no tests for cosmetic docs.
