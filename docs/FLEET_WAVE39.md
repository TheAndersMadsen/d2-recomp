# Fleet wave 39

Seven new workers: four Astra and three GLM 5.3 Flash. Existing w38-exit-propagation owns CPU/dispatch/process/lifter; w38-gameplay-loop remains sole boot owner using frozen accepted code; w38-runtime-build owns Makefile/check_all. Wave37 gallery and portable historical runtime recipe continue; wave38 reload evidence, commit inventory and frame recipe continue. No global aggregate or live media activation. Root commits only.

## w39-runtime-quiesce (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave39-20261007-w39-runtime-quiesce-r1`

Owned: platform/host/game_runtime.c, platform/host/game_runtime.h, tests/astra_wave33/game_runtime_prepare_test.c, docs/fleet/GAME_RUNTIME_PREPARE.md. Also docs/fleet/status/w39-runtime-quiesce.md and docs/fleet/outbox/w39-runtime-quiesce.md.

Implement owner-thread quiesce-only boundary retaining dispatch/config/adapters for external media teardown, reused by retire. Read AUDIO_ACTIVATION_CONTRACT.md and w38 audio outbox. Root verified w37 adoption and w38 join-error retry; preserve both. BUSY/INCOMPLETE retain resources/tokens; successful quiesce closes and joins admitted child group exactly once but must not claim primary/native-callback completion. Preserve same-thread contract and existing retirement callers. Add meaningful order tests: no teardown before quiesce, media cleanup interval before dispatch shutdown, retry and idempotence. Core exit files actively owned w38-exit-propagation; do not edit or activate them. Freeze dependencies for testing. No boot/Apple activation. Coordinate four wrappers and new API via own outbox to active w38-runtime-build.

## w39-apple-completion (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave39-20261007-w39-apple-completion-r1`

Owned: platform/apple/apple_session.c, platform/apple/apple_session.h, tests/astra_wave39/apple_completion_fence_test.c, docs/fleet/APPLE_COMPLETION_FENCE.md. Also docs/fleet/status/w39-apple-completion.md and docs/fleet/outbox/w39-apple-completion.md.

Implement an explicit opt-in completion fence in Apple session lifecycle per w38 audio contract: primary join alone is insufficient before output/media release. Add host-owner callback/status seam retaining output/resources when completion is pending/failed and retrying safely; preserve default callers. Use actual session code and authored worker/output tests. Enforce callback thread and teardown order. Do not pretend callback boolean proves actual runtime quiescence; document runtime integration required and test real ordering. app_main/CMake and game_runtime read-only, no app launch or Apple execution claim. Thread start/finish/cancel and once-only close compatibility required.

## w39-surface-compose (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave39-20261007-w39-surface-compose-r1`

Owned: platform/host/cine_surface_provider_bridge.c, platform/host/cine_surface_provider_bridge.h, tests/astra_wave39/cine_surface_provider_bridge_test.c, docs/fleet/CINE_SURFACE_PROVIDER_BRIDGE.md. Also docs/fleet/status/w39-surface-compose.md and docs/fleet/outbox/w39-surface-compose.md.

Compose completed w37 cinematic playback provider with real w38 surface allocation/lock owner in new opt-in bridge. Read both headers and w38 surface outbox. Map actual current lock token/context and scoped callback without guessing capacity. Test actual import-routed copy through provider/decoder to owner allocation, rejected unlocked/stale token, callback failure and pin release, teardown ordering. Existing provider/owner production files read-only. Root tested provider184realframes and surface concurrent lifetime normal/sanitizer. Real game graphics publisher/shared arena adoption absent; preserve that limitation, no automatic activation. No duplicate standalone copy fixture as substitute for actual composition.

## w39-graphics-lock-path (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave39-20261007-w39-graphics-lock-path-r1`

Owned: docs/fleet/GRAPHICS_LOCK_INTEGRATION.md, tests/astra_wave39/graphics_lock_contract_test.c. Also docs/fleet/status/w39-graphics-lock-path.md and docs/fleet/outbox/w39-graphics-lock-path.md.

Find exact concrete native graphics integration path to cinematic buffer ownership. Read d2gfx_driver source and accepted boot graphics architecture, CINE_SURFACE_OWNER and provider bridge contracts. Production read-only; identify whether current backend exposes actual lock/format/publication seams or missing Glide emulation. Establish evidence-backed mapping and smallest implementation slice; authored test only if actual existing driver boundary can be exercised. No made-up buffers, no inferred ownership from pointer, no generated Blizzard code in tracked files. Deliver exact files/functions/order needed and evidence, not generic strategy. Avoid Ghidra unless required; no game runs or canonical rebuild.

## w39-provider-headers (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave39-20261007-w39-provider-headers-r1`

Owned: tests/astra_wave21/public_header_verify.py, docs/fleet/PUBLIC_HEADER_VERIFICATION.md. Also docs/fleet/status/w39-provider-headers.md and docs/fleet/outbox/w39-provider-headers.md.

Successor terminal w36 headers. Extend established C11/C++ real-link checks to completed cine_binding, cine_playback_provider and cine_surface_owner public APIs with exact opt-in flags and real sources. Read existing fail-closed semantics. No header edits. Do not test newly active w39 bridge/session/runtime APIs. Core sources changing: freeze closure and report drift honestly. Root ten prior modules passed; preserve them. If metadata references added, coordinate with w39 caller CI owner via outbox; avoid needless references. No FFmpeg missing-dependency SKIP, no activation.

## w39-caller-ci (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave39-20261007-w39-caller-ci-r1`

Owned: .github/workflows/ci.yml, tools/check_cine_metadata_callers.py, tests/astra_wave32/test_cine_metadata_callers.py, docs/fleet/CINE_METADATA_CALLERS.md, tests/astra_wave37/test_registration_census.py. Also docs/fleet/status/w39-caller-ci.md and docs/fleet/outbox/w39-caller-ci.md.

Wire stable cine-metadata callers Python test into existing suitable synthetic CI step, closing one of four manual-only census gaps. Root fixed CENSUS with w21 public checker,w34 binding fixture,w37 provider fixture, and explicit designated known mode0 initializers;11/11 pass. Preserve strict unknown-consumer/layout checks. Update registration census expectation from this one manual suite to registered; do not hard-code false coverage for remaining three. Preserve CI media/frame lanes, run 16+28 CI contracts and27 census semantics. No Makefile edits active w38-runtime-build. No more scope or remote CI claims.

## w39-surface-portable (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave39-20261007-w39-surface-portable-r1`

Owned: tests/astra_wave39/test_surface_owner_recipe.py, docs/fleet/SURFACE_OWNER_RECIPE.md. Also docs/fleet/status/w39-surface-portable.md and docs/fleet/outbox/w39-surface-portable.md.

Provide tracked portable source-only runner/recipe for completed w38 cine_surface_owner authored test without ignored verify.py. Reuse exact source closure/address_space/frame_copy and unmap wrapper from owner evidence. Freeze unique outputs, one compiler. Test missing source failure meaningfully if needed; do not duplicate lifetime semantics tests. No Makefile or implementation edits. No private media needed, no FFmpeg/SDL; preserve standalone-only claim. Active w39 provider bridge remains outside scope.

