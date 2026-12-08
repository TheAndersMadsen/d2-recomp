# Fleet wave 26

Existing active owners retain paths. World-play alone owns canonical/boot builds. Bink and memory ownership remain exclusive until terminal handoff. One nice10 compiler per agent, no git writes or installations.

## w26-audio-wiring (astra)

Owned: platform/host/game_audio_binding.c, platform/host/game_audio_binding.h, tests/astra_wave26/game_audio_binding_test.c, docs/fleet/GAME_AUDIO_BINDING.md

Mission: Close real product audio wiring gap identified by w25-audio-check: read its report and existing boot/session/audio ownership. Implement reusable opt-in init/register/output-attach/close binding in NEW owned module if no equivalent exists. Test actual dsound/mixer/SDL dummy composition and teardown. Do not modify boot/app/Winshim/audio_stub/Bink/Makefile; propose precise call sites to sole world owner. Coordinate COM target merge and adapter precedence via own outbox, never silently replace existing import registration. No real-game audio claim.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-audio-wiring-r1`

## w26-input-path (astra)

Owned: tests/astra_wave26/game_input_path_test.c, docs/fleet/GAME_INPUT_PATH.md

Mission: Trace actual host input -> user32 queue -> guest message/cursor/button path used for gameplay. Read world-play and previous user32 input tests; focus coordinate scaling, button down/up pairing and capture/focus loss for 800x600 window. Build authored deterministic integration regression on real existing modules, not mirrored mocks; report exact production wiring gap if found. Runtime/boot read-only; no duplicate gameplay run or canonical modifications. Needed for dependable movement/NPC interaction.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-input-path-r1`

## w26-resource-cycle (astra)

Owned: tests/astra_wave26/resource_cycle_test.c, docs/fleet/RESOURCE_CYCLE_RESULTS.md

Mission: Read w21 resources and w22 CMake reports. Verify real archive preparation/resource ownership across repeated setup/teardown using tiny authored MPQ fixtures and existing public API, optional archive absent behavior and failure unwind. Include exact wrong-identity/invalid-archive classification where API supports it, without altering current contracts. No privategameassets required, runtime/CMake read-only. Catch concrete lifecycle defects with negative control; don't duplicate basic reserve fault tests.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-resource-cycle-r1`

## w26-frame-profile (astra)

Owned: tools/recomp/profile_boot_report.py, tests/astra_wave26/test_profile_boot_report.py, docs/fleet/FRAME_PROFILE.md

Mission: Analyze immutable accepted w22-world-unit evidence (39inputs1372presents148658466imports65sec) for CPU/import/presentation bottlenecks. Implement stdlib readonly report profiler only if useful existing timing/counter data supports it; no invented frame rates from censored intervals or calls per rendered frame. Locate hottest actual imports/call paths from existing traces, distinguish measurement from hypothesis, propose one concrete optimization preserving semantics. No new boot, compiler, canonical or runtime edits. Authored fixture tests for report accounting; bounded reads not huge raw trace dump.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-frame-profile-r1`

## w26-doc-links (flash)

Owned: tests/astra_wave26/test_fleet_doc_links.py, docs/fleet/DOC_LINKS_W26.md

Mission: Check links in completed wave23-25 owned deliverable docs (not whole repository historical corpus). Build bounded stdlib readonly checker for real local markdown targets excluding explicitly private artifacts; distinguish unavailable private artifacts from broken tracked references. Report precise actionable missing links and current references; don't edit other owners docs. No C compilers, no broad scan of binaries. Reuse existing doc-link tool if sufficient instead of duplicate.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-doc-links-r1`

## w26-save-doc (flash)

Owned: docs/reversing/D2S.md

Mission: Update existing D2S documentation to link completed D2S_INITIAL inspector and qualify335-byte unsupported as FULL parser only. Read D2S_INITIAL and w25 saveboundary results. Clearly successful initial inspection isn't fullsave or reload; failure output may contain owned partial allocations needing d2s_free, based on actual public contract. Preserve all inherited updates and testcounts199. Only concise source-grounded doc corrections; verify links/symbols, no runtime/test changes or aggregate.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-save-doc-r1`

## w26-test-recipes (flash)

Owned: tools/run_fleet_fixture.py, tests/astra_wave26/test_run_fleet_fixture.py, docs/fleet/FOCUSED_FIXTURES.md

Mission: Create a bounded portable focused-fixture runner for completed audio/dispatch/save-boundary/initial-save tests using exact published link sets, unique temp output and selectable compiler/sanitizer; no private retained build scripts required. First inspect existing tooling; reuse conventions avoid duplicate if runner already satisfies. Root/build owner has Makefile; do NOT edit Makefile or registrations. Explicit allowlisted fixture names only, stdlib, no arbitrary shell invocation, preserve failures and dependency-missing distinct. Unit test planning/commands with authored temp fixtures; run one low-cost real selected lane, not all suite repeats. Report exact reproduction commands.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-test-recipes-r1`


## w26-memory-review (astra)

Owned: tests/astra_wave26/memory_admission_integration_test.c, docs/fleet/MEMORY_ADMISSION_REVIEW.md

Mission: Independent review of completed w24-memory-recovery six-file package, read status/outbox and MEMORY_RECOVERY.md. Rerun verify.py --live and controls.py, inspect default API compatibility and pending/catch retirement contract. Earlier w23seh integration showed independent memory callbacks bypass CPU hooks leaving2owners; verify new admission primitive can actually compose with existing explicit SEH boundary API using an authored integration fixture without runtime changes. Prove parent preserved/abandoned child stale and unsupported callback mutation rejected; no arbitrarylongjmp or guestresume claim. Source read-only; report minimal fixes if needed. Coordinate active session tests through ownoutbox. Do not activate production tracking.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-memory-review-r1`

## w26-bink-review (astra)

Owned: tests/astra_wave26/bink_binding_review_test.c, docs/fleet/BINK_BINDING_REVIEW.md

Mission: Independent review of terminal w23-bink-lifecycle package: audio_stub_adapters,Winshim borrowed file backend,cine_binding. Read status/outbox and CINE_BINDING. Rerun build/w23-bink-lifecycle/verify.py and real_verify.py frozen/live as documented. Audit borrowed-handle ownership, nonzero movie origin, object prefix, failed-opencleanup and explicit backend requirement. Exact metadata absent still must reject; prove using authored regression, no pretend playback. Source read-only: w26audio wiring newmodule must not conflict; w25Binkpacking still derives pixel contract. If required decoder exact-frame-count/header-mode support can be specified from known evidence, deliver precise next implementation proposal, don't guess or modify shared source. No boot/canonical.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-bink-review-r1`


## w26-registry-reload (astra)

Successor sole boot/canonical owner to terminal w24-world-play. Owned: platform/host/boot_probe.c, prior boot-owner runner tools, focused tests/astra_wave26 registry tests. Fix typed registry roundtrip then verify full-state reload, preserving accepted runtime and seven supplements.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-registry-reload-r1`

## w26-build-finish (flash)

Successor to terminal w25-build-lanes. Owned: Makefile, tools/check_all.sh, docs/BUILD.md, docs/fleet/FLEET_STATUS.md. Finish existing aggregate185621Z-v5an03e4; no duplicate run.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave26-20261007-w26-build-finish-r1`
