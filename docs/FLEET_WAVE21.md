# Fleet wave 21

w20-build-finish completed aggregate73/77. Root fixed null-output iteration in pcodelift._flag_facts and test_build_game17 checks pass with GCC/Clang. Successor w21-aggregate (Flash) inherits Makefile/check_all/host.mk/BUILD/FLEET_STATUS ownership for one fresh frozen aggregate, preserving active code owners.

w20-world-state2 completed, coverage6/46. Successor w21-world-inputs (Astra) owns exclusive boot/canonical/recovery and addresses executed input_state_1, then at most two further actually observed reviewed groups with separate verification. w20-save-strict completed; its core package is quiescent for focused review. w21-seh-lifetime must keep CPU/lifter changes opt-in and coordinate frozen dependencies through its outbox.

Prior active owners retain paths. w20-world-state2 owns canonical boot, w20-build-finish owns builds, w20-save-strict owns save core, w20-manifest-roster owns manifest. Root integrates. One nice10 compiler, private frozenoutputs; no nestedagents, gitwrites, installs or schedules. Each owns ownstatus/outbox/builddir.

## w21-table-provenance (astra)

Owned: docs/reversing/D2S_TABLE_PROVENANCE.md

Task: Read w20-table-compat full report/private audits/outbox. Verify local patcharchive918ab73631e95ca6e652df939e808380856c79265068d7c9e7c9fa82ecc0c10f raw shifted/truncatedArmorWeapons; establish provenance/versionmatching from existinglocalmetadata and archives, distinguish corrupttable vs wrong patch interpretation. Readonly allarchives, no downloads/replacement/validationweakening. Passing659itemlibd2set has unverifiedversion. Bounded one/two members independentextract/rawoffsetverification, exact hashes; report actionable safe schema selection gate if provenance cannotestablish.

## w21-seh-lifetime (astra)

Owned: runtime/src/cpu.c, runtime/include/d2r/cpu.h, tools/recomp/pcodelift.py, tests/astra_wave21/seh_lifetime_test.py, docs/reversing/SEH_LIFETIME.md

Task: Integrate completed seh_activation ownership tokens with actual lifted-wrapper lifetime via explicitly opt-in mode only. Read w20-seh-activation fullstatus/outbox and all unresolved w18SEH transferrequirements. Implement bounded CPUregistry initialization/enterleave ownership and authored emittedcode nested/recursive/earlyreturn/failure cleanup tests if architecture supports. Do not implement longjmp or claim guestresume; no default enablement, no boot/canonical edits. Preserve FISTTP real463cases,CRT fallbackroute and standalone mainfix. If safe existing wrapperexit coverage cannotbeproven, do not publishpartial integration; report exactobjection with tests.

## w21-cine-adapter (astra)

Owned: runtime/src/audio_stub_adapters.c, runtime/include/d2r/audio_stub_adapters.h, tests/astra_wave21/cine_adapter_test.c, docs/reversing/CINE_ADAPTER.md

Task: Read existing Bink/Smacker stubs and docs/reversing/CINEMATICS.md, w12-cine/w18-cine-check results. Implement bounded optional host callback bridge for one concrete cinematic import lifecycle (open/close+validated handle ownership) only after matching existing ABIcatalogue. Defaultunsupportedbehavior preserved without registeredbackend; no fake playablehandle or zero-successclaim. Synthetic backend lifecycle tests (failedopen,close/reset,stalehandles,guestlayout) and proposal connecting actual cine backend if unowned hostchangesneeded. No guessed binary structure layouts, no boot execution, no host.mk/ffmpegsource edits.

## w21-apple-resources (astra)

Owned: platform/apple/apple_resources.c, platform/apple/apple_resources.h, platform/apple/checks/resources_test.c, docs/reversing/APPLE_RESOURCES.md

Task: Implement bounded reusable Apple startup resource preparation/teardown prerequisite as new optional module using existing apple_assets/arena/PE APIs. Read AppleREADME/app_main gate, w19applecompletion and w17world realdatafileload. Explicit ownership state and failure cleanup for already-supported resources; don't fabricate fullPEstartup or enablelaunch. Test authored fixtures/errors and repeatprepare/destroy. No existing Apple/session/PE/runtime edits; propose CMake registration to buildowner. If current resource APIs alreadyprovide needed behavior, avoidduplicate module and give concrete missing integration patch proposal instead.

## w21-save-policy-check (flash)

Owned: tests/astra_wave21/save_policy_verify.py, docs/fleet/SAVE_POLICY_VERIFICATION.md

Task: Read published w20-save-strict interface/outbox and current headers; independently verify opt-in unknownitem rejection plus legacyfallback against frozen current itemdb/save sources using existing focusedtests. Add bounded authored negative cases only in owned runner/helperunderbuild. Uniqueoutputs GCC/Clangsan, sourcehash/drift. Do not editsaveruntime/Makefile, userfiles or 335bytelimits; don't claim fullreal-savecompatibility.

## w21-iocp-doc (flash)

Owned: docs/reversing/IOCP.md

Task: Find exact existing IOCP documentation path from w19-async-preflight outbox first; if different, own that exact doc instead of creatingduplicate and report path. Apply requested submission-time writablebuffer preflight semantics accurately after comparing tests/source. Preserve unresolved OVERLAPPED/sourcepermissions,bufferlifetime,generation/concurrency/resetlimitations. No runtime/test changes. Links and factual consistency checks, no redundant C suite.

## w21-header-check (flash)

Owned: tests/astra_wave21/public_header_verify.py, docs/fleet/PUBLIC_HEADER_VERIFICATION.md

Task: Check new public d2s_itemdb/seh_activation/apple_session/apple_resources(ifpublished) headers compile standalone C11 and C++ where externC contract stated. Unique frozen authoredtranslationunits underbuild, GCC/Clang existingtools, no installs. Existingheadersread-only. Distinguish genuine publicAPI compilefailure from optional unavailablemodule. Report actionable exact includes/linkageissue to owners, no broad entireheaderaudit or implementationchanges.

## w21-save-package-review (flash)

Owned: docs/fleet/SAVE_PACKAGE_REVIEW.md

Task: Review completed w17-save-db exactREADY package and w20tablecompat docs against current sourcehashes. Readonly, no staging/commits/runtime changes. Check foreignartifactguard and authoredfixtureprovenance, exact dependency/changedfile ownership; avoid regeneratingmanifest (w20manifestactive). Use existing rootverified119/139/113evidence, identify livechanges due active w20save-strict as unaccepted drift, don't run broad suites. Produce small concrete integration order and exact quiescentpathlist with unresolved objections, not rewritehistoricalqueue.
