# Fleet wave 34

Seven additional workers. Existing owners retain paths. Boot/canonical: w33-combat-observation. New runtime module: w33-runtime-prepare. Build rules now w34-build-media-lanes. No git writes by workers; root integrates.

## w34-audio-contracts (astra)

Owned: metadata/win32-import-contracts.json, tests/astra_wave34/test_dsound_contracts.py, docs/fleet/DSOUND_CONTRACT_ACTIVATION.md

Mission: Implement exact DSOUND #1 stdcall3/12 and #2 stdcall2/8 production contract metadata based on completed w33-audio-catalogue bounded bundled DLL evidence and prior sealed guest callsites/SDK. Read GAME_AUDIO_EXPORT_EVIDENCE, GAME_AUDIO_IMPORT_ABI and catalogue first; inspect generator schema. Preserve provenance and explicit scope, no claim reference Windows loadedDLL verified. Generate contracts into private unique output and validate stackcleanup/return conventions using actual generator; don't edit generatedsharedarchives or boot registration. This task authorizes metadata integration only, no sound-enabled boot. Report precise remaining MIX registration/output steps to combat bootowner for later separate milestone.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave34-20261007-w34-audio-contracts-r1`

## w34-cine-playback-adapter (astra)

Owned: platform/host/cine_binding.c, platform/host/cine_binding.h, tests/astra_wave34/cine_playback_binding_test.c, docs/fleet/CINE_PLAYBACK_BINDING.md

Mission: Advance real decoderbridge into opt-in binding integration. Read audio_stub lifecycle API, cine_binding and frame_session/decoder_bridge; determine concrete minimal callbacks for frame decode/wait/copy/next under documented vendor call ABI. Implement within ownedbindingmodule only if actualcallbacksurface supports it; else produce exact minimal runtime extension proposal with authored binding integration, no fakeplaceholder. Keep metadata exactrate query, checkedguestcopy, bufferownership, rollback/idempotence and supportedflags explicit. Do not edit audio_stub/runtime, bridge, or auto-registerproduction imports. No boot activation, vendorcolorsync/audio parityclaim. Use realdecoded frame pipeline bounded and meaningful wrongorder/error regressions.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave34-20261007-w34-cine-playback-adapter-r1`

## w34-guest-thread-lifetime (astra)

Owned: docs/fleet/GUEST_THREAD_LIFETIME.md, tests/astra_wave34/guest_thread_lifetime_test.c

Mission: Resolve one concrete runtime startup blocker: actual CreateThread/_beginthreadex detached-handle lifetime and exit/join membership. Inspect winshim/kernelprocess and PRODUCT_RUNTIME_STARTUP. Production read-only to avoid w33runtimeprepare interference. Establish actual thread admission/handleclose/TEBcleanup behavior with deterministic authored barriers using real exposed functions ifpossible; no fakegroupimplementation. Propose exact implementation needed for guestwidequiescence and same-thread exitboundary, including locks preventing unsafe unwinds. Avoid broad repeated lifecycle tests; focus detached live child invisible to reset, prove or disprove. Never terminate sharedprocesses; tests isolated bounded.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave34-20261007-w34-guest-thread-lifetime-r1`

## w34-build-media-lanes (flash)

Owned: Makefile, tools/check_all.sh, docs/BUILD.md, docs/fleet/FLEET_STATUS.md

Mission: Succeed completedw32buildfinish as solebuildrules owner. Current frozenaggregate117PASS0FAIL4INCOMPLETE121rows rootrecounted, baseline105unchanged. Register completed cine-rate and audio-async focused lanes with exactpublished frozenlinksets and proper dependency skip semantics. Read optional requests statuses. Run focused GCCClang tests only, no fullaggregate whileotherworkactive unless genuineintegrationneed. Preserve expectednegativecontrols as expectedfail not failinglane; no fakeprivatefixtures. Do not include activegame_runtime module. Record live vsfrozen distinction; propose CI changes instead of editingCI.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave34-20261007-w34-build-media-lanes-r1`

## w34-acceptance-snapshot (flash)

Owned: tools/fleet_acceptance_index.py, tests/astra_wave29/test_fleet_acceptance_index.py, docs/fleet/ACCEPTANCE_INDEX.md

Mission: Successor terminalw32refresh. Replace old aggregate103-2 selection with explicitly rootverified new immutable snapshot build/privatebuild/aggregate/20261007T193307Z-cvv62sc3 117PASS0FAIL4INCOMPLETE121rows. Keep oldrecord historical ifappropriate, never rehashlivefiles to cleardrift. Input2091 lane integrated in new frozen snapshot; update status only anchoredactualrows+sourcehash. Cine/audio remainpending until rootacceptedfuturelane evidence, not READY. Rootcount105sharednostatuschanges16newrows. Smalltestupdates, keep deterministic7+ selections no totalpercentage.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave34-20261007-w34-acceptance-snapshot-r1`

## w34-gallery-bloodmoor (flash)

Owned: tools/fleet_progress_gallery.py, tests/test_fleet_progress_gallery.py, docs/fleet/PROGRESS_IMAGES.md

Mission: Successor terminalw32gallery42tests71captures. Add immutable w32bridgeexit successfulrun exit-route-f1rfnj5v as separate BloodMoor stage using existingadaptersfirst; verify exactlevel1->2 facts only fromowner evidence, allpreviousfailedroutes remainhistorical. Privategalleryoutput build/w34-gallery-bloodmoor unique, no oldoutputoverwrites. Actual PNG/PPM hashes, no fakeimages/no combatclaims. Root independently verified build/w32-bridge-exit/verify.py allseals,registry9/savechecks, exactsameplayer leveltransition. Avoid hugeinlineHTML task, justregenerableartifact.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave34-20261007-w34-gallery-bloodmoor-r1`

## w34-commit-closure-check (flash)

Owned: tests/astra_wave34/test_packaging_closure.py, docs/fleet/PACKAGING_CLOSURE_CHECK.md

Mission: Check immediately commit-ready independent gameplayinput generator package from INTEGRATION_PACKAGES_W32. Create temporarytree using exactproposedfiles+trackeddependencybase excludingactiveunrelatedfiles, run19gameplayplan tests, verifyall doc/CLIdependencies. Sourcechecker reads boot_probe schema so distinguish currentmodified vsHEADrequireddependency; report minimal actualclosure and inheriteddependencies. No gitwrites, staging, commits, or broadalltreecopyclaim. Buildreversibleprivateverificationhelper onlyifuseful; no productionedits. Root needs concrete provenpackage to commit, notanotherinventory list.

Task: `node:delegated-task:command%3Amcp%3Ac428b63a-f4fb-43f2-b61d-05bbc338fb50%3Adelegate-task%3Awave34-20261007-w34-commit-closure-check-r1`


