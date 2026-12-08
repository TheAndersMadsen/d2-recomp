# Fleet wave 41

Nine new workers (five Astra, four GLM 5.3 Flash). Continuing w40 focused registration/Makefile, milestones, gallery, runtime recipe and w39 provider headers. Root owns integration. Sole boot owner w41-targeted-gameplay uses accepted frozen gameplay only. Winshim worker binding and build certificate assembly are opt-in; no activation or global aggregate. Production pixel behavior unchanged by documentation task.

## w41-worker-stop-binding (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-worker-stop-binding-r1`

Owned: runtime/src/winshim.c, runtime/include/d2r/winshim.h, tests/astra_wave41/worker_stop_binding_test.c, docs/fleet/WORKER_STOP_BINDING.md; own docs/fleet/status/w41-worker-stop-binding.md and docs/fleet/outbox/w41-worker-stop-binding.md.

Implement explicit opt-in session stop binding for admitted guest worker CPUs. Read COOPERATIVE_EXIT, THREAD_MEMBERSHIP, actual d2r_thread_entry_hook/trampoline. Preserve legacy unbound behavior. Establish capability-checked configuration/lifetime shared state before worker entry, consume STOPPED at native boundary without ExitThread/pthread_exit bypassing cleanup, prevent new stopped admission; child-issued exit reaches shared session. Keep real group membership/join cleanup and retain resources for blocked workers. No default certification of CreateThread or false all-threads-stopped flag. Use authored real CreateThread workers and exact CPU/TEB cleanup, race/retry tests. No real game retranslation/boot. Other core files read-only; cross-file needs propose rather than silent edit.

## w41-certificate-assembly (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-certificate-assembly-r1`

Owned: tools/recomp/build_game.py, tests/astra_wave41/test_cooperative_certificates.py, docs/fleet/COOPERATIVE_CERTIFICATES.md; own docs/fleet/status/w41-certificate-assembly.md and docs/fleet/outbox/w41-certificate-assembly.md.

Implement opt-in build-time collection/validation of completed lifter's versioned cooperative certificates. Read actual core/lifter contracts and existing build_game generation. Require complete generated target coverage and explicitly audited native override declarations, fail closed on old/missing/duplicate/mismatched certificates; preserve legacy default. Do not certify legacy accepted canonical, relax CALLOTHER/LOCK rejection, or mark USER32/CRT globallysafe from subset tests. Test authored small translation/build catalogue through real APIs. No private real game export/retranslation. Provide exact launch owner inputs and unresolved certificate requirements.

## w41-packed-presentation (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-packed-presentation-r1`

Owned: platform/host/cine_packed_present.c, platform/host/cine_packed_present.h, tests/astra_wave41/cine_packed_present_test.c, docs/fleet/CINE_PACKED_PRESENT.md; own docs/fleet/status/w41-packed-presentation.md and docs/fleet/outbox/w41-packed-presentation.md.

Implement isolated packed cinematic presentation adapter from current cine_graphics_lock/owner scope to existing video backend ModeA. First inspect backend API; never reinterpret indexed framebuffer as packed. Explicit BGR0/RGB0 -> d2r_rgba_pack opaque alpha conversion, validated pitch/capacity, preserve scope pin only while copying to host-owned buffer then backend upload/present outside pin. Use actual owner and real video mock/SDL dummy if supported. Fail unsupported backend modes. Existing renderer/video header files readonly; document contradictory endian comment rather thantrustit. No actual Glide route or live activation claim; meaningful pixels/guards/resize/teardown tests.

## w41-session-independent-review (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-session-independent-review-r1`

Owned: tests/astra_wave41/runtime_session_review_test.c, docs/fleet/RUNTIME_SESSION_REVIEW.md; own docs/fleet/status/w41-session-independent-review.md and docs/fleet/outbox/w41-session-independent-review.md.

Independent review of completed game_runtime_session + apple_session composition. Root fresh run-scpflben GCCClangsan zero drift incl dispatcher racefix. Production readonly. Focus ownership transfer failures, failed startup, partial successful media cleanup, retry exactlyonce, wrong thread and native producer admission semantics. Reproduce concrete defects with real components if found; no redundant giant suite foractivity. Current winshim workerbinding active: freeze pre-change closure and reportdrift. Require honest external hook preconditions; don't misreport documented caller responsibilities as implementation bug.

## w41-targeted-gameplay (astra)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-targeted-gameplay-r1`

Owned: docs/fleet/GAMEPLAY_TARGET_W41.md; own docs/fleet/status/w41-targeted-gameplay.md and docs/fleet/outbox/w41-targeted-gameplay.md.

Sole boot owner successor terminalw38gameplay. Goal acquire active hostile target through ordinary input before attacking, using accepted canonical7fcfcedf sevenoverlays w22runtime and complete savedXP33 state. w38 route2 reachedBloodMoor but selectioninactive; HP55->50 saved12921 reloaded, nosecondhit. Read w33combat/w36reload/w38gameplay evidence first. Private build/w41-targeted-gameplay scripts only, no trackedboot/core edits, readonly observers, no guestmemory injection. Atmost3 sequentialbounded180s runs. Reuse measuredtile/screenstate but verify active selection+sameunit identity beforeattack; saveXP+health independentparsing. Preserveseals; no adoption mutablecore/media. Recordreal captures, failurehonestly if no active target. No arbitrary automated endlesssearch.

## w41-exit-scope-docs (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-exit-scope-docs-r1`

Owned: docs/fleet/COOPERATIVE_EXIT.md, docs/fleet/PROCESS_EXIT_BOUNDARY.md; own docs/fleet/status/w41-exit-scope-docs.md and docs/fleet/outbox/w41-exit-scope-docs.md.

Update stale core docs after root verified w40 USER32 11normal/11stopped/11legacy+2288checks, CRT6normal12stop+378011cases, dispatcher coldcache racefixed rootTSan frozen-irunkt35, lifecycle compositionfresh run-scpflben. Preserve historical evidence and all outstanding productionworker/certificate/LOCK/app blockers; new activewave41 doesn'tcountdone. No source/header edits, no completionpercentage. Read exact reports, no inventedproof; checklinks.

## w41-composition-portable (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-composition-portable-r1`

Owned: tests/astra_wave41/test_runtime_session_recipe.py, docs/fleet/RUNTIME_SESSION_RECIPE.md; own docs/fleet/status/w41-composition-portable.md and docs/fleet/outbox/w41-composition-portable.md.

Publish portable source-only exact runner/recipe for completed game_runtime_session test using real modules SDL3 and three wrappers in run-scpflben closure, without ignoredverifyhelper. Onecompilerfreeze optional bounded run. Fail truthfully onmissingSDL, explicitdeps, no privateassets. Avoid tautological doc tests or repeat fullmatrix; deliver runnablecommand and meaningfulmissingdependency behavior. Activeworkerbinding means driftlabel needed; never claimHEAD.

## w41-exit-ci (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-exit-ci-r1`

Owned: .github/workflows/ci.yml, tests/astra_wave41/test_exit_ci.py; own docs/fleet/status/w41-exit-ci.md and docs/fleet/outbox/w41-exit-ci.md.

Wire stable source-authored tests/astra_wave38/test_cooperative_exit.py into an appropriate existingCI Pythonlane once, honoring internalGCCClang serialization and no priv dependency. Preserve media/frame/cinecaller lanes and existing16+28CIcontracts. Do not accidentallyrun dualcompiler suite again percompiler Make target (coordinate w40-focused-registration outbox). No Makefileedits or remoteActionsclaim. Small meaningful placement/failure propagation check ifneeded; no brittlewholefilepins.

## w41-pixel-contract-doc (flash)

Task: `node:delegated-task:command%3Amcp%3A782cf654-e3c8-4499-88d1-43cb05183cb8%3Adelegate-task%3Awave41-20261007-w41-pixel-contract-doc-r1`

Owned: runtime/include/d2r/video_driver.h, tests/astra_wave41/video_pixel_contract_test.c, docs/fleet/VIDEO_PIXEL_CONTRACT.md; own docs/fleet/status/w41-pixel-contract-doc.md and docs/fleet/outbox/w41-pixel-contract-doc.md.

Resolve documented contradictory endian comment: d2r_rgba_pack value0xAABBGGRR has LE R,G,B,A bytes, headerclaimsBGRA. Inspect actual backends before commentfix, document exactvaluevsbyteformat relationship, no behavior/ABI change. Add tiny boundary test only if needed proving channel bytes andaccessors with distinct values; do not claimGPUparity or editbackend. Coordinate w41packedpresentation via outbox with findings. Headers owneractive reads only this existingheader; scopedcommentchange explicit.

