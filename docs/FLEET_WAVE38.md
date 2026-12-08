# Fleet wave 38

Root owns integration and commits. Ten new tasks: five Astra and five GLM 5.3 Flash. Continuing wave 37 cinematic provider, registration census, gallery and portable recipe; wave 36 public header checks. Sole boot owner w38-gameplay-loop uses frozen accepted runtime only. Core exit implementation must stay opt-in and is not live-game acceptance. No global aggregate while core sources change.

## w38-exit-propagation (astra)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-exit-propagation-r1`

Owned: tools/recomp/pcodelift.py, runtime/include/d2r/cpu.h, runtime/src/cpu.c, runtime/include/d2r/dispatch.h, runtime/src/dispatch.c, runtime/include/d2r/kernel32_process_adapters.h, runtime/src/kernel32_process_adapters.c, tests/astra_wave38/test_cooperative_exit.py, docs/fleet/COOPERATIVE_EXIT.md. Also own docs/fleet/status/w38-exit-propagation.md and docs/fleet/outbox/w38-exit-propagation.md.

Implement the core opt-in cooperative exit contract from docs/fleet/EXIT_PROPAGATION_IMPLEMENTATION.md. Root reproduced ten continuation gaps GCC/Clang. Own a coherent CPU session-bound sticky state, dispatcher explicit STOPPED outcome and unconditional native-boundary ESP/current cleanup, resolver suppression of guest RET emulation after stop, process adapter opt-in first-code publication, and actual pcodelift immediate post-call/prologue/CRT wrapper guards. Preserve legacy semantics and gate cooperative capability against old generated code/unaudited native replacements. No live game activation or real-game retranslation. Authored actual generated-flow tests must demonstrate zero post-exit side effects and preserve normal/sentinel diagnostics. USER32 and CRT native implementations remain unmodified; explicitly keep their paths ineligible until separately audited. Do not claim complete runtime shutdown. If scope needs staging finish a coherent opt-in core with exact remaining blockers, not uncompiled placeholders.

## w38-surface-lease (astra)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-surface-lease-r1`

Owned: platform/host/cine_surface_owner.c, platform/host/cine_surface_owner.h, tests/astra_wave38/cine_surface_owner_test.c, docs/fleet/CINE_SURFACE_OWNER.md. Also own docs/fleet/status/w38-surface-lease.md and docs/fleet/outbox/w38-surface-lease.md.

Implement a concrete opt-in allocation/active-lock owner for cinematic output based on CINE_SURFACE_RESOLUTION.md, in new isolated files. Allocation-recorded capacity, context/generation identity, pitch/height/format validation and scoped lifetime pin must precede callback; reject released/unlocked/wrong-arena/bounds states. Never infer capacity/lifetime from mapped guest pointers or GDI snapshots. Existing graphics and w37-cine-provider files read-only. Exercise real arena allocation and release plus concurrent invalidation ordering with authored tests; explicit API must be usable by future native graphics provider. Do not label standalone owner as actual Glide integration or activate playback. Produce precise integration proposal for w37 provider once its API stabilizes.

## w38-runtime-review (astra)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-runtime-review-r1`

Owned: tests/astra_wave38/runtime_retirement_review.c, docs/fleet/RUNTIME_RETIREMENT_REVIEW.md. Also own docs/fleet/status/w38-runtime-review.md and docs/fleet/outbox/w38-runtime-review.md.

Independent correctness review of completed w37 runtime-thread-adoption. Root fresh GCC/Clang verify-wuxaz9ip passed DRIFT[]. Read actual game_runtime/thread-group lifecycle and tests; inspect rollback when groups begin then registrars partially fail, owner-thread discipline, join/end retry and retention. Production read-only. Add a narrowly justified missing behavioral case only if concrete gap identified; otherwise report precise reviewed invariants and risks rather than duplicating suite. Use real module/functions, no fabricated barrier results. Core CPU/dispatch/process files actively change under w38-exit-propagation: freeze current closure before test and report drift separately. No boot or new shutdown acceptance.

## w38-gameplay-loop (astra)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-gameplay-loop-r1`

Owned: docs/fleet/GAMEPLAY_LOOP_W38.md. Also own docs/fleet/status/w38-gameplay-loop.md and docs/fleet/outbox/w38-gameplay-loop.md.

Sole boot/canonical owner successor to terminal w36-combat-reload. Goal concrete bounded gameplay progress beyond one kill: using accepted frozen canonical7fcfcedf and seven overlays, w22 runtime closure, and complete XP33 full-state save, exercise another combat interaction and save/reload if feasible. Read w33-combat and w36-combat-reload status/verifiers first. Private read-only observer/input scripts under build/w38-gameplay-loop only. Never adopt mutable production runtime/exit/cine changes. No canonical edits needed: don't retranslate unless unavoidable and explicitly justified; preserve immutable inputs/seals. Require target identity, actual health/XP state and save independent parser evidence; no claims from pixels. Bound to at most three runs with explicit timeout. Report genuine blocker if no further interaction, retain authentic captures. Own boot tools only in ignored build, do not modify tracked shared boot files.

## w38-audio-activation-plan (astra)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-audio-activation-plan-r1`

Owned: docs/fleet/AUDIO_ACTIVATION_CONTRACT.md, tests/astra_wave38/audio_activation_contract_test.c. Also own docs/fleet/status/w38-audio-activation-plan.md and docs/fleet/outbox/w38-audio-activation-plan.md.

Resolve concrete remaining production audio integration requirements using actual game_audio_binding, mixer, DSOUND verified ordinal contracts and current app/runtime ownership. Production read-only: identify exact install/retain/close ownership seams and real import union ordering. Build a bounded composition test if an actual untested integration boundary is identified, using real modules and authored PCM. No repeat existing async/session suites solely for activity. Explicitly prevent current core-exit changes being treated as completed quiescence. Output actionable file/function change plan with any remaining blockers, not a broad redesign; no production sound claim.

## w38-frame-ci (flash)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-frame-ci-r1`

Owned: .github/workflows/ci.yml, tests/astra_wave35/test_ci_media_lanes.py. Also own docs/fleet/status/w38-frame-ci.md and docs/fleet/outbox/w38-frame-ci.md.

Successor terminal w35 CI owner. Wire completed dependency-free test-cine-frame-copy and test-cine-frame-session into appropriate existing synthetic CI lane, preserving sanitizer policy, media dependency preflight and incomplete semantics. Read w36-build-frame-lanes outbox and existing CI contract tests. Root GCC normal/sanitizer frame targets pass. Avoid broad CI redesign. Run both existing 16-test CI lane contract and updated media tests; no remote Actions claims.

## w38-runtime-build (flash)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-runtime-build-r1`

Owned: Makefile, tools/check_all.sh, docs/BUILD.md, docs/fleet/FLEET_STATUS.md. Also own docs/fleet/status/w38-runtime-build.md and docs/fleet/outbox/w38-runtime-build.md.

Successor terminal w36-build-frame-lanes. Register completed game_runtime_prepare_test with exact real runtime sources and linker wrappers in w37 status/verify.py, normal and sanitizer targets. Preserve 14 real registrars and four new group/join/unmap wrappers. Tests currently untracked source may need full link set; do not guess. Root baseline GCC/Clang passes. Coordinate source closure by freezing source snapshot; w38 exit owner mutates CPU/dispatch/process, so no global aggregate this round and no claim current whole tree green. Focused target proof and check_all discovery only, existing frame/media semantics retained. Document target registration and exact pending aggregate.

## w38-reload-evidence (flash)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-reload-evidence-r1`

Owned: docs/fleet/COMBAT_RELOAD_EVIDENCE.md, tests/astra_wave38/test_combat_reload_evidence.py. Also own docs/fleet/status/w38-reload-evidence.md and docs/fleet/outbox/w38-reload-evidence.md.

Package root-verified w36 reload proof as concise evidence reference plus portable read-only integrity check only if needed to avoid relying on ignored helper. Root verified 620 seal artifacts, seven exact captures, live XP33 at762/822/843, 985 save XP33 preserved, registry9, 12/12 GCC/Clang parses, ExitProcess0 unresolved0. Read actual manifest structures/status; never fabricate paths/hashes or regenerate seals. No gameplay re-run or private-byte tracked copies. Distinguish manifest integrity from parser behavioral verification. Preserve scope one kill/reload not campaign.

## w38-commit-dependencies (flash)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-commit-dependencies-r1`

Owned: docs/fleet/COMMIT_DEPENDENCIES_W38.md. Also own docs/fleet/status/w38-commit-dependencies.md and docs/fleet/outbox/w38-commit-dependencies.md.

Read-only concrete integration inventory for root commits. Identify minimal dependency-closed groups among terminal w35 thread membership, w37 runtime adoption, w36 frame build and media routing, using current git HEAD vs working tree. Confirm exact untracked/tracked ownership and whether each group requires inherited dirty files. No git writes, no editing implementation or other indexes. Inspect active wave37/38 ownership and mark changing groups not commit-ready. Provide at most five useful groups with exact paths and bounded verification commands, no invented green check or opaque giant commit.

## w38-media-recipe (flash)

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave38-20261007-w38-media-recipe-r1`

Owned: tests/astra_wave38/test_frame_make_recipes.py, docs/fleet/FRAME_MAKE_RECIPES.md. Also own docs/fleet/status/w38-media-recipe.md and docs/fleet/outbox/w38-media-recipe.md.

Verify newly registered cine frame-copy/session Make recipes work from a source-only curated closure without priv/build helpers. Use completed current targets, real sources and authored tests in unique temporary build. Makefile owned w38-runtime-build read-only; test narrow dependency closure, avoid duplicate pixel tests. Record portable invocation, input file list and absence of FFmpeg/SDL/private dependency. No global aggregate, no whole HEAD clean-source claim. One compiler sufficient; no tests that just mirror exact Makefile text.

