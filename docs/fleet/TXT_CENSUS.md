# TXT_CENSUS — structure census of the 62 revert-named 1.14b excel tables

Lane: wave 44 `glm2-txt-structure`. REVERT_PROBE.md named all 123 NOFMT
blocks; the 62 `.txt` under `data\global\excel\` are the game's Excel-style
data tables (formats.md §7: .txt → D2Common compiles → .bin); driver
`tools/txt_census.py`, full facts in gitignored `build/glm2-txt-census/`.
## Headline (run-001, 2026-10-08)
**62/62 extracted (2,850,189 B) · 17,104 data rows · 3,235 columns ·
50.24% empty cells · 62/62 tab-delimited · 0 ragged rows · 60 utf-8 / 2
cp1252 (objects, uniqueitems) · 0/62 "Expansion" row-2 markers · 11
quoted tables · 2,554 distinct column names.**
    python3 tools/txt_census.py --out-dir build/glm2-txt-census/run-001
    python3 tests/glm_wave2/txt_census_test.py  # 26 tests; real sweep SKIPS w/o inputs
## Two-row header convention AS OBSERVED (corrects the usual lore)
- Row 1 is the column-name row in **62/62** tables; CRLF, trailing
  newline, no ragged rows; 11 tables quote fields, zero embedded
  tabs/newlines in quotes (quoting is cosmetic).
- Row 2 is a real data row in **62/62** — the classic "Expansion" marker
  second row (formats.md §7 lore, from classic d2exp tables) does NOT
  occur in this patch set. `books.txt` row 2 starts `unused`; `armor.txt`
  row 2 is `Cap/hat`. `Expansion`/`Beta` appear as *column names* in
  levels.txt. Readers must test row 2's first cell, never assume.
## Census (per family; `c×r` = columns × data rows)

| family | tables | Σcols | Σrows | int/flag/string/empty cols |
|---|---:|---:|---:|---|
| monstats-class | 13 | 606 | 3,197 | 262/104/140/100 |
| item-base-class | 11 | 784 | 1,520 | 396/178/139/71 |
| affix-unique-class | 11 | 372 | 3,065 | 160/27/129/55 |
| world-object-class | 9 | 393 | 6,086 | 157/106/44/86 |
| skill-missile-class | 6 | 617 | 1,563 | 215/109/257/36 |
| char-class | 7 | 228 | 289 | 124/24/47/33 |
| level-class | 5 | 235 | 1,384 | 120/31/76/8 |
monai 10c×148r monequip 13×45 monlvl 31×111 monmode 3×16 monplace 1×37
monpreset 2×229 monprop 92×13 monseq 6×1010 monsounds 41×141 monstats
**255×735** monstats2 **126×610** montype 7×59 monumod 19×43‖armor
**164×203** books 11×3 compcode 2×115 gems 41×69 inventory 73×33
itemratio 20×6 itemstatcost 53×359 itemtypes 37×104 misc **168×152**
runes 49×169 weapons **166×307**‖magicprefix 41×670 magicsuffix 39×748
setitems 94×128 sets 69×33 superuniques 21×67 treasureclassex **33×853**
uniqueappellation 1×25 uniqueitems **70×403** uniqueprefix 1×53
uniquesuffix 1×69 uniquetitle 2×16‖cubemain 105×151 elemtypes 2×13
events 2×13 objects **160×574** overlay 26×294 properties 36×269 shrines
13×23 soundenviron 24×50 sounds **25×4699**‖misscalc 2×43 missiles
**171×684** skillcalc 2×73 skilldesc 114×221 skills **256×357** states
72×185‖charstats 79×8 difficultylevels 23×3 experience 9×101 hireling
73×120 npc 19×17 pettype 22×20 plrmode 3×20‖levels **140×138** lvlmaze
9×82 lvlprest **25×1092** lvlsub 24×35 lvltypes 37×37 (largest: sounds,
widest: skills)
## Cross-table vocabulary highlights
- Top recurring columns: `Name` 17 tables, `*eol` 14, `code` 11,
  `version` 10, `Id` 10, `name` 7, `Beta` 7, `rarity` 6, `eol` 6 —
  `*eol`/`eol` are the classic row-end sentinel columns, usable to
  validate row shape; armor/weapons/misc share `code`, `namestr`,
  `flippyfile`, `invfile`, `dropsound`, `usesound`, SizeX/SizeY columns.
- **monstats (255 cols) and monstats2 (126 cols) share exactly one
  column: `Id`** — complementary halves of one monster schema (classic vs
  expansion columns), not duplicates; the .bin lane must merge by row key.
- Quirks: armor.txt repeats `mindam`/`maxdam` column names; 11 tables
  quote fields (worst: monstats2 1,460 quote chars); treasureclassex
  `DropChance` is the only float column in all 62.
## What the .bin/data-table lane needs (field-type evidence)
Observed value classes over all 3,235 columns: **1,434 int, 579
flag(0|1), 832 string, 389 all-empty, 1 float**. int/flag ≈ 62% of
instances in every family → .bin records are mostly packed integers
(formats.md §7); strings cluster where names/codes/descs live
(skill-missile 257, affix-unique 129) → u32 string-pool offsets; 389
all-empty columns (worst cells: states 91%, monprop 90.3%, cubemain
88.5%) still occupy .bin record space — the exe schema is fixed
regardless of data presence; model as reserved. Authoritative
per-column binary types remain exe-internal; this census is the
observed prior per table class to validate any lifted schema against.
Full per-table + per-column facts (sha256, empties, classes):
`build/glm2-txt-census/run-001/census.{json,md}` — regenerate with the
command above (resumable cache; unique dirs per run).
