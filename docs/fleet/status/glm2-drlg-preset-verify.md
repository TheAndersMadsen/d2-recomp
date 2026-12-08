# status — glm2-drlg-preset-verify (wave 44)

Date: 2026-10-08. Lane: verify the LEVEL-PRESET DATA WIRING from real game
data (excel bindings context + landed DS1 parser), bench #4 backfill.

## Verdict

DONE within the data-verification scope. 31 act-1 preset→DS1 resolutions
(19 `LvlPrest.LevelId` + 12 `Levels.SubType/SubTheme → LvlSub` row-index),
25/25 unique references found in the 1.14d archives (0 missing), 25/25 parse
cleanly through the landed `runtime/src/ds1.c`, and an independent Python
reader agrees on every one of 1,404 compared fields (0 mismatches). Evidence
bar (>=20 act-1 resolutions, per-reference table, C-vs-Python agreement
table, named failure classification — none needed, 0 failures) met.

## State

- Suite: `tests/glm_wave2/drlg_preset_verify_test.py` — 12 tests OK
  (6 truth-model on authored fixtures + 6 real tier), stdlib only,
  real tier SKIPs when staging absent.
- Sandbox: `build/glm2-drlg-preset-verify/run-001/` — 9 excel tables
  (levels/lvlprest from patch_d2+d2exp+d2data; lvlmaze/lvlsub/lvltypes from
  patch_d2), 25 DS1s (820,033 B), archive listings, sha256 provenance.
- Evidence: `build/glm2-drlg-preset-verify/preset_verify_evidence.json`
  (per-reference resolution rows, per-file agreement + hashes; no game
  bytes in tracked files).
- Gates: `make poc test runtime` exit 0; `tools/repo_guard.py tree` clean.

## Key facts pinned

- patch_d2 supplies 7 of the 25 tiles (all four town DS1s, cat_court,
  facade1, tri_town4, waypoint) — real 1.14d overrides of d2data content.
- DS1 versions: v18×21, v17×4; act=0 for all 25 (act-1, 0-based shape).
- Whole-harness-TSV FNV-1a-64 pinned: 5351249002359623842 (gcc==clang==rerun).

## Honest limits

- LvlSub row-index link is corroborated (in-range + resolvable), not
  asserted as engine semantics.
- `LevelId==0` presets (1,046 rows) and maze-room selection without
  LevelId links are algorithmic DRLG scope — excluded, counted.
- levels/lvlprest/lvlsub compiled-bin schemas are NOT in
  docs/fleet/D2COMMON_SCHEMA.md (36-table recovery); no bin layouts guessed.
