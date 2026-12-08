# Fleet wave 31

Existingactiveowners retainpaths. w30-gameplay-next soleboot/canonical, w29buildregister buildrules,w28identityrepair CMake. Cine rate ownsdecoderfiles; bridge ownsnewmodule andfreezesAPI.

## w31-cine-rate (astra)

Owned: platform/host/cine.h, platform/host/cine_ffmpeg.c, tests/astra_wave31/cine_rate_test.c, docs/fleet/CINE_RATE.md

Mission: Successor decoderowner after terminalw28metadata. Establish exactrational rate provenance for supportedBinkversion from localbinary/demuxer evidence, notguessedfps. Extend Bink-onlymetadata query with explicitrate validity ifverified; preservecount/mode/API behavior and failureunknown reset. Validatezero/overflow/truncated/unsupported and realstream clockduration consistency without claimingvendoraudiosync. Read CINE_METADATA_ABI/CINE_FRAME_ABI, currentquery source. Oneboundedrealdecode onlyifneeded, no playbackactivation.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-cine-rate-r1`

## w31-cine-bridge (astra)

Owned: platform/host/cine_decoder_bridge.c, platform/host/cine_decoder_bridge.h, tests/astra_wave31/cine_decoder_bridge_test.c, docs/fleet/CINE_DECODER_BRIDGE.md

Mission: Implement NEW opt-in bridge from existingreal d2r_cine decoder output to completedcine_frame_session/copy helper. Freezeexistingdecoder API; require rationalrate as explicitverifiedcallerinput untilactivew31cineratequeryavailable, don'teditcine.h/ffmpeg orguessrate. Framecache retaineduntilnextdecode, idempotentdecodecurrent, cleanEOF/errorseparation, sequentialframes onlyunsupportedseekrejected. Prove boundedrealmedia decode->framecopy exactchannels/zeroalpha andcounts with realbindingmetadata whereavailable; authoredfailurecleanup too. No Bink importregistration/guestfieldwrites/boot or sound parityclaim; actualdecoder pixelsare inputcontract notvendorcolorimetryproof.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-cine-bridge-r1`

## w31-audio-async (astra)

Owned: tests/astra_wave31/audio_async_lifecycle_test.c, docs/fleet/AUDIO_ASYNC_LIFECYCLE.md

Mission: Close w29audiocomposition synchronousonlygap. Use actualSDLdummy streamingbackend and realaudio/mixer/sessionhooks to exercise callbackrunning duringstop/join and arena teardown, deterministicbarriers wherepossible. Track callbackquiescence/outputclose exactlyonce, no callbackafterarena release. No runtimefix unlessownedproposal; allproductionreadonly. Avoid timing-onlytests and realdeviceclaims. Freezeclosure, GCCClangsan bounded. Identify actualapp integrationrequirements, preserveCOM/ordinalgates.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-audio-async-r1`

## w31-apple-controls (astra)

Owned: platform/apple/apple_controls.c, platform/apple/apple_controls.h, tests/astra_wave31/apple_controls_test.c, docs/fleet/APPLE_CONTROLS.md

Mission: Inspect nativeApplecontrols-to-host input scaling/touch mapping and compare verifiedSDLedgefix. Read existingtests and actualpublicAPI first. Fix concrete demonstrated boundary/focus/touch-release issue only iffound in ownedapple_controls files; avoid speculativeUIredesign. Authored touchcancel,multitouchownership,resize/coordinate tests that fitactual API, meaningfulnegativecontrol. No Swift/Figma/deviceclaim, LinuxC verification only, no CMake/app/session/inputbridge otherfiles. Ifalreadycorrect reportprecise coverage instead of gratuitouschanges.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-apple-controls-r1`

## w31-product-cleanup (astra)

Owned: tests/astra_wave31/product_cleanup_contract_test.c, docs/fleet/PRODUCT_CLEANUP_CONTRACT.md

Mission: Review actual product app/session callbacks read-only vs proven synthetic explicitdispatchcleanup. Read w25dispatch/session and w26memoryreview; identify actualstart/stop ownership for producers,guestchildren,TEB,adapters,dispatch,arena. Build authored integration againstactual publicproductfunctions ifavailable with controllablecallbacks, otherwise narrow source-backedexactmissingcallsite proposal. No new fakecleanup wrapper or claiming restart. Runtime/app/bootreadonly; solew30gameplay ownsboot. Focus oneconcrete unresolvedintegration, notrepeat16lifetimefixture.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-product-cleanup-r1`

## w31-fixture-extension (flash)

Owned: tools/run_fleet_fixture.py, tests/astra_wave26/test_run_fleet_fixture.py, docs/fleet/FOCUSED_FIXTURES.md

Mission: Extend terminalw26allowlisted portablefixture runner with completedcine-frame-copy and cine-frame-session using exactreadylinksets; add expectednegative dispatch removal mode only ifcleanlylabelledexpectedfailure. Readsourceexistingtests, preservefixedargv/no-shell, dependencydistinction/frozeninputs. Rununit19+meaningfulnew and one lowcostcinefixture sanitizer. NoMakefile/CI changes activebuildowner. Don'tduplicateallmedia tests.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-fixture-extension-r1`

## w31-headers-next (flash)

Owned: tests/astra_wave21/public_header_verify.py, docs/fleet/PUBLIC_HEADER_VERIFICATION.md

Mission: Successor publicchecker after completedw25failclosed. Add scopedchecks for nowstablepublic d2s_initial.h,game_audio_binding.h,cine_frame_copy.h (NOT activecine.h/sessionbridgeheaders), read each intendedC++contract. PreservehardFAILmissingimpl/compile, optionaldependenciesexplicit. RealC++link tests onlysupported documentednoinputfunctions; noheaderedits unlessproposal. UseexactCclosures notstubs, GCCClang, missing-sourcesnegativecontrols. NoCMake/Makefile/runtimechanges.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-headers-next-r1`

## w31-milestone-doc (flash)

Owned: docs/fleet/VERIFIED_MILESTONES.md

Mission: Create concise evidence-backed milestone document from ROOTverified status: worldmovementNPC,980savefullparserroundtrip, twofullstateregistryreloadcycles,103PASS2INCOMPLETE frozenaggregate,scaledinputfix,cinemetadata/pixel/sessionhelpers. Explicit notyetcombat/device/audio/cineproduction, no percentageguess. Link exactimmutableevidence/screenshotpaths and fullstateregistrylimit nowresolved; strictguestexit remainsfalse. Distinguish current source editsfromacceptedbootclosure and notcommitted. No generatedacceptanceindex or gallery duplication; this is human milestone narrative. Validate linkslightonly.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-milestone-doc-r1`


## w31-town-exit (astra)

Soleboot/canonical successor to terminalw30gameplay-next. Verify room/level transition on bounded exitroute; preserveacceptedclosure,seals,fullstate.

Task: `node:delegated-task:command%3Amcp%3A76b5e0cd-9f19-479b-88df-6b7f5a416d83%3Adelegate-task%3Awave31-20261007-w31-town-exit-r1`
