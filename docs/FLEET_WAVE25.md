# Fleet wave 25

Ten prior owners remain active. w24-world-play exclusively owns canonical game/boot work. w23 Bink, w24 address-space, Apple CMake, C++ checker, initial-save, map, ABI, overlay and catalogue owners retain their paths. No git writes or overlapping edits. Freeze inputs; one nice10 compiler per agent.

## w25-audio-check (astra)

Owned: tests/astra_wave25/audio_integration_test.c, docs/fleet/AUDIO_INTEGRATION_GAPS.md

Mission: Trace existing dsound adapters -> mixer -> host output integration. Read w15 app-audio and mixer reports; use authored PCM and actual adapter calls to verify guest-buffer updates, looping, stop/release and output samples end-to-end. Produce regression test that catches concrete broken semantics, with bounded GCC/Clang/sanitizer evidence. Runtime read-only: propose minimal evidenced fix if needed; active Bink owner owns audio_stub/Winshim, do not overlap. No real audible-game claim.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-audio-check-r1`

## w25-dispatch-check (astra)

Owned: tests/astra_wave25/dispatch_integration_test.c, docs/fleet/DISPATCH_INTEGRATION_GAPS.md

Mission: Audit dispatch/import registration lifecycle on a frozen current closure, focusing ownership/reset/rebind and repeated session creation. Read previous dispatch_memory_lifecycle and contracts findings to avoid repeating closed issues. Implement authored meaningful regression that crosses registration and teardown boundaries; prove an unresolved remaining problem or demonstrate tested invariant with negative control. Runtime/CPU read-only; no broad recovery, game archive writes or network.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-dispatch-check-r1`

## w25-save-boundaries (astra)

Owned: tests/astra_wave25/save_boundary_test.c, docs/fleet/SAVE_BOUNDARY_RESULTS.md

Mission: Review completed strict save parser/itemdb/bundle work; add bounded authored malformed-input tests at nested socket/container/item-boundary and checksum/length limits using public parse APIs. Goal parser correctness for legitimate saves: preserve strict-vs-legacy behavior, test no partial accepted document on failure. No exploit work or weaponized inputs. GCC/Clang sanitizers, runtime read-only; report minimal corrective proposal if proven. Keep 335-byte initial handling to active w24-initial-save; do not duplicate it or rerun all81921 bundle checks.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-save-boundaries-r1`

## w25-session-check (astra)

Owned: tests/astra_wave25/session_completion_test.c, docs/fleet/SESSION_COMPLETION_RESULTS.md

Mission: Read w19 Apple completion, w21 resources and session reports. Freeze actual current implementation and verify repeated start/poll/join/destroy lifecycle with authored callbacks and deterministic synchronization, including stop request versus natural completion and resource teardown exactly once. No timing-only flaky tests, no real Apple claim. Headers/runtime/CMake read-only (active C++ and CMake owners); cross-language guards not your scope. Bounded GCC/Clang sanitizer verification, actionable regression or invariants.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-session-check-r1`

## w25-build-lanes (flash)

Owned: Makefile, tools/check_all.sh, docs/BUILD.md, docs/fleet/FLEET_STATUS.md

Mission: Successor build owner to completed w21-aggregate (93PASS2INCOMPLETE snapshot20261007T182637Z-jw8ri_8q). Register completed test-apple-identity and any ready async_source, seh_recovery, bundle-guard test lanes following exact published link sets. Read current w24-test-catalogue output/outbox if available, otherwise direct source facts; do not edit its catalogue. Preserve structural skips as incomplete. Focused new-lane checks first; run one frozen aggregate with explicit baseline and live drift after registration, single compiler at a time unique outputs nice10. No canonical game rebuild or CI edits.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-build-lanes-r1`

## w25-ci-lanes (flash)

Owned: .github/workflows/ci.yml, tests/astra_wave25/test_ci_lane_contract.py

Mission: Read completed w22CI and w21aggregate. Add already-existing synthetic test-async-preflight and test-seh-activation to correct CI job; coordinate new build-lanes via outbox for later registrations, don't reference targets before available. Preserve inherited workflow changes. Validate parser/schema and commands from fresh synthetic-only scratch without priv or build game assets, bounded test run. No remote push/run claims or Makefile modifications.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-ci-lanes-r1`

## w25-progress-gallery (flash)

Owned: tools/fleet_progress_gallery.py, its existing focused test file after locating it, docs/fleet/PROGRESS_IMAGES.md

Mission: Read previous w20 gallery and adapt explicit evidence selection to actual first world capture build/w22-world-unit/gfx/run-8y84fweh/final-frame.png and accepted report. Preserve older images as historical labelled stages; no hardcoded claim gameplay complete, rain changes not movement proof. Generate updated gallery in private build/w25-progress-gallery, include hashes/source run labels and known65sec timeout, zero unresolved. Add minimal meaningful tests for missing/stale evidence handling. Never generate fake progress art or alter screenshots. Coordinate world-play by reading its published immutable artifacts only; don't touch its active outputs.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-progress-gallery-r1`

## w25-commit-inventory (flash)

Owned: docs/fleet/COMMIT_INVENTORY_W25.md, build/w25-commit-inventory/

Mission: Prepare exact reviewable commit groups from READY TO COMMIT reports, read-only git diff/status and active wave24/25 ownership. Identify conflicting ownership and inherited hunks; don't stage or commit, don't mark completed-task claims as accepted automatically. Prioritize completed identity validator,C++headers,IOCPdocs,savebundle. For each group list paths, current hashes, independent verify commands and conflicts. Respect active world/cmake/bink/addressspace/header-check/build owners, avoid reading huge Blizzard generated diffs. No other docs edits or runtime tests. Root will decide actual staging.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-commit-inventory-r1`


## w25-map-second-patch (astra)

Successor to terminal w24-map-original. Owned: platform/host/drlg_harness.c, tools/recomp/run_drlg.py, tests/drlg_harness_test.py, docs/reversing/DRLG_HARNESS.md. Trace second collision patch; preserve original replay scope and bad results. No canonical/boot edits.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-map-second-patch-r1`

## w25-bink-packing (astra)

Successor to w24-bink-frames. Owned: docs/reversing/CINE_PIXEL_ABI.md, metadata/abi/cine_pixels_verified.json. Resolve exact format2 channel/alpha packing and converter dispatch; runtime read-only.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-bink-packing-r1`

## w25-cpp-fail-closed (flash)

Successor to terminal w24-cpp-contract. Owned: tests/astra_wave21/public_header_verify.py, docs/fleet/PUBLIC_HEADER_VERIFICATION.md. Required implementation compile/missing failures must fail checker; negative controls and docs refresh.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave25-20261007-w25-cpp-fail-closed-r1`
