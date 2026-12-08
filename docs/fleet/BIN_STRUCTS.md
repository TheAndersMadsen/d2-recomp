# BIN_STRUCTS — per-table struct maps: census classes vs real 1.14b .bins

Lane: wave 44 `glm2-txt-bin-structs`. Inputs (read-only): TXT_CENSUS
`census.json` + REVERT_PROBE `probe.json` (42 named `.bin` members).
Driver `tools/bin_struct_map.py`; gitignored outputs under
`build/glm2-txt-bin/` (bins, JSON per-column maps, MD).

## HEADLINE (run-001, 2026-10-08; extraction 1,187,156 B in 0.3 s)

**JOINED 36/42 named .bins · payloads 36/36 · count: 25 exact + 11 rows−1
= 36/36 explained · body÷count divisible 36/36 → derived record sizes
exact · word-model size match 0/36 · best class-cost fit 11/36 · shapes:
4 tables = bare u16 row index, 4 = inline ASCII.**

## Method

Census class → prior type (`int→s32`, `float→f32`, `flag→u8` bitfield,
`string→u32` pool offset, `empty→u32` reserved; unknown excluded+flagged);
predicted record size = Σ priors + ceil-to-4. Join `.txt`↔`.bin` by stem
(36 pair); extract real payloads budget-capped via `tools/mpq.py`;
validate: u16[0] count vs census rows; record size DERIVED as
`(size−4)/count` when divisible (1.14b bins carry **no record-length
field**: u16[1]=0 in 36/36) vs predicted; best per-class byte-cost model
fitted over derived sizes; record-shape sniff.

## Per-table map (cols i/f/s/e; dv=derived rec B; pa=predicted aligned; count E=xact/D=rows−1; size M=atch/m=ismatch)

| table | cols i/f/s/e | rows→cnt | dv | pa | cnt/sz | shape |
|---|---|---|---:|---:|---|---|
| armor | 64/60/17/23 | 203→202 | 424 | 476 | D/m | |
| books | 4/1/6/0 | 3→3 | 32 | 44 | E/m | |
| compcode | 0/0/2/0 | 115→115 | 4 | 8 | E/m | ascii-inline |
| cubemain | 15/3/13/74 | 151→151 | 328 | 412 | E/m | |
| elemtypes | 0/0/2/0 | 13→13 | 4 | 8 | E/m | ascii-inline |
| events | 0/0/2/0 | 13→13 | 2 | 8 | E/m | u16-index |
| experience | 8/0/1/0 | 101→101 | 32 | 36 | E/m | |
| itemratio | 16/3/1/0 | 6→6 | 68 | 72 | E/m | |
| lvlmaze | 7/1/1/0 | 82→81 | 28 | 36 | D/m | |
| magicsuffix | 15/7/16/1 | 748→747 | 144 | 136 | D/m | |
| misc | 88/29/25/26 | 152→151 | 424 | 588 | D/m | |
| misscalc | 0/0/2/0 | 43→43 | 4 | 8 | E/m | ascii-inline |
| monai | 0/1/9/0 | 148→148 | 2 | 40 | E/m | u16-index |
| monequip | 4/2/7/0 | 45→45 | 28 | 48 | E/m | |
| monlvl | 31/0/0/0 | 111→111 | 120 | 124 | E/m | |
| monmode | 0/0/3/0 | 16→16 | 52 | 12 | E/m | |
| monplace | 0/0/1/0 | 37→37 | 2 | 4 | E/m | u16-index |
| monpreset | 1/0/1/0 | 229→229 | 4 | 8 | E/m | |
| monseq | 2/1/2/1 | 1010→1010 | 6 | 24 | E/m | |
| monstats2 | 43/57/22/4 | 610→609 | 308 | 336 | D/m | |
| montype | 0/1/5/1 | 59→59 | 12 | 28 | E/m | |
| overlay | 18/5/3/0 | 294→293 | 132 | 92 | D/m | |
| properties | 8/3/13/12 | 269→268 | 46 | 136 | D/m | |
| setitems | 38/1/22/33 | 128→127 | 440 | 376 | D/m | |
| skillcalc | 0/0/2/0 | 73→73 | 4 | 8 | E/m | ascii-inline |
| skilldesc | 28/1/75/10 | 221→221 | 288 | 456 | E/m | |
| skills | 83/40/114/19 | 357→357 | 572 | 904 | E/m | |
| sounds | 13/10/2/0 | 4699→4699 | 2 | 72 | E/m | u16-index |
| states | 13/42/16/1 | 185→185 | 60 | 164 | E/m | |
| superuniques | 9/5/7/0 | 67→66 | 52 | 72 | D/m | |
| uniqueappellation | 0/0/1/0 | 25→25 | 2 | 4 | E/m | |
| uniqueitems | 28/5/28/9 | 403→402 | 332 | 268 | D/m | |
| uniqueprefix | 0/0/1/0 | 53→53 | 2 | 4 | E/m | |
| uniquesuffix | 0/0/1/0 | 69→69 | 2 | 4 | E/m | |
| uniquetitle | 0/0/2/0 | 16→16 | 2 | 8 | E/m | |
| weapons | 91/42/21/12 | 307→306 | 424 | 540 | D/m | |

No-census bins (6): the `*code` four have non-`u16-count` headers
(different sub-format); `leveldefs.bin` (137×156 B, divisible) is almost
certainly `levels.txt` (138 rows) renamed; `automagic.txt` is not among
the 62 patch txts; 26/62 txts ship no .bin here.

## Value for the D2Common data-table lane

Derived record sizes are real, exact targets (e.g. skills 572 B,
monstats2 308 B, armor/weapons/misc 424 B, states 60 B);
`struct_map.json` holds per-column class→type priors — the skeleton to
annotate when the exe's internal schema (ground truth) is lifted; the
count axis is a schema fingerprint any future .bin writer must
reproduce; shapes prove strings are NOT always u32 pool offsets.

## Honesty notes

The class→type map is a heuristic prior; the exe schema SUBSETS columns
(sounds: 25 txt cols → 2 B record) and picks per-column widths (monmode:
3 string cols → 52 B) — 0/36 word-model, 11/36 best-fit means the
census narrows the search, it does not replace the schema. §7's "u16
record length ÷ 4" is 0 in all 36 joined bins (1.10-era lore; correction
proposed, file not owned). 11 tables compile one row out, not
predictable from content classes. No Blizzard bytes in tracked files —
payloads/maps/hashes stay under `build/glm2-txt-bin/`.

## Reproduce
    python3 tools/bin_struct_map.py --out-dir build/glm2-txt-bin/run-001
    python3 tests/glm_wave2/bin_struct_map_test.py  # 28 tests; real tier SKIPS
