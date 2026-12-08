# EXCEL_COMPILE — the D2Common excel .txt → .bin compiler

Lane `glm2-txtbin-compiler` (wave 44, successions) on the recovered
schemas of `D2COMMON_SCHEMA.md` (36/36 strides, 1,628 descriptors).
Compiler: `runtime/src/excel_compile.c` + `runtime/include/d2r/excel_compile.h`;
acceptance harness: `runtime/src/excel_compile_test.c`. Layout per the
corrected `formats.md` §7: u32 record count, then count × stride records.

## Semantics (verified byte-exact against the 36 reference payloads)

- Explicit per-table stride; descriptors (name, type, aux, offset,
  width, link/callback-VA, selector), type 0 terminates. Static registry
  (`d2r_xc_schema_by_name`); weapons/misc alias armor's shared
  193-column items schema (1,242 unique arrays, 1,628 exe descriptors).
- Types: 1 inline string (aux+1 wide, NUL-padded, truncated); 2/8 u32;
  3 u16; 4/6 u8 (negatives wrap); 9/10 4-byte code, SPACE-padded, 10
  also registers; 13/15 code-link lookup 1/2 B; 17 string-link
  registration → u16 index; 19/20/21 string-link lookup 4/2/1 B; 22
  localized-string id (empty = 5382); 23 writer callback dispatched by
  callback VA (harness implements monpreset 0x00659990: kind 2/1/0 =
  superunique/monster/place + u16 index); 25 formula/param u32 via env
  (empty policy per writer: 0x611BD0/0x611C70 → 0xFFFFFFFF,
  0x6336A0/0x631530/0x6690E0 → 0); 26 one bit, offset stored pre-folded.
- Absent columns (case-insensitive header match, first wins; the real
  txts carry `spelloffset`/`throwable`/an `HratliMagicLvl` typo the
  schema rejects): scalars stay zero, linker-backed (13/15/17/19/20/21/
  25) fill 0xFF, type 22 stays 0. First cell exactly "Expansion" compiles
  the row out (the 11 rows-1 tables).
- Linker pools (env-supplied): registration pools are dedup pools over
  the source table's rows (first occurrence binds at pool length, ""
  registers — sounds row 0 holds it at 0); item-type/mode pools carry
  source-table row indexes (type 15 = itemtypes row id); per-linker miss
  defaults split all-ones vs zero (itemtypes, sounds, treasureclass,
  monsounds, montype, body-locs, elemtypes); engine statics: body-loc
  enumerator (head=1 … glov=10) and skills range enum
  (none/h2h/rng/both). Type-22 values index the game's string-table
  pool — reproduced by registering type-22 cell strings in engine order,
  seeded from the real string.tbl/patch tables (harness header).

## Acceptance — 36 real reference payloads (1,187,156 B, 1.14b)

The harness runs its units + the acceptance whenever the reference data
is staged (bins `build/glm2-txt-bin/run-001/bins/`, sources
`build/glm2-txt-census/run-001/extract/`, colors + string tables under
`build/glm2-txtbin/ref/`; missing data ⇒ SKIP). Build and run it
directly — `make runtime`'s excel_compile slot is currently shadowed by
the stale w45 draft (Makefile repoint = PROPOSAL):

```sh
cc -std=c11 -O1 -Wall -Wextra -Werror -Iruntime/include -o \
   build/glm2-txtbin/canon_test \
   runtime/src/excel_compile_test.c runtime/src/excel_compile.c
build/glm2-txtbin/canon_test
# units: 35 checks, 0 failures
# ACCEPTANCE 31/36 bit-exact
```

**31/36 bit-exact; all 36 sizes and record counts match** (gcc ==
clang). Per-table
verdict (bytes; first differing record+offset on a miss):

| table | bytes | verdict | table | bytes | verdict |
|---|---:|---|---|---:|---|
| armor | 85652 | EXACT | monlvl | 13324 | EXACT |
| books | 100 | EXACT | monmode | 836 | EXACT |
| compcode | 464 | EXACT | monplace | 78 | EXACT |
| cubemain | 49532 | DIFF rec2+0x54 | monpreset | 920 | EXACT |
| elemtypes | 56 | EXACT | monseq | 6064 | EXACT |
| events | 30 | EXACT | monstats2 | 187576 | DIFF rec0+0x25 |
| experience | 3236 | EXACT | montype | 712 | EXACT |
| itemratio | 412 | EXACT | overlay | 38680 | EXACT |
| lvlmaze | 2272 | EXACT | properties | 12332 | EXACT |
| magicsuffix | 107572 | EXACT | setitems | 55884 | EXACT |
| misc | 64028 | DIFF rec0+0xa4 | skillcalc | 296 | EXACT |
| misscalc | 176 | EXACT | skilldesc | 63652 | DIFF rec6+0x98 |
| monai | 300 | EXACT | skills | 204208 | DIFF rec7+0x210 |
| monequip | 1264 | EXACT | sounds | 9402 | EXACT |
| states | 11104 | EXACT | superuniques | 3436 | EXACT |
| uniqueappellation | 54 | EXACT | uniqueitems | 133468 | EXACT |
| uniqueprefix | 110 | EXACT | uniquesuffix | 142 | EXACT |
| uniquetitle | 36 | EXACT | weapons | 129748 | EXACT |

An independent cross-check harness (separate pool implementation, same
compiler) pinned 18/36 before the string-table/colors recovery and
caught a missing schema terminator; evidence in the outbox.

## Residuals and proposals

- cubemain output callback 0x006690B0: repeat-dependent prefix/suffix
  writes into the 84-byte container (grammar in the astra appendix).
- monstats2 component callbacks 0x00657010: per-mode count + 12 code
  bytes per composite cell; txt sub-field split needed.
- Formula bytecode compiler (0x00611BD0/0x00611C70/0x00631530): calc /
  DmgSymPerCalc columns hold offsets into separately compiled bytecode
  caches; empty cells resolve, content does not yet; misc calc1 sits
  behind this via the shared items schema.
- String-table pool order for tables compiled before the recovered
  window (long tail; coverage complete for the 36).
PROPOSALS: the formula-bytecode compiler is the next lane's
highest-value target (unblocks misc + skilldesc + skills).
