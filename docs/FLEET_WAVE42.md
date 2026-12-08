# Fleet wave 42

## w42-build-integration (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-build-integration-r1`

Owned: Makefile, tools/check_all.sh, docs/BUILD.md, docs/fleet/FLEET_STATUS.md; own status/outbox.

Successor terminal w40-focused-registration. Read its status/outbox and w41-exit-ci report. W40 added exactly-once cooperative gate + surface owner lanes + DEPS_crt_native cpu.c; all focused tests green, no full check_all aggregate. Implement deferred w40 USER32 fixture target(s) using exact outbox closure, preserve single_pass and prior lanes, update roster attribution through wave42. Coordinate w42-registration-delta proposals. Freeze source and run one bounded focused verification, then ONE serial aggregate against frozen closure only if dependencies complete; do not run mutable global compilation or boot. Report failures/incomplete honestly; do not change tests to hide them. Own Makefile/check_all now previous owner terminal.

## w42-census-update (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-census-update-r1`

Owned: tools/check_test_registration.py, tests/astra_wave42/test_registration_delta.py, docs/fleet/REGISTRATION_CENSUS_W42.md; own status/outbox.

Successor census maintenance. Read w40-focused-registration and w41-exit-ci completed reports. Add completed cooperative-exit and surface-owner tests to curated census using existing parser, observe ci=yes for cooperative gate; keep unknown/manual gaps honest. Run existing census regressions plus focused new entries; do not claim planned wave42 builds are registered. Production tests/Makefile/CI read-only. No global aggregate or unnecessary docs snapshot tests.

## w42-worker-binding-review (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-worker-binding-review-r1`

Owned: tests/astra_wave42/worker_binding_review_test.c, docs/fleet/WORKER_BINDING_REVIEW.md; own status/outbox.

Independent review completed w41 winshim stop binding (winshim.c/h read-only), seven worker modes prior GCC/Clang/san green. w42-worker-dispatch actively implements production adapter so freeze current core read-only and don't duplicate its adapter implementation. Focus copied callback/session lifetime, admission races, closed handle membership, suspended worker ownership, cleanup retry and incorrect outcome rejection. Reproduce concrete defects with real winshim groups not mocks; avoid rerunning giant inherited suites. Distinguish known documented stop-not-wakeup obligation from bug. Exact actionable findings to root; no blanket certification.


Twelve new workers: six Astra, six GLM 5.3 Flash. Root owns integration; w41-targeted-gameplay remains sole boot owner. Only w42-build-integration may run a frozen aggregate. No automatic production activation. W40 Makefile owner and w41 CI/docs owners are now terminal; w42-build-integration inherits Makefile/check_all ownership.

## w42-worker-dispatch (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-worker-dispatch-r1`

Owned: runtime/src/dispatch.c, runtime/include/d2r/dispatch.h, tests/astra_wave42/worker_dispatch_test.c, docs/fleet/WORKER_DISPATCH.md; own status/outbox.

Implement production opt-in dispatcher adapter requested by docs/fleet/outbox/w41-worker-stop-binding.md. Preserve root cold-cache lock recheck racefix and all inherited changes. New winshim binding is completed; use actual CPU session bind, d2r_call_guest_ex explicit RETURNED/STOPPED, normal CPU/TEB restoration/free, atomic exit-code query. Preserve standalone winshim and legacy hook. Test actual real CreateThread+dispatch with authored certified targets and stop/join/cleanup. Do not globally certify CreateThread or activate game. Only dispatch production files owned; winshim readonly. Original w41 mission was shared session worker binding; seven real worker modes passed but authored adapter was not production. Resolve that precise missing link.

## w42-certificate-review (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-certificate-review-r1`

Owned: tests/astra_wave42/test_certificate_review.py, docs/fleet/CERTIFICATE_REVIEW_W42.md; own status/outbox.

Independent review of completed w41 tools/recomp/build_game.py opt-in certificate assembly. Production readonly. Read COOPERATIVE_CERTIFICATES and test actual malformed/missing/duplicate/native-audit coverage and emitted linked catalogue through real build/lifter APIs; ensure certificates cannot silently certify unreviewed override paths. Prior w41 5 GCC+Clang tests and26 builder tests green, no independent review yet. Reproduce concrete defects; no real binary translation or giant redundant suite. Report exact minimal fixes to owner/root.

## w42-cine-full-chain (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-cine-full-chain-r1`

Owned: tests/astra_wave42/cine_full_chain_test.c, docs/fleet/CINE_FULL_CHAIN.md; own status/outbox.

Compose real cine binding/provider/decoder/frame-session/copy/graphics-lock/surface owner/packed-present/SDL dummy into one meaningful authored end-to-end host test. Existing pieces independently green: root w41 packed run-scgw6_0u exact3x2 SDL readback; w39 bridge real184frames. Exercise actual cinematic import dispatch where feasible then exact pixel channel output through presenter, unlock/stale-token refusal, cleanup. Prefer tiny authored decoder input for deterministic source-only baseline and optional real clip lane distinctly labeled. Production readonly. No live Glide routing, Apple, game activation or full movie parity claim. Deliver runnable source closure with bounded compiler execution.

## w42-memory-gate-review (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-memory-gate-review-r1`

Owned: tests/astra_wave42/surface_mutation_review_test.c, docs/fleet/SURFACE_MUTATION_REVIEW.md; own status/outbox.

Review actual cine_surface_owner gate/pin guarantees against all existing host arena mutation actors. Production readonly. Determine precise integration requirements to avoid unmap/protect/realloc racing borrowed cine surfaces; distinguish documented external obligations from bugs. Add deterministic real owner/address-space test only for uncovered meaningful guarantee or concrete reproduction. No exploit development; this is internal resource lifecycle integration. Supply exact callsites needing opt-in gate participation, bounded implementation plan, no blanket safe claim.

## w42-commit-closure (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-commit-closure-r1`

Owned: docs/fleet/COMMIT_CLOSURE_W42.md; own status/outbox.

Reduce outstanding integration debt: identify ONE substantial stable cinematic production dependency-closed commit group after w41. Read COMMIT_DEPENDENCIES_W38, current git diff/status, active wave42 ownership. No git writes or production edits. Freeze stable cine modules/headers, simulate post-commit tree with outside-group files from git show HEAD and group files from working tree; compile and test meaningful actual behavior, include required inherited dependencies honestly. Do not chase active dispatch/winshim/Makefile/CI or claim whole tree green. Deliver exact file list/hash and root commands sufficient for a concrete commit, or precise minimal missing dependency. One compiler at a time.

## w42-packed-recipe (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-packed-recipe-r1`

Owned: tests/astra_wave42/test_packed_present_recipe.py, docs/fleet/PACKED_PRESENT_RECIPE.md; own status/outbox.

Publish portable runnable recipe for completed w41 packed presentation test. Replace dependence on ignored build/w41-packed-presentation/verify.py with explicit tracked-source closure and optional SDL3 exact readback lane. Current source test already passes GCC/Clang/sanitizers and SDL dummy. One bounded gcc live run, unique output hash seal; explicit missing SDL dependency error/skip policy, no private assets or invented success. No Makefile/CI edits or tautological doc-pin test suite.

## w42-new-host-headers (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-new-host-headers-r1`

Owned: tests/astra_wave42/host_integration_headers_test.py, docs/fleet/HOST_INTEGRATION_HEADERS.md; own status/outbox.

Bounded C11/C++17 include AND real-C-object link smoke for newly completed cine_graphics_lock.h, cine_packed_present.h, game_runtime_session.h only. Do not duplicate active w39 provider header owner (binding/provider/surface owner); use its finished pattern read-only. Actual symbol references and dependencies, one serial compiler at a time, no full global matrix. No source/header behavior edits; report issues. Keep runnable from clean sources no ignored helpers/private assets; output explicit dependencies.

## w42-registration-delta (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-registration-delta-r1`

Owned: docs/fleet/REGISTRATION_DELTA_W42.md; own status/outbox.

Give active Makefile/CI owners an exact bounded registration delta for completed w40/w41 tests: real source closures, tests already registered vs absent, assets/dependencies and no duplicate dualcompiler executions. Read-only Makefile/check_all/CI; no edits to their owners' files. Run target listing/dry-run only, no aggregate. Propose minimal target groups in your outbox addressed w40-focused-registration and w41-exit-ci. Exclude runningwave42 tests and gameplay from claims. No doc tests needed.

## w42-media-teardown-check (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave42-20261007-w42-media-teardown-check-r1`

Owned: tests/astra_wave42/test_media_teardown_recipe.py, docs/fleet/MEDIA_TEARDOWN_RECIPE.md; own status/outbox.

Create source-only runnable bounded recipe for existing completed tests/astra_wave41/runtime_session_review_test.c using its actual frozen verifier closure, distinct from w41 composition-portable which owns original w40 fixture recipe. Check real partial media cleanup retry proof on current frozen source, one GCC compiler, explicit source drift vs reviewed snapshot and dependency failures. No source production changes, no rewrite of existing tests, no private assets/ignored helper runtime requirement. Report current winshim upgrades honestly.
