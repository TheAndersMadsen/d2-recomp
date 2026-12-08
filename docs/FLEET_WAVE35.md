# Fleet wave 35

Five additional workers. Thread-membership production ownership belongs to w35-thread-membership; exit-boundary review is read-only. Boot/canonical remains w33-combat-observation, new runtime module w33-runtime-prepare, build rules w34-build-media-lanes. Exact named status/outbox only; root alone commits.

## w35-thread-membership (astra)

Owned: runtime/src/winshim.c, runtime/include/d2r/winshim.h, tests/astra_wave35/thread_membership_test.c, docs/fleet/THREAD_MEMBERSHIP.md

Mission: Implement retained guest execution membership independent of guest handles, based on confirmed GUEST_THREAD_LIFETIME.md. Closing last handle must not erase live-child tracking. Add explicit opt-in admission-close and join-barrier API with exactlyone nativejoinowner, no selfjoin and no lifetime UAF. Preserve existing handle semantics and default game behavior; don't fake cooperative stop for blockedrunningchildren. Barrier can report busy/incomplete rather thanfreeinglivearena; no blindpthreadcancel or longjmp. Use deterministic realwinshim create/close/finish tests, race admission vsclose,normalreturn/ExitThread. w33runtimeprepare onlypreentrynewmodule remains separate: document newAPI for futureadoption not editit. Preserve inheritedwinshim fixes; targeted diff only. No boot/canonical or process exit hook edits; w33combatowner acceptedfrozenclosure staysunchanged. Rootconfirmedresetreturnedwithdetachedchildheldlive. GCCClangsan suitable bounded validation.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave35-20261007-w35-thread-membership-r1`

## w35-exit-boundary-design (astra)

Owned: docs/fleet/PROCESS_EXIT_BOUNDARY.md, tests/astra_wave35/exit_callback_lock_test.c

Mission: Resolve actual ExitProcess same-thread unwind feasibility with locks/dispatchcleanup. Production read-only; activew35threadmembership ownswinshim; w33runtimeprepare newmodule. Inspect existingprocess exit hook contract and USER32 ShowWindow/DestroyWindow locked guest callbacks. Use bounded authored isolated test againstrealexposedfunctions to show required unwind/lockcleanup behavior if feasible. Do not implement unsafe longjmp or broadgenericframework; give exact minimal production ownership/change proposal with supported exit paths and explicit remainingblockers. Avoid repeatdetachedchildfixture, this task is callbacklock/dispatchstate. No gameboots.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave35-20261007-w35-exit-boundary-design-r1`

## w35-owner-refresh (flash)

Owned: tools/fleet_owner_index.py, tests/astra_wave33/test_fleet_owner_index.py, docs/fleet/OWNER_INDEX.md

Mission: Successor terminalw33ownership25tests. Refresh explicit manifest for rootwaves34/35 and w33combat succession, replacing superseded exactowners notinferringrunningstatus fromdocs. Fix outdatedclaim w32bridge/build owners to w33combat/w34buildmedia. Incorporate ownw35ownership and no duplicate paths; oldtaskIDs provenance preserved. Modelsnapshot vsactualactive clearly. Newtests latesthandoffs. Use rosters exacttaskIDs; rootwriteswave35duringlaunch waitbrieflyifmissing ratherthaninventing. No toolpollingthreads/noeditsothersrosters/status.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave35-20261007-w35-owner-refresh-r1`

## w35-ci-media-preflight (flash)

Owned: .github/workflows/ci.yml, tests/astra_wave35/test_ci_media_lanes.py, docs/fleet/CI_MEDIA_LANES.md

Mission: Succeed completedw28 CIowner. Inspect existing CI dependencies/targets against neww34buildmedialanes. Wire only existingcompletedstable focused targets needed for cine-rate/audioasync when targetavailable and systemdependency installed; do not guessnames or add failingCIreferences to in-flighttarget. If stillpending, prepare and testexactpatch proposal thenreportremaining dependency, no installation. Preserve prior16CIcontractchecks and accepted eightnewsave/input/dispatch lanes ifnotwired. Bounded YAMLsourcecontract checks, local representativecommand whereavailable. No remoteActionsclaims, no Makefileedit/globalaggregate.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave35-20261007-w35-ci-media-preflight-r1`

## w35-source-only-smoke (flash)

Owned: tests/astra_wave35/test_source_only_smoke.py, docs/fleet/SOURCE_ONLY_SMOKE.md

Mission: Create lightweight explicit curated smoke recipe for available stdlib tooling from freshsourcewithout privategame: gameplayinput generator, ownershipindex synthetictests, savefixture runnerplanning. Read existingtestrecipes first and reuse commands, avoid redundant new Cfixtures. Verify specifiedsources staged from currentworktree with dependencies explicitlynotclaimingHEADcleancheckout; ensure missingprivateevidence distinguishedfromfailure and tools do not accidentallyscanpriv. No activeacceptance/gallerychecker mutation, noalltreecopyhundredsfiles/no treewideaggregate. Smallportable authored smoke test ifuseful and exactdependencymanifest toassistfreshcheckout integration.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave35-20261007-w35-source-only-smoke-r1`


