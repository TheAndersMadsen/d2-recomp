# status — glm2-txt-structure (wave 44, promoted bench lane)

Started: 2026-10-08. Scope: structure census of the 62 revert-named .txt
tables (REVERT_PROBE.md) feeding the future .txt→.bin data-table lane.

## Done

- `tools/txt_census.py` — extraction (budget-capped, via tools/mpq.py,
  read-only) + per-table census: encoding (utf-8/cp1252), delimiter,
  line endings, two-row-header convention check, column/row counts,
  ragged rows, NULL frequency, quoted/embedded-field oddities, observed
  per-column value classes; aggregates + cross-table vocabulary +
  per-family field-type map. Resumable fingerprint cache; SKIPs cleanly
  when probe/archive are absent; `--from-dir` mode for re-analysis.
- `tests/glm_wave2/txt_census_test.py` — 26 tests on synthetic TSV
  fixtures + real-sweep test (SKIP w/o inputs): PASS.
- Real run-001: 62/62 extracted (2,850,189 B), 17,104 data rows, 3,235
  columns, 50.24% empty cells; all tab-delimited; 0 ragged rows; 60
  utf-8 / 2 cp1252; **0/62 "Expansion" row-2 marker rows** (the classic
  lore does not hold for this patch set — row 2 is real data everywhere);
  11 quoted tables (no embedded tabs/newlines); vocabulary 2,554 names;
  value classes 1,434 int / 579 flag / 832 string / 389 all-empty /
  1 float (treasureclassex DropChance).
- `docs/fleet/TXT_CENSUS.md` (75/80 lines) — headline, observed
  convention, family census + all 62 tables as `cols×rows`, vocabulary
  highlights, field-type map per table class for the .bin lane.
- Key schema facts: monstats (255 cols) and monstats2 (126 cols) share
  only `Id` (complementary, must merge by row key); armor.txt repeats
  `mindam`/`maxdam` column names; `*eol` sentinel column in 14 tables.

## State

Lane complete. Game bytes only under `build/glm2-txt-census/` (extract/
+census.json+md, gitignored); tracked files carry names/counts only.
