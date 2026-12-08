# DRLG_PRESET_VERIFY.md — level-preset data wiring vs real DS1s

Lane `glm2-drlg-preset-verify` (wave 44 bench #4), 2026-10-08. Data-
verification lane: resolves act-1 level-preset references from the REAL
excel tables to REAL DS1 files and proves the landed C parser
(`runtime/src/ds1.c`) agrees field-for-field with an independent Python
reader. NO engine/DRLG-generation semantics are claimed. Suite:
`tests/glm_wave2/drlg_preset_verify_test.py` (stdlib only; real tier SKIPs
when staging is absent).

## Data wiring verified (named links only)

Tables are read as self-describing txt (header + defaults + data rows) from
`data\global\excel\` of priv/game/1.14d via tools/mpq.py, precedence
`patch_d2 > d2exp > d2data`, provenance (archive + sha256) per file.
- chain A — `LvlPrest.LevelId == Levels.Id` with `Levels.Act == 0`
  (39 act-1 rows) → `File1..File6` = tileset-relative DS1 refs. 13 presets,
  **19 references** (town, cave treasures 2-5, crypt-countess, tower 2,
  monastery front, courtyards 1-2, cathedral, andariel, tristram).
- chain B — `Levels.SubType`/`SubTheme` = row indices into `LvlSub.txt`
  (no Id column; −1 = none) → the row's `File` = a DS1 ref. 12 references,
  6 files (border + waypoint/shrine pieces of Wilderness 1-6). Treated as
  CORROBORATED (all 12 indices land in range, all files exist) — engine
  semantics NOT asserted (schema gap below).
- `Levels.LevelType → LvlTypes.txt` resolves to DT1 tilesets (the DS1
  file-list companions), not to presets — recorded, not a preset chain.

## Resolution + parse + cross-check evidence (run-001)

31 resolutions / 25 unique refs → **25/25 found** (0 missing; patch_d2
overrides 7 files incl. all four town DS1s and tri_town4), 820,033 B staged
under gitignored `build/glm2-drlg-preset-verify/run-001/tiles/` (budget
64 files / 4 MB; `--stage` recreates; sha256 manifest in `provenance.json`).
All 25 parse OK through `d2r_ds1_from_file` (gcc AND clang,
`-Wall -Wextra -Werror`): v18×21 + v17×4 (178-byte waysmall.ds1 up to
134 KB borderborder.ds1), act=0 for all 25, wall layers 0-2, floor layers
1-2 (tri_town4 has 2), substitution types 0/1/2, NPC paths (5 per town DS1),
substitution groups with v18 unknown2. A generated C harness (links the
landed `runtime/src/ds1.c` only) prints token-keyed TSV: every scalar,
file-list string, object/subgroup/npc/path record, and FNV-1a-64 per parsed
layer grid. The independent Python reader (documented layout,
docs/reversing/MAP_ASSETS.md; same tolerant tail semantics) must agree on
EVERY field: **25/25 files, 1,404 fields, 0 mismatches** (element-wise
records + grid FNVs). Determinism: gcc == clang == rerun; whole-TSV
FNV-1a-64 pinned `5351249002359623842`; per-file sha256 in
`build/glm2-drlg-preset-verify/preset_verify_evidence.json`. Tag
consistency: file-count field == parsed strings; orientation bytes ≤ 25;
schema consumption within the documented tail tolerance; version/act
histograms pinned. The truth model is itself tested on authored synthetic
v3/v9/v15/v18 DS1s — no Blizzard bytes.

## VERIFY (repo root)

```sh
python3 tests/glm_wave2/drlg_preset_verify_test.py --stage   # rebuild sandbox
python3 tests/glm_wave2/drlg_preset_verify_test.py -v        # 12 tests OK
python3 tools/repo_guard.py tree && make poc test runtime    # clean / exit 0
```

## Scope, honesty, failures

- 0 missing refs, 0 parse failures, 0 mismatches — no failures to classify
  in this run; future drift fails loudly via the pins. Excluded (algorithmic
  DRLG selection, no named data link): 1,046 `LevelId==0` LvlPrest rows
  (e.g. Wild-Border prefabs) and act-1 maze levels without LevelId-linked
  presets (caves 1-5, crypts, barracks, jails, catacombs 1-3). 1.14d LoD
  tables only; 1.14b not staged, not claimed equal.
- Schema gap: docs/fleet/D2COMMON_SCHEMA.md covers 36 compiled tables but
  NOT levels/lvlprest/lvlsub — this lane reads txt headers, guessing no bin
  layouts (PROPOSALS in the outbox).
