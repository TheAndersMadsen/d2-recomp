# Fleet wave 50 — 2026-10-08

Planned: 7 new Astra, 6 new GLM Flash; existing W49 character-create Astra continues. 14 workers total if all running. Root integrates verified commits. Single boot owner W49, single Makefile owner w50-media-register, single frozen aggregate owner w50-aggregate. No overlapping production ownership. Every lane owns its status/outbox and private build/w50-NAME. No git writes, nested agents, installs or schedules. Use one nice10compiler perlane except boundedaggregate2; privateoutputs, preserveinheritededits and freezehashes. For RE read installedghidra-analysis skill. Focusedchecks replacegenericfleetglobalgate.

## w50-audio-activation (astra, implementation)

Owned (corrected by root; successor W51_AUDIO_ACTIVATION_TASK.md): platform/host/boot_probe.c; tools/recomp/run_boot.py; tests/astra_wave50/audio_activation_test.c; tests/astra_wave50/audio_activation_recipe.py; docs/fleet/W50_AUDIO_ACTIVATION.md.

Integrate completed W48_AUDIO_COMPOSE game_media_session into a real opt-in boot_probe startup/teardown path at1478/1486/1518. Existing default mustremaincompatible,explicitnativeaudioflag/config only. Realproducerfence/resourcecallbacks,correctdispatchunion lifetime,checkedcleanup,childbarrier and outputowner. No unconditionalaudio orstubsuccess. FreezeinspectW48API; newtestmustexecuteactualproductionpath with authoredimage/hooks, notcopylogic. No guestboots thislane (w49soleowner usesfrozenprobe); report exactactivationcoverage nothardwareclaim. Ifessential lifecyclecapabilitymissing implementminimalgrounds orstopwithpreciseblockedpath, notfakecompletion.

## w50-audio-review (astra, review)

Owned: tests/astra_wave50/audio_review_test.c; docs/fleet/W50_AUDIO_REVIEW.md.

Independent review W48_AUDIO_COMPOSE plus new game_media_session.c/h READONLY. Re-run portable recipe, inspect state/lifetime,unioncleanup,partialregistration,producerfence order,missinghooks,ownerthread. Reproduceconcretedefects only, don'tmirrorimplementation. Reportaccept/blocking evidence; productionfixesproposalto root, noeditingboot_probe ownedactivation.

## w50-tbl-consumer (astra, implementation)

Owned: runtime/src/font_tbl.c; runtime/include/d2r/font_tbl.h; runtime/src/font_tbl_test.c; tests/astra_wave50/tbl_consumer_test.py; docs/fleet/W50_TBL_CONSUMER.md.

Integrate/test fixed TBL namedlookup atactualfont/language consumer boundary afterf743ae4. Read W48_TBL_LOOKUP/W47_TBL_HASH; rawreader24238namespass. Inspect currentcallers; fixactualmissingname/patchexpbaseprecedence ifconsumerAPI supports andgrounded. No speculativefulltranslationframework. Meaningful authoredpipeline +boundedfrozenrealtable integration, allsameactualAPI. tbl.c/hreadonly, preserve#N compatibility. No boots, broadextraction or 'gameplay fixed' claim.

## w50-excel-real (astra, research)

Owned: docs/fleet/W50_EXCEL_REAL.md; tests/astra_wave50/excel_real_pair_test.py.

Validate boundedpair ofreallinkedtables with retainedslot identities against existingoriginalcompileroracle/reference binaries aftera6d5c22. Read W47_EXCEL_LINKERS (3primitiveexact,sixauthoredsharedrecords); determine actualloaderownership boundaries. Existingexcelcompilec/h readonly; authorreproducer realpair onlywhen schemas grounded, no guessedexpectedbytes. GhidraskillbeforeRE; boundedexports/probesprivate; no36tableclaim. Deliverexactsuccess ormissingtype/lifetimeblocker suitablefornextimplementation.

## w50-x87-chain (astra, research)

Owned: docs/fleet/W50_X87_CHAIN.md; tests/astra_wave50/x87_chain_test.py.

Read W47_DIFFTEST_X87/W45_NONLEAF_TRIAGE. Original67a140FAILpreserved despiteconstant1modelpass; realcallee40b330/40b350 unknown. Validate callerobjectpreconditions andexecuteactualcallees in boundedoriginalx86chain, compareliftedwhenavailable. No redefiningcallersemantics bypin, comparatorchanges, wholeimageexport orrelift. Deriveprecise missingreturn/tag/stackfault issue. Ghidraskill required beforeRE. Allgamebytesprivate; authoredregressiononlytracked.

## w50-cine-installer (astra, implementation)

Owned: platform/host/game_cine_session.c; platform/host/game_cine_session.h; tests/astra_wave50/cine_install_test.c; tests/astra_wave50/cine_install_recipe.py; docs/fleet/W50_CINE_INSTALL.md.

T2 W47_MEDIA_NEXT: implement explicit hostinstaller lifecycle for existingcineprovider with mandatorytrustedresolver/surface/clockcallbacks. Determine andtest precedence againstbinkfailurestubs withouteditingruntimeadapters; ifAPIcannotexpresscorrectordering reportproposedminimalchange. Uninstallcallbacksbeforeproviderdestroy,retainborrowedresource lifetimes,no automaticbootactivation. Realproductioninstaller exercised byauthoredRAW2+IATfixture. Coordinate audioactivation onlyviaoutbox,no sharedfiles. No realmovie/hardwareclaims.

## w50-apple-audio (astra, implementation)

Owned: platform/apple/apple_session.c; platform/apple/apple_session.h; platform/apple/checks/session_audio_test.c; docs/fleet/W50_APPLE_AUDIO.md.

Resolve Appleoutputownership perW47_MEDIA_NEXT T3 withcompletedW48composition. Adoptbinding-owned adapter lifetime, Apple onlyborrows outputhooks/admission; avoidbothdirectshutdownandbindingclose. PreserveexternalAPI oraddexplicitmode andclearcontract, currentApplechecks pass. No app_main changes untilneededproposal; no Mac/iOS deviceclaims Linuxcan'tprove. Testrealapple_session with authoredhooks shutdownpending,exactonceclose,refuseddestroy; noboot/aggregate. Newportabletests/astra_wave50/apple_audio_recipe.py permitted. Do notmodifygame_media_session ownedreview/activationconsumers.

## w50-media-register (flash, implementation)

Owned: Makefile; tests/glm_wave50/media_registration_test.py; tests/glm_wave50/media_recipe.py; docs/fleet/W50_MEDIA_REGISTRATION.md.

SoleMakefileowner succeedsfinishedw47audio. Registercompleted W48game_media_session portable recipe, W47dt1recipe, W47headercheck, W47excel_linkertest and W47TBLportable authoredmode asfocusedtargets, reuse exactsourceclosures. PreserveexistingExcel/audiotargets; no othercine9targetscopeunlesstime. Run eachregisteredtarget once nice10uniqueoutputs withrequireddeps honestmissing. No aggregate,boot,productionedits. RealTBLmodeexplicitoptional notdefault.

## w50-aggregate (flash, test)

Owned: docs/fleet/W50_AGGREGATE.md.

Sole new aggregateowner. SnapshotcommittedHEAD and explicitlylisteduncommittedcandidate inputs inprivatebuild, freezehashes BEFORErunning, avoidbuild/game copies. Run bounded makepoc/test/runtime and relevantfocusednewpublictargets via frozen tree only, <=2compilersgloballythislane nice10, eachcommandtimeout300s andtotal600s. No relift/archivebuild/boot,privateassetssuitesoptionalmissingexplicit. Captureactualpassedfailedskips and exactclosure, notcurrentmutabletreegreen. Registrationowneractive changesnotadoptedmidrun. Diagnosefailuresreadonly/proposeownerrepair. Storage<=1GiBnew, pruneonlyownregenerableobjects keeplogs.

## w50-dcc-slice (flash, test)

Owned: docs/fleet/W50_DCC_SLICE.md.

Run repaired tools/dcc16_verify.py fromfa82142 in NEWprivateoutput build/w50-dcc-slice. Seed onlyschema2 W47legacy-probe-U5WtGd7v/state.json afterdriverchecks; never W44/W46legacy. max120sverification workers2, probe12, timeoutwholecommand150s, exactlyoneslice noautoloop. Reportexactlive/seeded/pending,mismatch,sourcefingerprintdrift, honestpartial. Decoder/toolreadonly. Preservealloldevidence. No rollout21kclaim. No othercompilation/sweep.

## w50-excel-header (flash, test)

Owned: tests/glm_wave47/public_header_test.py; docs/fleet/W50_EXCEL_HEADER.md.

Extendcommitted24checkpublic_header_test withfifthmodule excel_compile C11/C++17 realCobjectlink. Currenta6d5c22hascreate/free/compile_source_order linkerAPI. Test smallmeaningfulcreate-retaincompile/free C++consumer; noduplicatingwholefunctiontests. Keepprior4modulesbehavior, runserialnice10 frozenhashes. No production/Makefile edits. Existing W47headerreporthistoricalreadonly.

## w50-status-refresh (flash, general)

Owned: docs/fleet/VERIFIED_MILESTONES.md; docs/fleet/W50_STATUS.md.

Updateevidence-based milestones forrecentverifiedcommits and frozennewboot: W47menu, W48SelectHeroClass, w49charactercreationactive NOTdone. TBLactualC24238namespass f743ae4; x87explicitmodels58tests1a05cba originalFAILretained;PL2f85792a;DT18ea92af76missing;audioe8efe46registrationandW48composefixture notactivation;DCCschema2 only3files480frames verified14,402pending untilW50sliceterminal. Preservehistoricalacceptedw22closure separatefromfresh527cdcff. No%invention,noactivecountfromdocs,nooldclaimresurrection. Checklinks, docsonly no newtests.

## w50-tbl-portable-review (flash, review)

Owned: docs/fleet/W50_TBL_PORTABLE_REVIEW.md.

Independently rerun finished tests/glm_wave47/tbl_portable_test.py defaultand--real afterf743ae4, forcedmissingcorpus exit3. Inspect boundedfixturecoverage realrecordcount25491 vsolder25501: establish reason orreportdiscrepancy withouteditingproduction/test. No extraction, freeze hashes,inputdrift. Candidatefilesuncommittedrootneedsreadyclosure; proposalonly. NoMakefile,newtests,bootsoraggregate.

