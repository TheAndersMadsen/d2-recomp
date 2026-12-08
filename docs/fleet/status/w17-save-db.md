# w17-save-db status

STATUS: done — standalone TXT-backed item database, quiescent.

Read fleet rules, wave17 roster, original wave10–16 save context, full
w12-saves status/outbox and D2S.md. w16-save-db and w15-save-db status/outbox
were absent; w12-saves is the last successful predecessor. Also read the
w15-save-fixture status/outbox: the 335-byte initial-save limitation remains.
No predecessor save-db files existed in the owned implementation paths.

Implemented an opaque database built from borrowed Armor/Weapons/Misc and
ItemTypes text spans. Supplies d2r_d2s_item_db directly; ItemStatCost remains
on the existing d2r_d2s_schema_from_isc API. Supports both equivalence links,
transitive quest membership including cycles, stackable/tome traits, sorted
lookup, checked headers/references/duplicates and bounded allocations.
No d2s/core or Makefile changes. Default standalone tests need no extra link
dependencies; optional integration tests explicitly link frozen d2s.c.

## Verification performed (2026-10-07)

All new C privately drafted and verified before byte-identical promotion.
One nice10 compiler at a time; C11, -Wall -Wextra -Werror throughout.
Private evidence directory: `build/w17-save-db/run-76j76h4e/`.

Exact executed driver command (single-use; refuses to replace binaries):

```sh
r=$(cat build/w17-save-db/current)
python3 "$r/verify.py" > "$r/verify.log" 2>&1
cat "$r/verify.log"
```

`verify.log` and `results.json` record the fully expanded compiler commands,
outputs, exit codes and binary SHA256s. Actual output for EACH gcc/clang:

```text
d2s_itemdb_test: 119 checks, 0 failures    # standalone
d2s_itemdb_test: 139 checks, 0 failures    # d2s + authored ItemStatCost
d2s_itemdb_test: 139 checks, 0 failures    # ASan/UBSan, leak detection
d2s_test: 113 checks, 0 failures          # inherited baseline
Frozen source drift: 0
```

Sanitizers used `-O1 -g -fno-omit-frame-pointer
-fsanitize=address,undefined`, `ASAN_OPTIONS=detect_leaks=1`,
`UBSAN_OPTIONS=halt_on_error=1`; no sanitizer output. Integration fixtures
independently set writer flags and compare parsed defense, max/current
(and zero max) durability, quantities, tome bits, quest difficulty, and
byte-exact reserialization. The same buffer fails parsing without a db.
Unit checks cover both type/equivalence branches, positive/negative cycles,
code padding, buffer ownership, table/argument errors and exact record caps.

Private mutation runs (`mutations.json`, per-mutant logs):

```text
quest d2s_itemdb_test: 129 checks, 4 failures exit 1
stack d2s_itemdb_test: 129 checks, 5 failures exit 1
```

Optional private ItemStatCost smoke (read-only source copied and SHA-pinned
in `private-input.json`; authored item tables/save, no user save input):

```sh
r=$(cat build/w17-save-db/current)
"$r/private-isc" "$r/ItemStatCost.txt"
```

```text
Private ItemStatCost schema span: 359
private_isc: 19 checks, 0 failures
```

## Hashes and drift

Frozen inputs/outputs: `inputs.json`, `frozen.json`, `results.json`,
`promotion.json`, `drift.json` under the evidence directory.
The new source/header files were promoted byte-identically:

- `runtime/include/d2r/d2s_itemdb.h`: `7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac`
- `runtime/src/d2s_itemdb.c`: `7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728`
- `runtime/src/d2s_itemdb_test.c`: `cfb501ba00ee16db40db84baa4be27f4e2f7d3a9ec9efd6d4cb100ebaab87315`

Inherited runtime dependencies stayed unchanged:

- d2s.c: `67a2a35ec0c38af2f550a562228cf148e43b5f2d6713bc8f39b54d9d6d84e560`
- d2s.h: `c4386bf03b9d621c0f90d9a6f975729a22490353a8fe7b1e215184d3a79d3a29`

One peer change was detected in d2s_test.c after the main frozen run:
`doc, back` became `doc, back = {0}` in the existing smoke helper. Preserved
it untouched. Frozen baseline hash was
`3b3546c71c5dc14a21019cee6c71c0213ef25fc6f1ee1b65b31d48b68e7db6ea`;
current hash at recheck was
`da2fa5998239b14d96a01118aec4c6d8a7b8338b85a78c3478ad533a1a2defdc`.
Copied the changed test to `d2s_test-after-drift.c` and independently
recompiled with both gcc/clang against the unchanged frozen runtime:
`d2s_test: 113 checks, 0 failures` for each (`baseline-after-drift-*.log`).
Frozen sources themselves had zero drift.

## READY TO COMMIT

- runtime/src/d2s_itemdb.c
- runtime/src/d2s_itemdb_test.c
- runtime/include/d2r/d2s_itemdb.h
- docs/reversing/D2S_ITEMDB.md
- docs/fleet/status/w17-save-db.md
- docs/fleet/outbox/w17-save-db.md

Root should rerun the complete unique-directory frozen verification shell
block in docs/reversing/D2S_ITEMDB.md (119 unit / 139 integration and
sanitized / 113 inherited checks with each compiler). It records and
checks input SHA256s and requires no Makefile edits. Root alone stages
and commits; no git writes were performed here.

## Limits and follow-up

No full real item table set or real user save was tested. Unknown codes
still use the core's existing no-optional-fields fallback; strict parsing
does not guarantee complete schema coverage. ItemStatCost parser behavior
and the 765-byte minimum are unchanged. App integration and unknown-code
policy are follow-up work; details in the outbox. No boot/canonical build,
full make sweep, game/device execution, or broad live-tree guard sweep was
run. Only the owned files and ignored private evidence were written. All
fixtures in promoted files are authored; private data remains ignored.
