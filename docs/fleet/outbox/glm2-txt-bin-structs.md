# outbox — glm2-txt-bin-structs (wave 44)

FILES:
- tools/bin_struct_map.py (new)
- tests/glm_wave2/bin_struct_map_test.py (new)
- docs/fleet/BIN_STRUCTS.md (new)
- docs/fleet/status/glm2-txt-bin-structs.md (new)
- build/glm2-txt-bin/run-001/** (gitignored outputs: struct_map.{json,md},
  bins/*.bin — 36 real 1.14b payloads, 1,187,156 B)

VERIFY:
- python3 tests/glm_wave2/bin_struct_map_test.py
  -> Ran 28 tests ... OK (real tier SKIPs without staged inputs; runs for
  real when build/glm2-txt-bin/run-001/bins exists)
- python3 tools/bin_struct_map.py --out-dir build/glm2-txt-bin/run-001
  -> JOINED 36/42 named .bins · payloads 36/36 · count exact 25 + rows-1
  11 · body÷count divisible 36/36 · word-model size match 0/36 · best
  class-cost fit 11/36 (int=2 flag=0 string=2 empty=2 B)  [0.3 s wall,
  1,187,156 B of the 600 s / 8 MiB budget]
- make poc test runtime (tail below)
- python3 tools/repo_guard.py tree -> clean

STATUS: done. Validated what validates (count axis 36/36, divisibility
36/36 → exact derived record sizes), measured what doesn't (class-prior
word model 0/36; best-fit 11/36 — exe schema subsets columns/picks
widths, documented honestly).

PROPOSALS:
1. docs/research/formats.md §7 (not owned): the "u16 record length ÷ 4"
   header field is 0 in ALL 36 census-joined 1.14b .bins; record size is
   exe-schema-implied there. Also: strings are NOT always u32 pool
   offsets in 1.14b bins (events/monai/monplace/sounds bins are bare
   u16 row-index arrays; compcode/elemtypes/misscalc/skillcalc are
   inline char[4] ASCII).
2. TXT_CENSUS.md addendum idea (owner lane): 11 tables compile exactly
   one row out (rows−1) and the dropped row is not predictable from
   content classes — worth a per-row semantics note for the D2Common
   lane.
3. Future schema lane: adopt `build/glm2-txt-bin/run-001/
   struct_map.json` per-column priors + the 36 derived record sizes as
   the size targets for one-C-struct-per-table.

NEXT: lift the exe's per-table column compiler tables (Ghidra on
D2Common/Game.exe, d2mods 62014 lore as search prior) and pin them by
the derived sizes + count fingerprints recorded here.
