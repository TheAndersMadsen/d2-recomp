# TXT-backed save item traits

`runtime/src/d2s_itemdb.c` supplies the `d2r_d2s_item_db` lookup callback
used by the version-96 save reader. It loads Armor.txt, Weapons.txt,
Misc.txt and ItemTypes.txt from caller-owned byte spans. ItemStatCost.txt
continues to use `d2r_d2s_schema_from_isc`; no second stat parser or changes
to the save core are needed. The trait rules follow the existing contract
in `runtime/include/d2r/d2s.h` and [D2S.md](D2S.md).

## Trait rules

- Armor records have `armor=1` (defense and durability fields).
- Weapons records have `weapon=1` (durability fields, including the
  zero-maximum case). The TXT durability value does not suppress this flag.
- `stackable=1` enables quantity. A blank cell or `0` means false.
- Codes `tbk` and `ibk` enable the tome field; an arbitrary item with the
  same type does not automatically become a tome.
- Either `type` or `type2` reaching `ques` through zero or more ItemTypes
  `Equiv1`/`Equiv2` links enables quest difficulty and the quest socket
  count width. Both links participate. Cycles are accepted and resolved
  by bounded monotone reachability; a cycle with no route to `ques` is
  non-quest. No recursive traversal or guessed quest-item list is used.

No flags are inferred from display names, row indexes, item quality,
`compactsave`, or the numeric item `quest` column. Simple versus extended
records remain controlled by the saved item bits in the existing parser.

## Input contract and errors

All inputs are required, and must belong to the same game data version.
The module accepts plain tab-delimited text, LF or CRLF, optional initial
UTF-8 BOM, and a final line without a newline. Input spans need no NUL
terminator and are never modified or retained. Quoted/escaped CSV is not
supported. ASCII spaces surrounding cells are trimmed; names and codes
are case-sensitive. Unknown extra columns are ignored.

Required columns:

- Armor/Weapons/Misc: `code`, `type`, `stackable`; optional `type2`.
- ItemTypes: `Code`, `Equiv1`, `Equiv2`.

Column order is arbitrary. Duplicate recognized columns, embedded NULs,
invalid stackable values, missing required cells on a keyed record,
invalid codes, unknown type/equivalence references, and duplicate item or
type codes return `D2R_D2S_ERR_SCHEMA`. Item codes must be unique across all
three item tables. An absent optional `type2` cell means empty. Required
parent cells may be empty but must be present. Blank-key rows and rows
whose first cell is `Expansion` are skipped as non-records. Item codes and
type codes are one to four printable non-space ASCII bytes. Stored save
codes with trailing space padding are accepted by the lookup.

Header-only item tables are allowed; ItemTypes must have at least one
record. A `ques` record is not mandatory if the data has no references to
it. Limits are 64 MiB per input, 1024 columns per line, 4096 types, and
32768 total items. Size/record caps return `ERR_LIMIT`; excess columns
return `ERR_SCHEMA`. NULL inputs/output arguments return `ERR_ARG`, and
allocation failure returns `ERR_NOMEM`. Every create failure leaves
`*out=NULL`; successful creation transfers ownership to the caller. Do
not pass a pointer holding an unreleased database as the output slot.

Lookups use a sorted array, perform no allocations or writes to database
state, and always clear the output traits on a miss. A view borrows its
database until `d2r_d2s_itemdb_free()`. `free(NULL)` is supported. Concurrent
read-only lookups are permitted while the database remains alive.

## Composition with the save API

The caller supplies byte spans; this module has no filesystem access:

```c
d2r_d2s_itemdb *items = NULL;
d2r_d2s_stat_def *defs = NULL;
uint32_t count = 0;
int err = d2r_d2s_itemdb_create(armor_txt, weapons_txt, misc_txt,
                                itemtypes_txt, &items);
if (!err)
    err = d2r_d2s_schema_from_isc(isc_txt.data, isc_txt.size, &defs, &count);
if (!err) {
    d2r_d2s_stat_schema schema = {defs, count};
    d2r_d2s_item_db view = d2r_d2s_itemdb_view(items);
    d2r_d2s_doc doc = {0};
    err = d2r_d2s_parse(save_bytes, save_size, &schema, &view, 1, &doc);
    /* Consume doc here only if err == D2R_D2S_OK. */
    d2r_d2s_free(&doc);
}
free(defs); /* include <stdlib.h> */
d2r_d2s_itemdb_free(items);
```

This does not change the existing ItemStatCost parser's validation or
numeric defaults. The save writer uses flags in `d2r_d2s_item`, not a db
argument: newly authored items still need the appropriate `has_*` fields;
parsed items already have them.

## Isolated verification

From the repository root, this reproduces the synthetic tests with frozen
inputs and unique outputs. It runs one compiler at a time, at nice 10.
It does not run boot or the canonical build.

```sh
set -eu
mkdir -p build/w17-save-db
verify_dir=$(mktemp -d build/w17-save-db/reverify-XXXXXX)
mkdir -p "$verify_dir/include/d2r" "$verify_dir/src"
cp runtime/include/d2r/d2s.h runtime/include/d2r/d2s_itemdb.h "$verify_dir/include/d2r/"
cp runtime/src/d2s.c runtime/src/d2s_test.c runtime/src/d2s_itemdb.c runtime/src/d2s_itemdb_test.c "$verify_dir/src/"
sha256sum "$verify_dir"/src/*.c "$verify_dir"/include/d2r/*.h > "$verify_dir/inputs.sha256"
for cc in gcc clang; do
    nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror \
        -I"$verify_dir/include" "$verify_dir/src/d2s_itemdb.c" \
        "$verify_dir/src/d2s_itemdb_test.c" -o "$verify_dir/unit-$cc"
    "$verify_dir/unit-$cc"
    nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror \
        -DD2R_D2S_ITEMDB_INTEGRATION -I"$verify_dir/include" \
        "$verify_dir/src/d2s_itemdb.c" "$verify_dir/src/d2s_itemdb_test.c" \
        "$verify_dir/src/d2s.c" -o "$verify_dir/integration-$cc"
    "$verify_dir/integration-$cc"
    nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -O1 -g \
        -fno-omit-frame-pointer -fsanitize=address,undefined \
        -DD2R_D2S_ITEMDB_INTEGRATION -I"$verify_dir/include" \
        "$verify_dir/src/d2s_itemdb.c" "$verify_dir/src/d2s_itemdb_test.c" \
        "$verify_dir/src/d2s.c" -o "$verify_dir/sanitize-$cc"
    ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 "$verify_dir/sanitize-$cc"
    nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror \
        -I"$verify_dir/include" "$verify_dir/src/d2s.c" \
        "$verify_dir/src/d2s_test.c" -o "$verify_dir/baseline-$cc"
    "$verify_dir/baseline-$cc"
done
sha256sum -c "$verify_dir/inputs.sha256"
```

Observed on both compilers: unit **119 checks, 0 failures**; integration
and ASan/UBSan **139 checks, 0 failures**; baseline save suite **199
checks, 0 failures**. The block above compiles the live
`runtime/src/d2s.c` + `d2s_test.c`, whose stable published suite is
199 = 113 inherited + 86 policy checks (the w20 `d2r_d2s_parse_ex`
promotion; see [D2S.md](D2S.md) and
[SAVE_ITEMDB_VERIFICATION.md](../fleet/SAVE_ITEMDB_VERIFICATION.md);
retained runs `build/w20-save-integration-check/run-20261007T200811-364891`
gcc and `run-20261007T200815-365077` clang). At the original w17 snapshot
the same lanes printed **113** baseline checks on the pre-policy core
frozen in `run-20261007T200022-351258` (gcc) / `run-20261007T200027-351538`
(clang); 113 is that old snapshot's historical result, not the current
expectation. The packaged runner `tests/astra_wave20/save_itemdb_verify.py`
asserts 119 / 139 / 139 / 199 and fails loudly on any other count by
design. Tests cover both equivalence branches, transitive
inheritance and cycles, record limits, malformed inputs, input ownership,
padded/unknown codes, and strict synthetic saves with independently
specified writer flags. Parsed field values and byte-exact reserialization
are checked. The same save fails parsing without the database. Private
mutations suppressing quest traits or stackability fail with 4 and 5
checks respectively. An optional private run with the existing ignored
ItemStatCost table (schema span 359) passed 19 checks; its item tables and
save were still authored fixtures.

The default test has no link dependency on d2s.c, so the generic runtime
module rule works unchanged. Integration tests require the explicit macro
and d2s.c as shown above; they are not enabled by the generic rule.

## Limits of this evidence

Wave 20 tested complete private tables as described below; no real user
save was tested. This is a standalone callback implementation, not app
save-import integration or proof that the game accepts the synthetic saves. Unknown
item codes return zero as the existing callback requires; the core still
parses those with no optional fields, even in strict mode. Callers needing
complete coverage must check parsed non-ear codes and reject unknowns;
the separate wave20 save-core API now offers opt-in rejection via
`d2r_d2s_parse_ex` and `D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS`. Header/checksum strictness alone does not establish schema
coverage. The inherited 765-byte minimum also still excludes 335-byte
initial saves. No user saves were modified, and no boot, gameplay, device,
or cross-platform determinism claim is made.


## Wave 20 complete-table verification

No runtime change was justified by this investigation. The existing lookup
ABI, validation rules and standalone 119-check dependency remain unchanged.
Evidence is private under `build/w20-table-compat/run-ivkwo404/`.
Only existing local assets were read; nothing was downloaded or repaired.

Three distinct input sets were tested without mixing versions:

- The pre-existing `build/naming/ext/libd2/packages/data/src/excel/`
  directory supplied all five tables; at wave-20 time their exact
  game-version provenance had not been established. (Wave-22 update:
  these same five table bytes are now provenance-bound — each is
  byte-identical to a member of the installer's `Common\patch_d2.mpq`,
  and that installer's `PC\Game.exe` is byte-identical to the local
  target `priv/game/1.14b/PC/Game.exe`; see
  [D2S_114B_TABLE_MANIFEST.md](D2S_114B_TABLE_MANIFEST.md). The bound is
  to that exact local target and does not certify a complete
  installation, current runtime integration, or publisher authenticity.)
  All 659 items (202 armor, 306 weapons,
  151 miscellaneous) and 98 types loaded, together with ItemStatCost
  schema span 359. Separate Python graph traversal produced expected
  traits for every item: 46 stackable, 2 tomes, 27 quest items.
- `priv/game/1.14d/d2exp.mpq` supplied a complete older expansion set:
  647 items and 86 types loaded. Its ItemStatCost lacks `CSvBits` and
  `Save Param Bits`, so the existing schema parser correctly returned
  `D2R_D2S_ERR_SCHEMA`. No cross-version replacement was attempted.
- `priv/game/1.14d/patch_d2.mpq` supplied all five members but its item
  tables failed schema validation. Armor physical line 74 has 158 cells
  against a 164-cell header, with invalid type/stackable cells; Weapons
  physical lines 149 and 205 have only 14 and 9 cells against 166.
  All five archive members are uncompressed, unencrypted stored payloads;
  direct archive slices match extracted bytes exactly. This is evidence
  of malformed local input, not a demonstrated itemdb parser defect.
  Its ItemStatCost still returns success/span 359, which alone does not
  establish table integrity. Relative to the pre-existing set, Armor,
  Weapons, Misc and ItemStatCost differ by 64, 214, 93 and 25 bytes;
  ItemTypes is identical. Neither set is silently substituted for the other.

The private runner checks every normal and space-padded lookup against
independently calculated traits, then performs one synthetic extended-item
save roundtrip for each of the 659 codes. Writer flags come from the Python
expectations, not the itemdb callback. Checks include field values and
byte-exact serialization. This exercises the module's declared trait
contract; it does not prove game acceptance or every saved-item variant.

Both GCC and Clang passed C11 `-Wall -Wextra -Werror`, one nice-10 compiler
at a time. Actual outputs for each compiler:

```text
d2s_itemdb_test: 119 checks, 0 failures
d2s_itemdb_test: 139 checks, 0 failures
private_tables: 659 items, 9888 checks, 0 failures
private_tables: 659 items, 9888 checks, 0 failures
private_tables: 647 items, 2591 checks, 0 failures
itemdb: err=11 count=0
ItemStatCost: err=0 span=359
```

The second 659-item run used ASan/UBSan with leak detection and halt-on-error;
no sanitizer diagnostics occurred. The older-table checks explicitly expect
its ItemStatCost rejection. The last two lines are the expected patch-table
rejection and separate schema probe. No runtime C/header was edited, so no
new authored regression or production fix was introduced. The inherited
unit tests already reject nonboolean stackability and absent required cells.

Reproduce with the retained private inputs and frozen sources:

```sh
python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only
python3 build/w20-table-compat/run-ivkwo404/verify.py
```

The audit checks original archive/source hashes. Without `--assets-only`
it also compares live-versus-frozen C sources. The save-policy owner promoted
its API after this run; that default comparison now intentionally fails on
d2s.c (all changed paths/hashes are in final-live-drift.json). The private
results above apply to the frozen preceding core, not the later policy API.
The verification allocates a new private output directory on each run,
records expanded commands, exit codes, stdout/stderr and binary hashes in
`results.json`, and checks frozen input hashes before/after. Original run:
`verify-081slh3b/`; `verify.log` holds its full command/output transcript.
`private-inputs.json`, `existing-inputs.json` and `base-inputs.json` record
archive/member/source SHA256s. `raw-payload-check.json` records direct archive
offsets, sizes and hashes. All table bytes and generated expected-code arrays
remain in ignored build storage. Broad aggregate checks belong to w18-build.
