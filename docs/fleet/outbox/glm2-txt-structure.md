# outbox — glm2-txt-structure

FILES:
- tools/txt_census.py (new)
- tests/glm_wave2/txt_census_test.py (new; 26 tests PASS)
- docs/fleet/TXT_CENSUS.md (new; 75/80 lines)
- docs/fleet/status/glm2-txt-structure.md (new)

VERIFY:
- python3 tests/glm_wave2/txt_census_test.py → "Ran 26 tests ... OK"
  (incl. real sweep of all 62 tables; SKIPS when inputs absent)
- python3 tools/txt_census.py --out-dir build/glm2-txt-census/run-001
  → HEADLINE tables=62 data-rows=17,104 columns=3,235 empty-cells=50.24%
  encodings={'utf-8': 60, 'cp1252': 2} delimiters={'tab': 62}
  expansion-rows=0 ragged-tables=0 quoted-tables=11 vocab=2554
- make poc test runtime → green (pasted in final report)
- python3 tools/repo_guard.py tree → clean

STATUS: done.

HEADLINE FACTS for the data-table lane:
1. Two-row header lore does NOT hold here: 0/62 patch tables carry an
   "Expansion" row-2 marker; row 2 is always real data. Check first cell,
   never assume. (PROPOSAL: formats.md §7 wording tweak — not owned.)
2. monstats(255c) + monstats2(126c) share only `Id` → merge by row key.
3. Value classes observed: 1,434 int / 579 flag / 832 string / 389
   all-empty / 1 float — struct-map prior per table family in doc.

PROPOSALS:
- docs/research/formats.md §7: note that the 1.14b patch_d2 excel tables
  have no Expansion second row (lore applies to classic d2exp tables).
- Makefile test target: txt_census_test.py could join the tracked suite
  (stdlib-only, SKIPs without inputs) — Makefile not owned.

NEXT: the .bin lane should start from the 42 named .bin members
(armor.bin already spot-checked by revert-probe) and validate its
per-table struct map against this census's per-column classes
(build/glm2-txt-census/run-001/census.json).
