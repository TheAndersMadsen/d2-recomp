# Fleet wave 17

Existing active wave15/16 owners retain their paths; w12-cine also continues. Failed world/save-db attempts replaced below. w17-world alone runs boot/canonical build. Root integrates/commits. Each agent owns own status/outbox/build directory. No agents, git writes, installations or schedules. Private frozen tests, one nice10 compiler.

## w17-world (astra)

Owned: Wave11 boot-lead ownership plus runtime/src/misc_adapters.c and corresponding header, runtime/src/pe_image.c, runtime/include/d2r/pe_image.h and their tests

Mission: Implement real LoadLibraryExA datafile/resource loading for D2.LNG, then freeze dependencies and rerun single-player-create to next concrete world-entry blocker. Own sole canonical boot. Read w12-boot complete evidence and failed wave14 loader brief (provider capacity, no edits). File exists; flags2 returns0/error126; initial save checksum valid. No fake success, no loader bypass. Preserve canonical library unless relift genuinely needed. Deliver screenshots and exact blocker after tested loader. Previous attempt failed provider capacity without deliverable; retry once under this renewed user request.

## w17-save-db (astra)

Owned: runtime/src/d2s_itemdb.c,d2s_itemdb_test.c; runtime/include/d2r/d2s_itemdb.h; docs/reversing/D2S_ITEMDB.md

Mission: Implement txt-backed save item schema using existing Armor/Weapons/Misc/ItemTypes and ItemStatCost parsing inputs and d2s API. Read existing save doc; 113synthetic checks pass but strict real items need db. New standalone module, no d2s/core edits. Test authored fixtures, optional existing private text; no user save changes. Previous attempt failed provider capacity without deliverable; retry once under this renewed user request.

## w17-map-write (astra)

Owned: platform/host/drlg_harness.c; tools/recomp/run_drlg.py; tests/drlg_harness_test.py; docs/reversing/DRLG_HARNESS.md

Mission: Trace first differing collision write for25-cell patch. Native/oracle LevelPrest215 selector2 JailNE3.ds1 and10DS1fields now match. Prior first subtile17680,6620 native5/oracle1. Capture bounded first-write provenance in private harness; distinguish activation ordering vs translator behavior. No boot/canonical writes.

## w17-file-preflight (astra)

Owned: runtime/src/kernel32_files_adapters.c; tests/astra_wave17/file_access_test.c; docs/reversing/adapters/FILES_PREFLIGHT.md

Mission: Adopt new d2r_mem_can_access in file adapter guest output handling where current checks can trap or consume IO before returning invalid buffer. Demonstrate one real failing synthetic protected-page case, fix preflight preserving API/ABI, test non-consuming failure and boundary/overflow. Do not change winshim/address_space (read only) or resource loader misc_adapters/world-owned files.

## w17-docrefs (flash)

Owned: runtime/include/d2r/cof.h (comment only); third_party/softfloat/README.d2r.md (new); docs/THIRD_PARTY.md

Mission: Fix known cof.h UNIT_ANIM.md stale reference to existing UNIT_ASSETS.md; supply accurate small local SoftFloat wrapper README with existing licenses/integration limitations, removing known dangling reference. Read license checker semantics first; don't alter upstream code or claim byteidentity. Run focused doc/license checks; do not modify cine/Storm refs with active owners.

## w17-package-manifest (flash)

Owned: tools/fleet_package_manifest.py; tests/test_fleet_package_manifest.py; docs/fleet/PACKAGES.json

Mission: Create compact machine-readable exact READY file lists from terminal status docs plus ownership/source SHA256, missingfiles and overlap warnings. Do not infer acceptance/commit from READY or mtimes. Preserve old integration queue read-only; no more historical duplication. Synthetic parser tests; mark active owner paths using latest roster explicitly, output helps root stage quiescent packages. No gitwrites or package builds.

