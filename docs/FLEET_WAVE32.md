# Fleet wave 32

## Successions during launch

- w32-cine-rate-integration (Astra) succeeds terminal w31-cine-bridge; owns decoder bridge/test/doc and integrates verified exact-rate query. Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-cine-rate-integration-r1`.

- w32-build-finish (GLM Flash) succeeds terminal w29-build-register as sole build-rules owner. Collect existing aggregate PID 557647 under build/privatebuild/aggregate/20261007T193307Z-cvv62sc3; do not duplicate it. Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-build-finish-r1`.
- w32-bridge-exit (Astra) succeeds terminal w31-town-exit as sole boot/canonical owner. Prior run reached (4961,4234), level still 1; continue with bridge alignment and validated level observations. Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-bridge-exit-r1`.
- w28-identity-repair completed; root reran its eight Apple identity tests successfully on Linux.

Launched ten additional T3-owned workers. Ownership remains exclusive; prior owners retained as checked at launch. No agent may use generic privatebuild status/outbox paths.

## w32-audio-export-evidence (astra)

Owned: docs/reversing/GAME_AUDIO_EXPORT_EVIDENCE.md

Mission: Resolve the production DSOUND ordinal export evidence gap. Read GAME_AUDIO_IMPORT_ABI.md and audio binding/composition docs. Inspect only locally available matching vendor DLL/export tables and sealed import facts. Establish ordinal1/2 identity with exact binary/version provenance if possible; no downloading binaries or inferred ordinal mappings. Write concrete activation prerequisites; do not enable imports or edit runtime. Retain binary-derived material only ignored build. If no exact DLL exists, report precise missing artifact after bounded search.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-audio-export-evidence-r1`

## w32-cine-rate-review (astra)

Owned: tests/astra_wave32/cine_rate_review_test.c, docs/fleet/CINE_RATE_REVIEW.md

Mission: Independently review completed w31 rate query (cine.h/cine_ffmpeg.c), integer rate/timebase consistency, output resets, enlarged struct caller compatibility. Read CINE_RATE.md; root reran GCC/Clang6743+real184frames12fps and evidence anchors PASS. Find material correctness issues, demonstrate with authored focused tests if needed. Production read-only; w31-cine-bridge active newmodule owner, do not duplicate bridge. Avoid repeat broad validation absent new concern.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-cine-rate-review-r1`

## w32-apple-input-wiring (astra)

Owned: platform/apple/apple_input_sdl.c, platform/apple/apple_input_sdl.h, tests/astra_wave32/apple_input_wiring_test.c, docs/fleet/APPLE_INPUT_WIRING.md

Mission: Inspect actual Apple SDL input event bridge for resize/focus/touch cancellation/geometry propagation against completed sdl_input boundary fix and apple_controls checks. Fix concrete demonstrated defect only in owned module; prove via real exposed functions and authored events. app_main, controls, user32, session read-only; propose exact caller changes if required. Linux C proof no device claim; bounded meaningful tests, no gratuitous rewrite.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-apple-input-wiring-r1`

## w32-product-runtime-contract (astra)

Owned: docs/fleet/PRODUCT_RUNTIME_STARTUP.md

Mission: Turn completed PRODUCT_CLEANUP_CONTRACT and AUDIO_ASYNC_LIFECYCLE findings into implementation-ready actual runtime startup/ownership design. Inspect app_main, boot_probe, apple_resources, game_session and accepted boot launch. Identify smallest reusable startup seam with concrete struct/functions/file ownership, error unwinds, guest child/join requirements and no duplicate output owner. No fake generic wrapper or tests of nonexistent product. Read-only production; no boot process/canonical rebuild. Include exact missing dependencies and one coherent next implementation task rather than broad roadmap.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-product-runtime-contract-r1`

## w32-save-roundtrip-review (astra)

Owned: tests/astra_wave32/save_roundtrip_review.py, docs/fleet/SAVE_ROUNDTRIP_REVIEW.md

Mission: Independently review real980-byte fullsave roundtrip evidence and parser/writer invariants relevant to saves produced after town interaction. Read REAL_SAVE_PARSE and D2S docs, existing tests before choosing gap. Check field preservation versus merely self-roundtripping, checksum/timestamp/unknown bits and ownership. Use sealed game-produced files read-only and authored regressions private copies if justified. No changes runtime/parser/itemdb; no adversarial exploit work or game execution. Report exact accepted scope and concrete defects only.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-save-roundtrip-review-r1`

## w32-gallery-current (flash)

Owned: tools/fleet_progress_gallery.py, tests/test_fleet_progress_gallery.py, docs/fleet/PROGRESS_IMAGES.md

Mission: Successor to terminal w28-gallery-reload. Existing36 tests pass, sevenstages46captures covers oldw24. Extend generated gallery with immutable w26-registry-reload full-state cycles and w29-world-gameplay inventory/character panels. First use existing --stage adapters; code change only if format requires. Preserve all failed-history limitations while annotate old full-state failure resolved by distinct w26evidence. Hash match sources/screenshots, no generated imagery/no reinterpretation pixels as state. Write outputs build/yourname unique; never overwrite predecessor outputs.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-gallery-current-r1`

## w32-acceptance-refresh (flash)

Owned: tools/fleet_acceptance_index.py, tests/astra_wave29/test_fleet_acceptance_index.py, docs/fleet/ACCEPTANCE_INDEX.md

Mission: Successor terminal w29 acceptance index27tests. Add explicit selected ROOTverified cine-rate and audio-async evidence; root independently verified w31cine verify-4bugrgdp (gccclang6743,real184frames12fps), audio run-araid1ng (GCCClangsan stop/natural+negative fail). Existingindex correctlyflags Makefile/check_all currentdrift and inputpending; preserve these until fresh owner evidence accepted, do not flip by READY text. Keep source/report provenance precise, no totalpercentage. Focus bounded manifest entries and tests, no treewide build.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-acceptance-refresh-r1`

## w32-registry-portable (flash)

Owned: tests/astra_wave32/test_registry_verifier_portability.py, docs/fleet/REGISTRY_VERIFICATION_RECIPE.md

Mission: Read completed tests/astra_wave26/test_registry_roundtrip.py and w26-registry-reload evidence. Produce portable fresh-checkout focused verification recipe replacing dependence on ignored privateverify script if needed. Existing test should be reused; own new helper only if genuinely needed to compile/run exact production codec standalone without private game. Preserve72roundtrip typedregistry checks and unsupported/malformed failures. No boot_probe/run_boot edits, no runtime/Makefilechanges, no full boot. One compiler at a time freeze closure.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-registry-portable-r1`

## w32-cine-callers (flash)

Owned: tools/check_cine_metadata_callers.py, tests/astra_wave32/test_cine_metadata_callers.py, docs/fleet/CINE_METADATA_CALLERS.md

Mission: Bounded source census for enlarged d2r cine Bink metadata struct from12to20bytes. Inspect actual struct symbol first. Identify all production and test consumers, positionalinitializers, allocation/sizeof assumptions; distinguish C source recompilation from binaryABI. Lightweight checker only if useful reproducible contract, avoid fragile globalgrep gate. No consumer/runtime/header edits activebridge and decoderreview own work; report exact neededbuilddependency updates to buildowner.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-cine-callers-r1`

## w32-integration-packages (flash)

Owned: docs/fleet/INTEGRATION_PACKAGES_W32.md

Mission: Prepare concrete reviewable commit groups for terminal wave28-31 work by reading existing COMMIT inventories/statuses and gitdiff. Read-only no gitwrites. Exact ownedpath list, prerequisite uncommittedfiles, verifycommands, current hashes, activefile exclusions. Prioritize standalone useful generators/docs versus runtime dependency closures. Identify shared privatebuild status overwrite issue; do NOT overwrite/privatebuild restore others. No blanket alltreegroups; choose max5 immediatelyreviewable coherent groups. No compilers/aggregate duplicate.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave32-20261007-w32-integration-packages-r1`
