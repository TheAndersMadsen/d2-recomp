# w20-table-compat status

STATUS: done — bounded complete-table compatibility investigation. No
itemdb implementation defect demonstrated; runtime source/test/header
unchanged. Local patch data cannot support a complete-schema claim.

Read docs/FLEET.md, docs/fleet/README.md, docs/FLEET_WAVE20.md, the full
w17-save-db status/outbox, results.json/verify.log/private-input.json,
implementation/header/tests and D2S_ITEMDB.md. Preserved inherited dirt.
No git writes, downloads, installs, delegation, schedules, user-save
changes, shared build outputs or boot/recovery actions.

FILES:
- docs/reversing/D2S_ITEMDB.md
- docs/fleet/status/w20-table-compat.md
- docs/fleet/outbox/w20-table-compat.md
- Ignored evidence: build/w20-table-compat/run-ivkwo404/

VERIFY (executed):

```sh
r=$(cat build/w20-table-compat/current)
python3 "$r/verify.py" > "$r/verify.log" 2>&1
cat "$r/verify.log"
python3 "$r/audit.py"
```

Actual outputs for EACH gcc/clang (full commands in verify.log):

```text
d2s_itemdb_test: 119 checks, 0 failures
d2s_itemdb_test: 139 checks, 0 failures
private_tables: 659 items, 9888 checks, 0 failures
private_tables: 659 items, 9888 checks, 0 failures
private_tables: 647 items, 2591 checks, 0 failures
itemdb: err=11 count=0
ItemStatCost: err=0 span=359
```

Final verification/audit output:

```text
Frozen input drift: 0
Patch raw stored payloads: 5/5 byte-identical; no compression or encryption
Existing complete table source hashes: 5/5 match
Live source drift: 0
```

One nice10 compiler at a time; C11 -Wall -Wextra -Werror throughout.
659-item sanitizer runs use ASan/UBSan, leak detection, halt-on-error;
no diagnostics. All new C stayed private. No runtime file was promoted.
The private verifier creates unique output directories on rerun.
Original result directory: `build/w20-table-compat/run-ivkwo404/verify-081slh3b/`.
Its inputs.json/results.json bind frozen source, table, command and binary
hashes. No baseline/aggregate rerun was needed for documentation-only work;
w18-build owns aggregate verification.

Evidence interpretation:
- Complete pre-existing libd2 set: 659 items, 98 types, ItemStatCost span359;
  independently traversed type graph, all lookups/padding and every-code
  synthetic extended-item save roundtrips pass. 202 armor / 306 weapons /
  151 misc; 46 stackable / 2 tomes / 27 quest. Precise game version unknown.
- Raw local patch MPQ: malformed armor line74 and weapon lines149/205;
  correct ERR_SCHEMA rejection. All five members are stored raw and match
  direct archive slices. ItemStatCost success does not prove data integrity.
- Older d2exp MPQ: 647 items, 86 types, all lookups pass; ItemStatCost lacks
  CSvBits/Save Param Bits and is correctly rejected. No versions mixed.
- d2data MPQ candidates were read/hash-recorded but have no ItemTypes member;
  not used as a purported complete set.

Hashes/provenance are in private-inputs.json, existing-inputs.json,
base-inputs.json, raw-payload-check.json and patch-differences.json.
An exploratory oracle-comparison.json used an existing decompressor library,
but the patch members are raw stored data: that comparison is NOT evidence
of independent decompression. The stronger direct-payload check applies.

PROPOSALS: root/data owner should investigate local patch-table integrity;
see own outbox. No runtime validation relaxation or automatic substitution.
NEXT: establish a verified version-matched complete table provenance before
app save-import claims. No real saves, gameplay, Apple/device or multiplayer
acceptance was tested; the 335-byte initial-save limitation is unchanged.

## READY TO COMMIT

Exact completed paths (documentation only):
- docs/reversing/D2S_ITEMDB.md
- docs/fleet/status/w20-table-compat.md
- docs/fleet/outbox/w20-table-compat.md

Reverify (from repo root):

```sh
python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only
python3 build/w20-table-compat/run-ivkwo404/verify.py
```

The audit intentionally flags any future live source drift from peer edits;
verify.py uses the captured sources regardless. Do not stage build assets.


Final peer publication update: w20-save-strict promoted its additive policy
API after the successful live-drift audit above. A second default audit
returned exit1, `AssertionError: runtime/src/d2s.c`, as intended. All changed
paths and both hashes are in final-live-drift.json. The frozen results remain
valid for the preceding core. No policy-API test coverage is claimed here.
Use the READY command's --assets-only for provenance verification; omit it
to deliberately detect live C drift. Itemdb source/header/test remain equal
to the frozen inputs. Read the peer's published outbox; no boundary conflict.
