# Fleet wave 47 — 2026-10-08

Root integrates. 7 new Astra and 6 new GLM Flash workers, plus existing Astra dcc16-provenance: 14 planned workers. Status comes from task_status, not this roster. No aggregate owner this wave. Only boot-assets may run at most two bounded guest diagnostics. audio-registration exclusively owns Makefile. All agents preserve inherited edits; no git writes, nested agents, schedules, installs, shared build outputs, or whole-project acceptance claims. Each also owns its own status/outbox and private build/w47-NAME. Research using binaries must read ghidra-analysis skill. One nice-10 compiler per agent; focused tests replace global fleet gate for this wave.

Existing w47-dcc16-provenance owns tools/dcc16_verify.py, tests/glm_wave46/dcc16_verify_test.py, W46_DCC16.md and W47_DCC16_PROVENANCE.md. Task ID: node:delegated-task:command%3Amcp%3A76d06c94-a17c-4c51-aa43-90a8fca31fae%3Adelegate-task%3Awave47-20261008-w47-dcc16-provenance-r1

## w47-boot-assets (astra, research)

Owned: docs/fleet/W47_BOOT_ASSETS.md.

Own only report/status/outbox/private build. Sole boot owner this wave. Read W45_ARCHIVE_RECOVERY.md and frozen entry-diagnostic-EVh5SJ reports/paths. Fresh archive 527cdcff differs acceptedarchive; root entry reached mpq_load,24449imports,guest-exit,0frames,69failedpath/registry requests. Determine actual exit cause and configure proper asset/registry environment from user's existing install in fresh private sandbox. At most TWO 180s boot diagnostics using recovered frozen archive/runtime, no shared archive changes or rebuild. Preserve source/input hashes and all old runs, <=2GiB extra disk, use existing assets by reference/reflink. No arbitrary stub success, bypass or canonical acceptance promotion. Report exact next blocker and captures only if real.

## w47-boot-runner (astra, implementation)

Owned: tools/recomp/run_boot.py; tests/astra_wave47/boot_dependencies_test.py; docs/fleet/W47_BOOT_RUNNER.md.

Fix default runner link dependencies identified in W45_ARCHIVE_RECOVERY: font_raster.c,font_tbl.c,dc6.c,tbl.c currently need --extra-src. Add correct dependency closure with focused missing-dependency/duplicate-extra coverage preserving prior code. No guest boots, archive writes or aggregate. Boot owner uses frozen runner so independent.

## w47-tbl-hash (astra, research)

Owned: docs/fleet/W47_TBL_HASH.md.

Recover true TBL named lookup/hash behavior using installed ghidra-analysis skill/existing exports and bounded original-engine authored probes. Read W45_TBL_VERIFY.md and TBL_REAL_VERIFY.md: everyrecordmatches but24238namedkeys0hits;sdbmrefuted. Stored hash<tablesize universal claim refuted patchstringrecord959. Production tbl.c/h READONLY. Supply independently grounded algorithm/ABI/test vectors/facts, never copied proprietary source/disasm tracked. No broad re-export, brute-force guess substitute, boot or CRC scope creep.

## w47-excel-linkers (astra, implementation)

Owned: runtime/src/excel_compile.c; runtime/include/d2r/excel_compile.h; tests/astra_wave47/excel_linker_test.c; docs/fleet/W47_EXCEL_LINKERS.md.

Adopt completed W46_LINKER_SEMANTICS and W46_EXCEL_REVIEW findings into explicit authored linker implementation/API or compiler integration as warranted. W45 compiler already3byteexacttables. Distinguish string dedupe,countadvancingregistration,packedcodecollisionincrements,emptykeys,missvalues,sourceheaderorder. Preserve callbacks contract; prove meaningful shared-slot multi-table fixture grounded in original oracle. Re-run existing standalone tests and relevant goldencomparisons if APIchanged. Do not claim36tables. Makefile and oldtest ownedothers; proposals only.

## w47-difftest-x87 (astra, implementation)

Owned: tools/recomp/difftest/emu.py; tools/recomp/difftest/harness.c; tools/recomp/difftest/run.py; tests/astra_wave47/difftest_x87_test.py; docs/fleet/W47_DIFFTEST_X87.md.

Read W45_NONLEAF_TRIAGE and CALLEE_STUBS. Sixfunction corpusfail67a140 firstdivergence missing x87callee return pushes40b330/40b350 then wrong cleanup -> memtrap67a1b8. Implement explicit grounded callee return/cleanup contract support where needed, not guessed blanketreturns. Preserve existing inherited53tests and verdict comparator. Authored meaningful x87return+stackcleanupregression and bounded target rerun; preserve FAIL if unresolved. Ghidra skill before RE, no wholeimage relift or boots.

## w47-dt1-oracle (astra, research)

Owned: docs/fleet/W47_DT1_ORACLE.md.

Read W46_DT1_SHARED:0/76missingtilesrecovered,171populated5partial76empty;1.14bloader rejects majorotherthan7. Investigate independent v4.1 mapping reference using available local historical binaries/reference implementations first; ghidra-analysis skill beforeRE. Production dt1.c/h READONLY. Identify why76empty and whether recoverable; don't invent sharedpixels or equate nonempty with correct. Bounded sample, no fullasset sweeps or guessedpatches.

## w47-pl2-review (astra, review)

Owned: tests/astra_wave47/pl2_review_test.c; docs/fleet/W47_PL2_REVIEW.md.

Independently review W46_PL2_VARIANT and current d2pal.c/h productionREADONLY. Root exact17files220LUTchecksPASS. Check explicit variant/default size/trailing truncation error behavior and callers compatibility; authored regression if concrete meaningful gap. No generic mirror tests, wholecorpus rerun or productionchanges. Exactclassiclengthambiguitymustremainhonest.

## w47-audio-registration (flash, implementation)

Owned: Makefile; tests/glm_wave47/audio_registration_test.py; docs/fleet/W47_AUDIO_REGISTRATION.md.

Sole Makefile owner succeeds terminalw46-excel_register. Preserve38lineExcelblock and all inheritededits. Register committed de8b899 audio_cleanup_retry_test.c and runtime_integration_test.c with focused reproducible recipe/sanitizer using W46_AUDIO_REVIEW portableSOURCES from tests/astra_wave41/test_runtime_session_recipe.py. No private assets. Ensure all neededrealcomponents linked/no mocks replacing testedcode. GCCClang+san sequential <=1compiler. New Pythonrecipe allowed tests/glm_wave47/audio_recipe.py. No aggregate/boot. Don't modify existingtestfixtures.

## w47-dt1-recipe (flash, implementation)

Owned: tests/glm_wave47/dt1_recipe.py; docs/fleet/W47_DT1_RECIPE.md.

Create portable focused recipe for tests/astra_wave46/dt1_shared_test.c from W46_DT1_SHARED verify command. Authoredfixture defaultmustnotneedprunedbuild/privateassets; optionalrealsample explicit. Actual GCCClang+san tests, separateoutputs. No Makefile or productionedits, nofullsweep. Propose Make target later.

## w47-header-check (flash, test)

Owned: tests/glm_wave47/public_header_test.py; docs/fleet/W47_HEADER_CHECK.md.

Verify changed public headers d2pal,dt1,dsound,game_audio_binding in C11/C++17 standalone compile and relevant symbol linking where feasible using existingpublicheader recipes. Productionreadonly. Usefocused tests only, don'tmirror declarations. Report concrete compile/APIcompat gaps; no broaddefaultbuild. Excelheadermaychange concurrently so freezeinputs andreportdrift, don'tclaimcurrentgreenonchangedinputs.

## w47-commit-inventory (flash, review)

Owned: docs/fleet/W47_COMMIT_INVENTORY.md.

Read-only current git/status and finishedwave45/46reports. Determine exact dependencyclosed commitgroups after audio de8b899. Preserve dirty changes, no gitwrites. Distinguish currentW47 activeownedfiles from stablefinishedcandidatepaths using FLEET_WAVE47. Identify missingtrackedtestdependencies, unregisteredtests and unresolvedreviewholds. No newtests, compilers or aggregate; actionableexactfiles andcheckcommands, notbulkstage.

## w47-tbl-portable (flash, implementation)

Owned: tests/glm_wave47/tbl_portable_test.py; docs/fleet/W47_TBL_PORTABLE.md.

Add portable asset-free focused invocation for authored portions of tests/glm_wave45/tbl_real_test.py using existing suite interfaces, no editsoldertest or runtime. Missingprivatecorpus must be explicit and never GREENrealcoverage. Prove authored collision/budget/indexcases executeGCCClang, realmodeoptional. No repeated6fileextractunlessneeded. No Makefile or broadaggregate.

## w47-media-next (flash, review)

Owned: docs/fleet/W47_MEDIA_NEXT.md.

Read-only actionable remaining media activation inventory afteraudio de8b899. Inspectactual callers game_audio_try_close lifecycle, cine/provider/Apple/SDL wiring and existing verified reports. Distinguish implemented vs activated vs device-tested. Produce3-5concrete source-located nextimplementationtasks with bounded checks and proposedexactowners, no code edits,newtests,boot or claims hardwareaudio. No sprawling speculative audit.

