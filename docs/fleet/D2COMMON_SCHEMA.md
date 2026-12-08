# D2Common column schemas — Game.exe 1.14d

Lane `astra-d2common-schema`, 2026-10-08. **36/36 authoritative stride predictions match the 1.14b bin-derived sizes.**
All addresses below are preferred-image VAs (base `0x00400000`), not RVAs or portable host pointers.
Input SHA256: `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf` (3,618,792 bytes).
Complete ordered column facts for all 36 tables are in [the outbox appendix](outbox/astra-d2common-schema.md#complete-column-facts); identical item schemas are recorded once.

## Machinery and descriptor contract

- Initialization: `0x0044B8A0` calls `0x00619300` at `0x0044B937`; the latter orders the table loaders, beginning with linker preparation `0x00612750`.
- Compile/load driver `0x006122F0` receives table name, schema pointer, count destination, and explicit byte stride. It does **not** infer stride by summing column widths.
- Path loader `0x00612280` constructs `DATA\GLOBAL\EXCEL\<name><extension>`; parser `0x006BD640` supplies rows to record compiler `0x006BD780`.
- Header mapper `0x006BCE20` hashes names with `0x00413CE0`, confirms equality through case-insensitive comparator `0x00413590`, and uses `0x7FFF` for unmatched columns. Names are real C-string pointers, not stored hashes.
- Descriptors are **stack-built five-u32 records, stride 0x14**: `+0 name pointer; +4 type; +8 auxiliary; +0xC destination offset/selector; +0x10 linker-slot address or callback VA`. Type zero terminates (name `end`).
- Table schema locations below are `loader VA : EBP-relative stack address`; there is no persistent static descriptor-array VA for these recovered tables. Names reside in `.rdata` (`0x006CC000` onward); initialization instructions are in `.text`.
- Compiler registers linkage entries in an initial pass, then resolves fields. Linker slots point to runtime linker objects; preserve the extra indirection. Missing-column/default handling is a distinct compiler path.
- Cache writer `0x006121F0` writes **one 32-bit record count**, then `count × stride` bytes, to `DATA\GLOBAL\EXCEL\<name>.bin`. This explains the observed zero high halfword; no record-length header exists here.
- `0x0096C8B4` controls compile-and-write; `0x00744308` selects bin reads. Setter `0x006125A0` assigns the former from an inverted input predicate.

## Verified type/width facts (decimal type IDs)

| Type | Destination encoding / width |
|---|---|
| 1 | Inline bytes, auxiliary maximum characters plus one NUL byte |
| 2, 8 | Decimal integer conversion, 4 bytes (8 is not assumed hexadecimal) |
| 3 | Integer, 2 bytes |
| 4, 6 | Integer, 1 byte; absent-column behavior must remain type-specific |
| 9, 10 | Space-padded inline code, 4 bytes; 10 also registers linkage |
| 13, 15 | Code-link lookup, 1 / 2 bytes |
| 17 | String-link registration yielding 2-byte index |
| 19, 20, 21 | String-link lookup yielding 4 / 2 / 1 bytes |
| 22 | Callback result stored as 2 bytes (e.g. localized string identifier) |
| 23 | Custom writer: offset slot can be a selector; see callback spans in appendix |
| 25 | Custom writer; all callbacks in these 36 schemas write 4 bytes at the supplied offset |
| 26 | One bit: actual byte = offset + auxiliary/8; bit = auxiliary%8. Helpers `0x00410B10/0x00410B50` operate on bytes |

## Per-table schema locations and independent size validation

`N` excludes terminator; predicted bytes are extracted compiler arguments, never filled from the comparison target. Every row is MATCH.

| Table | Loader VA | Schema EBP offset | Compile call VA | N | Predicted | Derived |
|---|---|---|---|---:|---:|---:|
| armor | 006315d0 | -0xF34 | 00633376 | 193 | 424 | 424 |
| books | 00637320 | -0xC8 | 00637475 | 9 | 32 | 32 |
| compcode | 00612750 | -0x16C | 006127cf | 1 | 4 | 4 |
| cubemain | 00669130 | -0x930 | 0066a184 | 103 | 328 | 328 |
| elemtypes | 00612750 | -0x1BC | 0061299e | 1 | 4 | 4 |
| events | 00612750 | -0x284 | 00612e8e | 1 | 2 | 2 |
| experience | 00613d30 | -0xB4 | 00613e41 | 8 | 32 | 32 |
| itemratio | 00637620 | -0x190 | 006378e0 | 19 | 68 | 68 |
| lvlmaze | 0061f380 | -0xA0 | 0061f46c | 7 | 28 | 28 |
| magicsuffix | 00633730 | -0x348 | 00633d60 | 40 | 144 | 144 |
| misc | 006315d0 | -0xF34 | 00633395 | 193 | 424 | 424 |
| misscalc | 00612750 | -0x1E4 | 00612d9c | 1 | 4 | 4 |
| monai | 00612750 | -0xF4 | 00612c30 | 1 | 2 | 2 |
| monequip | 00659e60 | -0x110 | 0065a03b | 12 | 28 | 28 |
| monlvl | 00659500 | -0x26C | 00659956 | 30 | 120 | 120 |
| monmode | 0065aef0 | -0x180 | 0065b18c | 18 | 52 | 52 |
| monplace | 00612750 | -0x144 | 00612caa | 1 | 2 | 2 |
| monpreset | 00659a10 | -0x44 | 00659a72 | 2 | 4 | 4 |
| monseq | 00659c60 | -0x78 | 00659d24 | 5 | 6 | 6 |
| monstats2 | 006571a0 | -0x9DC | 00658422 | 125 | 308 | 308 |
| montype | 00658520 | -0x90 | 00658615 | 6 | 12 | 12 |
| overlay | 00664150 | -0x208 | 00664514 | 25 | 132 | 132 |
| properties | 00638630 | -0x258 | 00638a84 | 29 | 46 | 46 |
| setitems | 00634dc0 | -0xCA0 | 00636651 | 92 | 440 | 440 |
| skillcalc | 00612750 | -0x194 | 00612d23 | 1 | 4 | 4 |
| skilldesc | 00613f80 | -0x94C | 006178e1 | 113 | 288 | 288 |
| skills | 00613f80 | -0x1BF8 | 0061787b | 238 | 572 | 572 |
| sounds | 00659bb0 | -0x28 | 00659c16 | 1 | 2 | 2 |
| states | 00618100 | -0x580 | 00618b7d | 69 | 60 | 60 |
| superuniques | 006552e0 | -0x1A4 | 006555f3 | 20 | 52 | 52 |
| uniqueappellation | 0065a400 | -0x28 | 0065a51c | 1 | 2 | 2 |
| uniqueitems | 006342b0 | -0x55C | 00634cea | 67 | 332 | 332 |
| uniqueprefix | 0065a400 | -0x28 | 0065a492 | 1 | 2 | 2 |
| uniquesuffix | 0065a400 | -0x28 | 0065a4d7 | 1 | 2 | 2 |
| uniquetitle | 0065a400 | -0x28 | 0065a44d | 1 | 2 | 2 |
| weapons | 006315d0 | -0xF34 | 00633357 | 193 | 424 | 424 |

## Registry, examples, and adoption

- The monolith accesses registry globals directly. `0x0096BC30` is the playerclass-table anchor, not a recovered pointer-to-structure global. Do not transplant the old D2Common RVA `0xA33F0`.
- Verified slots: states data/linker/count `0x0096BCEC/0x0096BCF0/0x0096BCF4`; skills `0x0096C7C8/0x0096C7CC/0x0096C7D0`; skilldesc `0x0096C7BC/0x0096C7C0/0x0096C7C4`.
- Shared items loader `0x006315D0` compiles weapons, armor, misc with one 193-column schema and concatenates records; counts `0x0096CA64/0x0096CA6C/0x0096CA74`, combined data `0x0096CA5C`.
- Column examples (`name@offset:bytes/type`): skills `skill@0:2/17`, `charclass@12:1/13`, `cost add@568:4/2`; states `state@0:2/17`, `missile@58:2/20`; all three item tables `flippyfile@0:32/1`, `multibuy@421:1/4` (two trailing bytes reserved).
- Additional schemas: books `name@0:2/22`, `bookspellcode@28:4/9`; experience `Amazon@0:4/2`, `ExpRatio@28:4/2`; lvlmaze `Level@0:4/2`, `Merge@24:4/2`; monseq `sequence@0:2/17`, `event@5:1/4`; montype `type@0:2/17`, `strplur@10:2/22`; properties `code@0:2/17`, `stat7@44:2/20`.
- Adoption: consume ordered facts in the appendix; allocate the verified explicit stride, retain holes, implement typed writes and linker-before-reference order, and dispatch custom callbacks separately. Do not guess schema from census value classes or round every record to four bytes.
- The raw descriptor recovery is complete for these 36 tables (1,628 nonterminal entries, including three copies of the shared items schema). This is not a working portable table compiler: formula bytecode, linker algorithms, absent-column defaults, row filtering and full callback grammar still need implementation/behavior tests.

## Evidence, limitations, and wrong turns

- Static-only research: no game boot; one Ghidra 12.1.4 auto-analysis (111 seconds), then cached, filtered exports. No whole-binary P-code export. The requested isolated project was removed after export.
- Ghidra comparison: **4,992 numeric slots + 1,664 names + 1,664 linkage slots, zero unresolved and zero mismatches**, including terminators. Facts and verification logs remain in ignored `build/astra-d2common-schema/`.
- Reproduce retained-evidence validation: `python3 build/astra-d2common-schema/verify.py`; real per-table output and build/guard tails are pasted in the outbox. `make poc test runtime` passed (exit 0).
- Wrong turns: static four-word/hash arrays were not present; first skills/monmode calls are linker/stub passes (2/4 bytes), not final 572/52-byte records. Selecting the full loaders resolves the ambiguity without fitting target sizes.
- [d2mods 62014](https://d2mods.info/forum/viewtopic.php?t=62014) is a version-sensitive registry discussion, not an excel column-descriptor dump. Its pointer/count labels disagree between posts; only independently verified addresses above are adopted.
- Cross-version agreement is measured: 1.14d exe versus 1.14b bin targets. Equal strides do not establish equal field contents. No byte-for-byte recompilation or row-count reproduction was attempted.
- Custom fields do not always have one contiguous width: monstats2 component selectors write count + 12 codes (and a shared aggregate), monpreset writes two fields, cube inputs/outputs address nested records. The cube output callback has repeat-dependent prefix/suffix writes; do not mistake its 84-byte container stride for its exact write width.
