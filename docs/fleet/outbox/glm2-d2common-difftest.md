# outbox — glm2-d2common-difftest (wave 44, bench #38)

FILES:
- tests/glm_wave2/d2common_difftest_test.py (owned, new; 18 fast tests:
  selection recipe on synthetic fixtures, real export-directory facts
  incl. the alias collapse (1246 slots -> 1230 unique VAs), 1.14d
  provenance incl. a live patch.lst rescan, corpus artifacts with
  SKIP-not-fail, selection row/uniqueness shapes, prepared jsonl ==
  selection, verdict table 273/4/2/1 at `--prefix 20001`,
  zero-unexplained-DIVERGED invariant, the fail row's seed + triage
  pins, the 48-seed reduction pins, op coverage 39/39 over VERIFIED
  rows, rerun stability x2, probe budget stability, 863 -> 1143 delta)
- docs/fleet/D2COMMON_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2common-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2common-difftest/: sandbox reflink
  D2Common.dll (sha256 `646f0dc49a50…` == priv, 700,473 B),
  d2common_census.json, select_d2common.py + d2c1_*.txt strata +
  all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + tool state), d2c1_pcode.json (filtered export,
  persistent project d2common114b-b44), prepared d2common/,
  d2c1-run{1,2,3}/ (runs), diag-10621/ + diag-10621-s12/ (12- and
  48-seed reductions), probe-seeds8/ + probe-seeds8b/ (budget probes),
  d2c1_tables.md, run{1,2,3}.log (run1 tee'd via the d2c1-run1-log
  workdir — byte-identical verdicts to d2c1-run1; run.py exits non-zero
  by design while a fail verdict exists, all three runs alike),
  census/pcode export logs, gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs (run.py `20180a04…`,
  compare.py `bc4146d6…`, scale.py `3096995e…`, pcodelift.py
  `fc227259df26c768`, lifter/runtime `a1eff3f044d9` — same as
  storm-widen3's runs)

VERIFY:
- python3 tests/glm_wave2/d2common_difftest_test.py
  -> Ran 18 tests in 0.316s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.530s — OK (harness untouched)
- corpus (d2c1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2common | 273 | 4 | 2 | 1 | 280 |
  VERIFIED-IDENTICAL 273 (97.5%) / UNTRIAGED-LIVENESS 4 / RECORD-ARTIFACT
  2 / DIVERGED 1 (explained) / UNSUPPORTED-OPS 0; per stratum ord_leaf
  233/233, small 12/12, nonleaf 8/8, ord_call 11/15, medium 9/12; mean
  pass coverage 82.8%; op-type coverage 100% (39/39 distinct ops in
  VERIFIED rows); 239/280 run a seed to function end
- rerun stability x2: d2c1-run2 + d2c1-run3 (fresh workdirs) == run1 on
  all 280 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the single DIVERGED row 0x6fd75d10 (ord 10621), explained: seed 1's
  only difference is the CF image after the `test` @ `0x6fd75d3d`
  (triage: trace 47/47 equal, write null, no pc/GPR/control diffs; the
  suspect op is the test's own dead `CF = COPY #0x0` elision; the stale
  image descends from the `shl` records at `0x6fd75d35`). 48-seed
  reduction (diag-10621 + diag-10621-s12): 29 pass / 13 record-artifacts
  ALL naming the SAME `shl` producer (policy-proven UNSAT PF/SF) / 2
  flag-image fails at the adjacent `test` / 4 HL-003 inconclusive —
  the storm ord-492 stale lifted flag-record class, not a
  function-semantics divergence. Probe (56 seed-pairs at --seeds 8
  --prefix 40001): no seed exits the classified classes; the site
  persists at doubled budget
- delta vs the 863-row all-track roll-up: +280 -> 1143 rows (1065 V /
  55 UL / 7 RA / 1 INC / 11 classified D / 4 UO); D2Common module
  corpus 0 -> 280
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2Common.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 d2common targets — the
  sandbox's 1.14b D2Common.dll IS the D2Common.dll a 1.14d install
  runs (base-install reuse, now proven for three DLLs)
- export-table surprise, documented: 1246 code-bearing ordinal slots
  resolve to only 1230 unique code VAs — 12 VAs are exported under
  2-4 ordinals each (16 surplus rows, e.g. `0x6fdc1040` under ords
  10139/10140/10238/10916); another 16 ordinal VAs have no Ghidra
  function entry. The frozen ord_leaf stratum (ALL 245 census-leaf
  ordinal rows) collapses to 233 unique bodies; the run verified 280
  unique bodies total. Zero recipe deviation: the dedupe is the
  exporter's entry filter, and the alias map is pinned in
  selection.json + the test
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar exceeded with honest numbers: 280 new
D2Common rows (>= 40 required), 5 frozen strata, verdict table above,
delta table vs the 863-row all-track roll-up, rerun stable x2, ZERO
unexplained DIVERGED (the one DIVERGED row carries a named site + class
+ 48-seed reduction at a single producer pair). D2Common functions did
NOT resist the harness: the entire <=400-insn census-leaf ordinal
surface (233 bodies) verified 100%, including the 2 Ghidra-identified
static-CRT bodies (`_strncpy`, `_strlen`) and 8/8 resolved BRANCHIND
records across 7 functions (36 table targets, largest a 10-target
switch in `0x6fda76a0`). The mission's "which D2Common.dll
bytes a 1.14d install loads" question is answered by evidence, not
assumption: no MANIFEST row, zero patch.lst targets — base-install
1.14b bytes, sha256-pinned.

PROPOSALS:
1. difftest-lane successors: the untouched surface is huge — 979
   non-leaf ordinals <=400 insns (the ord_call band sampled 15), 6
   ordinals >400 insns, and ~700 census non-ordinal bodies; the
   select_d2common.py recipe + frozen census reuse needs no new
   tooling. A `d2common-widen2` could take a wide non-leaf ordinal band
   (the gameexe-widen recipe applies unchanged) plus the 20
   float-hinted census bodies (none selected this lane).
2. lifter owners (pcodelift.py): ord 10621's `shl`-record neighborhood
   (0x6fd75d35 -> 0x6fd75d3d) is the cleanest cross-module specimen yet
   of the stale flag-record emit class — 13/48 seeds prove the record
   UNSAT at ONE producer and the two fail seeds show its stale image
   surfacing at the NEXT flag-writing instruction. The DEADFLAG_
   COMPARATOR.md judge-widening (later differing images of a
   stream-identical prefix) would reclassify both fail seeds
   automatically; no comparator change made by this lane.
3. the deadflag lever stays default-policy here (historical): zero
   rows were upgraded to VERIFIED-DEADFLAG; any successor upgrading the
   4 budget-edge rows must freeze witnesses per DEADFLAG_COMPARATOR.md.
4. canonical roll-up: this lane's delta table was computed from the
   surviving family reports (game-r5 + dsetup-recover + storm x5 +
   d2game x2 run1s); bench #39's single canonical report would pin the
   denominators in one place (the game.exe corpus is still referenced
   as its round-5 530-row snapshot).

NEXT: `d2common-widen2` on the non-leaf ordinal bands (rows are cheap:
280 rows cost ~10 s of emu wall; the export+prepare pipeline is the
only fixed cost), or point the recipe at D2Client.dll / D2Win.dll /
D2Net.dll / Fog.dll (all in the 1.14b tree, same zero-new-machinery
path). The D2Common data-table vertical (BIN_STRUCTS / D2COMMON_SCHEMA /
EXCEL_COMPILE) now has its logic-module beachhead to diff against.
