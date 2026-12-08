# outbox — glm2-drlg-preset-verify (wave 44, bench #4 backfill)

FILES:
- tests/glm_wave2/drlg_preset_verify_test.py (new; the whole lane — stdlib
  unittest: independent Python DS1 reader + authored truth-model fixtures +
  excel wiring model + generated C harness linking runtime/src/ds1.c +
  `--stage`/`--record-pins` modes)
- docs/fleet/DRLG_PRESET_VERIFY.md (new; exactly 70 lines)
- docs/fleet/status/glm2-drlg-preset-verify.md (new)
- docs/fleet/outbox/glm2-drlg-preset-verify.md (this file)

No shared/runtime file touched (runtime/src/ds1.c, ds1.h, ds1_test.c,
Makefile, tools/mpq.py all READ-ONLY; harness is generated per run under
build/). Game bytes live only in gitignored
build/glm2-drlg-preset-verify/run-001/ (9 excel tables + 25 DS1s =
820,033 B, archive listings, provenance.json; READ-ONLY for the suite);
tracked evidence is counts/hashes/path names only.

## What was verified (data wiring, act 1, 1.14d LoD)

- chain A: `LvlPrest.LevelId == Levels.Id` (Levels.Act==0, 39 rows) →
  File1..File6 DS1 refs — 13 presets, 19 references.
- chain B: `Levels.SubType`/`SubTheme` → `LvlSub.txt` row index → File —
  12 references / 6 files. CORROBORATED (all indices in range, all files
  exist); engine semantics NOT asserted (LvlSub has no Id column and the
  schema docs do not cover these tables).
- 31 resolutions / 25 unique refs: 25/25 FOUND, 0 MISSING. patch_d2
  overrides 7 tiles (all four town DS1s, cat_court, facade1, tri_town4,
  waypoint) — real 1.14d override evidence vs d2data.
- 25/25 DS1s parse clean via landed `d2r_ds1_from_file`; v18×21 + v17×4,
  act=0 ×25, wall layers 0-2, floors 1-2 (tri_town4 has 2), subst 0/1/2,
  NPC paths (5 per town DS1), subgroups incl. v18 unknown2; edges covered
  (178-byte waysmall.ds1 … 134 KB borderborder.ds1).
- Independent cross-check (per the brief, gate for VERIFIED): generated C
  harness (runtime/src/ds1.c only, gcc AND clang -Wall -Wextra -Werror)
  vs the in-suite Python reader — **25/25 files, 1,404 fields compared,
  0 mismatches** (scalars, file lists, per-grid FNV-1a-64, element-wise
  object/subgroup/npc/path records).
- Determinism: gcc TSV == clang TSV == rerun; whole-TSV FNV-1a-64 pinned
  5351249002359623842 (`--record-pins` re-derives it); tag consistency:
  file-count field == parsed strings, orientation bytes ≤ 25, schema
  consumption within documented tail tolerance.

## VERIFY (repo root; real outputs)

```sh
python3 tests/glm_wave2/drlg_preset_verify_test.py --stage
# staged 9 excel tables + 25 tiles (820,033 B) under
#     build/glm2-drlg-preset-verify/run-001

python3 tests/glm_wave2/drlg_preset_verify_test.py -v | tail
#   field-level C==Python agreement: 25 files, 1404 fields compared, 0 mismatches
#   ----------------------------------------------------------------------
#   Ran 12 tests in 0.596s
#   OK

make poc test runtime; echo exit=$?
# exit=0   (tail: "PASS runtime/wavfile" … "PASS runtime/winshim")

python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Evidence file: build/glm2-drlg-preset-verify/preset_verify_evidence.json
(per-reference resolution table with chain/level/preset/archive; per-file
agreement table with size/sha256/fields_compared/mismatches — all 25 rows
0-mismatch). Per-run C harness artifacts: build/glm2-drlg-preset-verify/verify-*/

## STATUS: done (data-verification scope)

Honest notes: (1) chain B is corroborated, not proven engine semantics;
(2) `LevelId==0` presets (1,046 rows) and act-1 maze levels without
LevelId-linked presets (caves 1-5, crypts, barracks, jails, catacombs 1-3)
are excluded — their DS1 selection is algorithmic DRLG, not named data
links; (3) 1.14b tables were not staged — no cross-version claim; (4) zero
failures occurred in the final run, so there are no failure rows to
classify; mid-lane iterations (fixture/header bugs in my own new code)
were fixed before landing and are not evidence claims.

## PROPOSALS (files I do not own)

1. docs/fleet/D2COMMON_SCHEMA.md (astra-d2common-schema): the 36-table
   recovery does not cover levels/lvlprest/lvlsub/lvltypes — recovering
   those column schemas would let a successor lane verify the COMPILED side
   too (patch_d2.mpq already ships data\global\excel\lvlprest.bin,
   471,316 B, extractable with tools/mpq.py for a byte-level validation).
2. docs/reversing/MAP_ASSETS.md (map-assets owner): could record the
   observed act-1 facts — shipped preset DS1s in act 1 are v17/v18 only,
   act field=0 (0-based shape), orientation bytes ≤ 25 — as census data
   alongside the existing version-gate table.
3. Makefile: none needed (suite is standalone, like the other glm_wave2
   real-asset lanes; wiring it into `make test` would add a game-data
   dependency to the default gate — left out deliberately).

## NEXT

- Widen chain A to the classic (d2data-only) tables + the 1.14b image to
  diff preset→DS1 wiring across versions (same machinery, new staging dir).
- Recover the lvlprest.bin compiled layout (PROPOSAL 1) and validate the
  txt→bin compiler lane's emissions for this table against the real bin.
- Feed the 25 verified DS1s' parsed grids to map-compose/tile-blit lanes as
  known-good real inputs (townN1 already used by siblings; the other 24 are
  now equally verified).
