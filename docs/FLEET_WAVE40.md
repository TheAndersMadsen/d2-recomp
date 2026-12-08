# Fleet wave 40

Nine new workers: five Astra, four GLM 5.3 Flash. Continuing w39 provider headers, caller CI, surface portable recipe; w38 commit inventory if still active. Root integrates. Core CPU/dispatch/lifter frozen for independent review; USER32 and CRT have distinct new implementation owners. No live activation or shared aggregate. No boot owner this wave; preserve accepted gameplay seals.

## w40-user32-exit (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-user32-exit-r1`

Owned: runtime/src/user32_adapters.c, runtime/src/user32shim.c, tests/astra_wave40/user32_cooperative_exit_test.c, docs/fleet/USER32_COOPERATIVE_EXIT.md; own docs/fleet/status/w40-user32-exit.md and docs/fleet/outbox/w40-user32-exit.md.

Implement opt-in cooperative stop propagation across actual USER32 callback boundaries, using completed COOPERATIVE_EXIT.md core. Audit every callback caller; refuse already stopped admission, consume explicit STOPPED result, always restore depth and release acquired recursive locks, prevent later callback/backend effects. Define safe terminal handling of partial DestroyWindow without additional guest calls. Preserve legacy behavior. Authored real USER32 tests for ShowWindow/DestroyWindow/nested callbacks, stop in callback callee, subsequent mutex acquisition and depth recovery. Core CPU/dispatch files read-only; no whole-session certification or live activation.

## w40-crt-exit (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-crt-exit-r1`

Owned: runtime/src/crt_native.c, tests/astra_wave40/crt_cooperative_exit_test.c, docs/fleet/CRT_COOPERATIVE_EXIT.md; own docs/fleet/status/w40-crt-exit.md and docs/fleet/outbox/w40-crt-exit.md.

Implement bounded native CRT callback stop handling per EXIT_PROPAGATION_IMPLEMENTATION.md and completed core API. BSEARCH comparator stop must prevent further comparisons, result interpretation and guest RET/EAX emulation, and avoid selecting lifted fallback. Audit other native replacements for guest callback sites. Preserve normal semantics, demonstrate actual CRT service composition with normal/stop canaries. Do not change lifter/core capability gate or enable all CRT without proof. Existing crt_native_test and meaningful new test.

## w40-graphics-publish (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-graphics-publish-r1`

Owned: platform/host/cine_graphics_lock.c, platform/host/cine_graphics_lock.h, tests/astra_wave40/cine_graphics_lock_test.c, docs/fleet/CINE_GRAPHICS_LOCK.md; own docs/fleet/status/w40-graphics-publish.md and docs/fleet/outbox/w40-graphics-publish.md.

Implement the smallest native allocation/lock-publication slice exactly in GRAPHICS_LOCK_INTEGRATION.md using real cine_surface_owner and completed provider bridge. Dedicated explicit allocator range; real token; scoped validate entire guest record and no pixel overlap before writes, publish only established +4 base/+8 pitch, rollback and clear token on failure. No invented Glide fields/compatibility. Add release/resize/stale/context/publication failure tests and real provider composition where useful. No dynamic module activation, indexed renderer modifications, or production playback claim. Owned new files only.

## w40-session-runtime-compose (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-session-runtime-compose-r1`

Owned: platform/host/game_runtime_session.c, platform/host/game_runtime_session.h, tests/astra_wave40/game_runtime_session_test.c, docs/fleet/GAME_RUNTIME_SESSION.md; own docs/fleet/status/w40-session-runtime-compose.md and docs/fleet/outbox/w40-session-runtime-compose.md.

Compose completed game_runtime quiesce with Apple session opt-in completion fence in isolated reusable host owner adapter. Read AUDIO_ACTIVATION_CONTRACT and APPLE_COMPLETION_FENCE. Use actual game_runtime and session APIs; explicit same owner thread, primary join before child barrier, media release before runtime retire/arena release/destroy. BUSY/error retain and retry, no fake boolean quiescence, non-group callback completion explicit prerequisite. Do not wire app_main or open Apple launch gate. New module only; meaningful real composition test. Avoid inventing start API that bypasses unresolved cooperative capability/worker binding.

## w40-exit-independent-review (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-exit-independent-review-r1`

Owned: tests/astra_wave40/test_exit_independent.py, docs/fleet/EXIT_INDEPENDENT_REVIEW.md; own docs/fleet/status/w40-exit-independent-review.md and docs/fleet/outbox/w40-exit-independent-review.md.

Independent review of completed w38 cooperative core. Root fresh frozen-g_nstidj passed12normal12stop and legacy tests. Production read-only. Examine first-writer publication, nested saved CPU/ESP, resolver RET suppression, old-object capability rejection and generated guards. Seek actual omitted path or concurrency defect, author targeted reproduction only when justified. USER32/CRT modifications active separate owners; freeze core inputs and avoid conflating their known exclusions with newly found bugs. No full game build, no green based solely existingtest rerun. Report prioritized findings.

## w40-focused-registration (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-focused-registration-r1`

Owned: Makefile, tools/check_all.sh, docs/BUILD.md, docs/fleet/FLEET_STATUS.md; own docs/fleet/status/w40-focused-registration.md and docs/fleet/outbox/w40-focused-registration.md.

Successor terminal w38-runtime-build. Register stable cooperative-exit Python gate once (it internally GCC/Clang) with no duplicate aggregate execution if feasible; add dependency-free surface owner test normal/sanitizer exact sources and wrapper. Preserve all existing recipes and skip semantics. No global aggregate as USER32/CRT active; unique frozen focused target proof. Coordinate census via outbox, don't edit checker. Existing runtime targets root pass after w39 quiesce. Do not invent media activation.

## w40-milestone-refresh (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-milestone-refresh-r1`

Owned: docs/fleet/VERIFIED_MILESTONES.md; own docs/fleet/status/w40-milestone-refresh.md and docs/fleet/outbox/w40-milestone-refresh.md.

Refresh evidence narrative through completed w39 from actual status docs/root evidence. Root verified damaged HP55->53->50 and saved fractional12921 reload/resave, no second outgoing hit/XP; core12zero-continuation stops scoped; cine provider+surface184frames; Apple fence fixture notdevice. Root gave user rough25%judgment towardrelease, not metric: retain evidence-only doc no fabricatedpercent. Fix stale ownership headers/wave references and no-import-routing claims while retaining production inactive. No code/boot/generation. Verify links.

## w40-gallery-reload (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-gallery-reload-r1`

Owned: tools/fleet_progress_gallery.py, tests/test_fleet_progress_gallery.py, docs/fleet/PROGRESS_IMAGES.md; own docs/fleet/status/w40-gallery-reload.md and docs/fleet/outbox/w40-gallery-reload.md.

Successor terminal w37 gallery51tests118captures. Add distinct w36 XP33 reload and w38 damaged-state reload stages through existing adapters with sealed owner records, authentic images. Root accepted w36 verify and w38 verify, seven w36 captures and w38 run3 seven. Never infer HP from pixels; distinguish saved fractional12921 from observed12800 and no second kill. Preserve historical no-reload scopes. No seal mutation/reboots/image generation; avoid expanding schema if existing run-log adapter sufficient. Unique build output.

## w40-runtime-recipe-update (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave40-20261007-w40-runtime-recipe-update-r1`

Owned: tests/astra_wave37/test_runtime_prepare_recipe.py, docs/fleet/RUNTIME_PREPARE_RECIPE.md; own docs/fleet/status/w40-runtime-recipe-update.md and docs/fleet/outbox/w40-runtime-recipe-update.md.

Successor terminal historical recipe. Update portable current runtime recipe for completed w37group/w39quiesce and registered Make targets with24wraps, preserving historical snapshots. Old20wrap worktree command fails link; publish correct current command/source closure and historical difference. Current USER32/core dependencies may drift; freeze then label worktree evidence precisely. One compiler, no global matrix. Root accepted verify-03bjpbxk GCCClangsan after quiesce. Do not claim committed HEAD because files remain dirty/untracked.

