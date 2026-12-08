# Fleet wave 15

Supersedes terminal predecessors only. Still active: w12-names-check, w12-cine, w13-fp80-lifter, w13-difftest retain ownership. Root alone stages/commits. Each agent owns its status/outbox and ignored build directory. w15-world alone owns actual boot and canonical build/game. Avoid source overlap; contact via own outbox. One nice10 compiler each, frozen inputs, bounded work. No subagents, schedules, installs or external messages.

## w15-world (astra)

Owned: Wave11 boot-lead ownership plus runtime/src/misc_adapters.c and corresponding header, runtime/src/pe_image.c, runtime/include/d2r/pe_image.h and their tests

Mission: Implement real LoadLibraryExA datafile/resource loading for D2.LNG, then freeze dependencies and rerun single-player-create to next concrete world-entry blocker. Own sole canonical boot. Read w12-boot complete evidence and failed wave14 loader brief (provider capacity, no edits). File exists; flags2 returns0/error126; initial save checksum valid. No fake success, no loader bypass. Preserve canonical library unless relift genuinely needed. Deliver screenshots and exact blocker after tested loader.

## w15-memory (astra)

Owned: runtime/src/address_space.c,address_space_test.c; runtime/include/d2r/address_space.h; tests/astra_wave15/memory_access_test.c

Mission: Implement nontrapping guest writable/readable range predicate requested by adapters/Winsock (d2r_mem_can_access), with page boundary/protection/overflow tests. Preserve current address-space API behavior. Expose tested API; no consumer edits.

## w15-app-audio (astra)

Owned: platform/apple/** excluding licenses; docs/platform/apple.md

Mission: Integrate published DirectSound output hooks into portable Apple/session lifetime where actual supported callbacks exist; verify stop/join ordering and failure rollback. Real PE startup belongs world owner. Read w12-audio and w13-app-session handoffs; preserve launch gate until runtime startup and guest-wide checkpoints proven. No invented working game startup.

## w15-map-trace (astra)

Owned: platform/host/drlg_harness.c; tools/recomp/run_drlg.py; tests/drlg_harness_test.py; docs/reversing/DRLG_HARNESS.md

Mission: Resolve remaining25cell mismatch by capturing room3536,1324 LevelPrest ID, DS1 path/post-activation selector; align exact DS1 and asset phase. Prior DT1 166tiles matched; first subtile17680,6620 native5 oracle1. Bounded private harness; no boot/canonical writes. Deliver concrete cause if possible, no speculative translation fault.

## w15-network (astra)

Owned: Wave11 net-winsock paths; docs/fleet/NET_PROTOCOL_ACCEPTANCE.md

Mission: Resume failed capacity task. Prior native Winsock tests pass, game Host/Join unverified. Prepare registration/teardown glue requirements and fix any reproduced lifecycle defect; coordinate new memory predicate via outbox (no address_space edits). Correct acceptance draft's unsupported directional/opcode assumptions based on local primary evidence. Local loopback only; world owner does actual game.

## w15-save-db (astra)

Owned: runtime/src/d2s_itemdb.c,d2s_itemdb_test.c; runtime/include/d2r/d2s_itemdb.h; docs/reversing/D2S_ITEMDB.md

Mission: Implement txt-backed save item schema using existing Armor/Weapons/Misc/ItemTypes and ItemStatCost parsing inputs and d2s API. Read existing save doc; 113synthetic checks pass but strict real items need db. New standalone module, no d2s/core edits. Test authored fixtures, optional existing private text; no user save changes.

## w15-storm (astra)

Owned: platform/host/storm_harness.c; tools/recomp/run_storm.py; tests/storm_harness_test.py; docs/reversing/STORM_HARNESS.md

Mission: Recover inherited Storm harness, verify native game archive read against native MPQ on one existing private archive member. Fix bounded harness/integration bug if demonstrated; frozen private library, no canonical boot. Exact bytes/provenance results, no broad corpus.

## w15-indirect (astra)

Owned: tools/recomp/indirect_targets.py,test_indirect_targets.py; metadata/indirect/**; docs/reversing/INDIRECT.md

Mission: Recover confirmed46-target supplement metadata and align factual current-library coverage; preserve complete=false and known46proof. Correct reproducible stale inventory only; provide world owner focused missing-target diagnostics and input hashes. No full reanalysis/Ghidra sweep/canonical relift.

## w15-build (flash)

Owned: Makefile; platform/host/host.mk; .github/**; tools/check_all.sh; docs/BUILD.md; docs/fleet/FLEET_STATUS.md

Mission: Old steward gate finished23/23 before27laterfile changes. Fix explicit LDLIBS_mixer pthread requirement and add omitted Winsock gate coverage; validate build rules. Run one new frozen bounded aggregate GCC/Clang acceptance snapshot after initial fixes, record drift and fixture incompletes; no game/probe. Single compiler, no stale full-green claim.

## w15-queue (flash)

Owned: docs/fleet/INTEGRATION_QUEUE.md

Mission: Replace stale owner pointers with wave15 and list only quiescent commit candidates; record exact dependency closures and unfinished source changes. Do not repeat700lines or build tests; preserve historic evidence. Current milestone initial save, D2.LNGblocked. Distinguish reports/rootreruns/commits.

## w15-doclinks (flash)

Owned: tools/check_doc_links.py; tests/test_doc_links.py; docs/fleet/DOC_LINK_REPORT.md

Mission: Implement bounded local Markdown/code-doc link checker with synthetic tests; report broken repository links, skip URLs and ignored private evidence paths explicitly. Do not edit peer docs; no internet. Useful integration-quality tooling.

## w15-save-fixture (flash)

Owned: tests/astra_wave15/save_header_test.py; docs/fleet/SAVE_CREATION_EVIDENCE.md

Mission: Create synthetic independent save header/checksum verifier for boot-created initial335-byte version96 saves; compare read-only existing FleetHero file if present. Do not claim full save parsing/load or modify saves/core. Keep game bytes ignored.

## w15-license-check (flash)

Owned: tools/check_third_party.py; tests/test_third_party.py; docs/THIRD_PARTY.md

Mission: Add small deterministic checks for documented local license files and source notice references, repair dangling SoftFloat README reference via doc explanation (no third_party edit). Do not assert67files unmodified upstream without pristine comparison. No downloads/legal conclusions.

## w15-protocol-fixtures (flash)

Owned: tests/net/**; docs/fleet/PROTOCOL_FIXTURE_MANIFEST.md

Mission: Verify and record passive protocol fixture generation/dissection hashes against current frozen parser, add only missing reproducibility regression if meaningful. Do not edit NET_PROTOCOL_ACCEPTANCE (network owns) or parser. Explicitly distinguish synthetic evidence from game Host/Join.

## w15-xcheck-sample (flash)

Owned: docs/fleet/XCHECK_BOUNDED_REAL.md; build/w15-xcheck-sample/**

Mission: Use newly corrected unsupported classification in one bounded existing local real-corpus run --limit10, no1.4GB sweep/download. No code edit; record exact archive/member hashes and pass/fail/unsupported, compare existing failure taxonomy without inflating successes.

## w15-mapview (flash)

Owned: tools/mapview.py; tests/test_mapview.py; docs/reversing/MAPVIEW.md

Mission: Recover inherited mapview utility and make simple CLI/input-path errors reliable; verify against one existing town DS1/DT1 set read-only. Use current decoder APIs, no gameplay semantics rewrite. Synthetic CLI tests for missing/truncated inputs, private preview outputs; no game assets tracked.

