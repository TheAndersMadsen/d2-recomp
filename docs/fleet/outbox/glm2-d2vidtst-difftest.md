# outbox — glm2-d2vidtst-difftest (wave 44, bench)

FILES:
- tests/glm_wave2/d2vidtst_difftest_test.py (owned, new; 19 fast tests:
  the selection recipe on synthetic census data in the ZERO-ORDINAL
  mode incl. the sizing note (nonleaf 16 -> 20; a zero-ordinal module
  clears the >=40-row bar on census strata alone: 0+0+12+12+20 = 44),
  real PE facts (EXE not DLL — characteristics DLL bit CLEAR, image
  base 0x400000, entrypoint 0x406c4e, export RVA 0, the recorded
  7-DLL import set) when the sandbox is present, 1.14d provenance incl.
  a live patch.lst rescan via tools/intake.py + a no-D2VidTst.dll-in-
  either-tree walk, corpus artifacts SKIP-not-fail: selection shapes,
  prepared jsonl == selection, verdict table 41/3/0 at `--prefix
  20001`, zero-unexplained-DIVERGED invariant + the 3 named non-pass
  rows' seed pins, static-CRT verified bodies, op coverage 39/39 over
  VERIFIED rows, rerun stability x2 (verdicts AND per-seed outcomes),
  probe budget stability with the honest _strncpy PF-flip pin +
  determinism x2, 3760 -> 3804 delta)
- docs/fleet/D2VIDTST_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2vidtst-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2vidtst-difftest/ (regenerable;
  no game bytes tracked anywhere): sandbox reflink D2VidTst.exe (sha256
  `4143fef1a244eee8…` == priv, 163,840 B), patch_lst_scan.json,
  d2vidtst_census.json, select_d2vidtst.py + d2v1_*.txt strata +
  all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + PE/census/selection/prepare/run facts),
  d2v1_pcode.json (filtered export, persistent project
  d2vidtst114b-b44), d2vidtst_meta.json, prepared d2vidtst/,
  d2v1-run{1,2,3}/ (runs), probe-seeds8/ + probe-r2/ (3 rows x 8 seeds
  x prefix 40001), d2v1_tables.md (scale.py report roll-up),
  run{1,2,3}.log, census/pcode/meta export logs, gate log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 state
  (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259df26c768`, lifter/runtime `a1eff3f044d9`)

VERIFY:
- python3 tests/glm_wave2/d2vidtst_difftest_test.py
  -> Ran 19 tests in 0.161s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.542s — OK (harness untouched)
- corpus (d2v1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  VERIFIED-IDENTICAL 41 (93.2%) / UNTRIAGED-LIVENESS 3 / RECORD-ARTIFACT
  0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum small 12/12, nonleaf
  18/20, medium 11/12; mean pass coverage 65.2% (9 rows at 100%);
  op-type coverage 100% (39/39 distinct ops in VERIFIED rows); 37/44
  run a seed to function end
- rerun stability x2: d2v1-run2 + d2v1-run3 (fresh workdirs) == run1 on
  all 44 verdicts AND per-seed outcomes
- the non-pass rows (all named): `_strncpy 0x406b50` (medium; seed 2,
  full 20001-insn prefix), `_memset 0x40a890` (medium; seeds 0/1,
  24/37-insn windows) — the recurring static-CRT budget-edge pair, now
  FIFTH module wide (D2Win, Fog, D2Glide, D2Net, D2VidTst) — and
  `FUN_0040e15a` (nonleaf; seed 1 a lifted `sub` record after
  0x40e15d UNSAT for its own CF/OF/PF/SF images, the FLAG_POLICY class;
  seed 2 a 19054-insn prefix; seeds 0/3 pass). Zero DIVERGED anywhere
- probe (probe-seeds8, 24 seed pairs at --seeds 8 --prefix 40001;
  probe-r2 fresh rerun identical): zero flags/lift-trap seeds anywhere;
  one HONEST budget-edge finding: `_strncpy` seed 2 exits its class
  (UL -> fail, PF-image divergence right after 0x406b76 — the D2Glide
  _strncpy PF-flip shape, stream identical up to the site);
  `FUN_0040e15a` seed 2 flips UL -> inconclusive (prefix-boundary
  log-length tie, no divergence claim); `_memset` gains 4 UL seeds
  (4-7); run1's seeds 0-3 otherwise stable
- delta vs the canonical combined corpus (CANONICAL_CORPUS_REPORT.md,
  refresh-4, landed): 3760 (40 families / 21 PEs) combined before;
  +44 -> **3804 combined after** (3605 V / 48 VD / 96 UL / 38 RA / 11
  D classified / 2 INC / 4 UNSUP). D2VidTst module corpus 0 -> 44; the
  corpus's 22nd distinct PE. Post-refresh same-PE widenings (d2glide-w2,
  d2net-w2, d2gdi-w2) NOT folded (canonical refresh lanes' job)
- 1.14d provenance (the brief's provenance-first question, answered
  with a correction): priv/game/1.14d MANIFEST has no D2VidTst row and
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 vidtst targets — BUT the module
  ships as **D2VidTst.exe**, not D2VidTst.dll: no D2VidTst.dll exists
  in the 1.14b tree, the 1.14d tree, or either patch installer. A 1.14d
  install runs the base-install 1.14b D2VidTst.exe bytes verified here
  (the base-install carryover finding, now 15 modules wide)
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched); python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar met with honest numbers: 44 new D2VidTst
rows (>= 40 required), 5 frozen strata (two empty by the family-first
zero-export structure), verdict table above, delta table vs the
canonical 3760-row corpus, rerun stable x2, ZERO unexplained DIVERGED
(zero fail/flags/lift-trap at the pinned budget; the 3 non-pass rows
carry named sites + classes + the doubled-budget probe with one named,
deterministic _strncpy PF flip). The module did NOT resist the harness:
93.2% verified, 6 of 8 static-CRT bodies verified (the _strncpy/_memset
pair budget-edge), the single BRANCHIND resolved. Provenance-first
delivered with an honest scope correction: D2VidTst.dll does not exist;
the video-test module is the base-install 1.14b D2VidTst.exe,
sha256-pinned, unpatched by both 1.14d installers.

PROPOSALS:
1. difftest-lane successors: the untouched D2VidTst surface is large —
   149 non-leaf census bodies <= 200 insns beyond the 20 picked, 21
   census leaves <= 200 beyond the strata (45 pool - 24 picked), 5
   over-400 bodies, 20 float-hinted bodies for an explicit fp80 float
   stratum (the d2common-widen2/d2sound-widen2 recipe applies
   unchanged), plus the PE entrypoint 0x406c4e (81 insns, 13 calls) as
   a documented entry-adjacent row. select_d2vidtst.py + the frozen
   census reuse needs no new tooling; the persistent project
   d2vidtst114b-b44 makes any re-export seconds-cheap.
2. lifter owners (pcodelift.py): `FUN_0040e15a` seed 1 adds another
   "UNSAT `sub` record after its own entry" specimen (record at
   0x40e15d, the body's third instruction) to the cross-module
   stale-record class (storm ord 492/494, d2common 0x6fdc8ed0/
   0x6fd6a210, d2win 0x6f90c380, fog 0x6ff62b60). No comparator change
   made by this lane.
3. canonical roll-up: the next canonical refresh should fold d2vidtst-w1
   (+44) alongside any landed same-PE widenings — this lane's delta
   table carries the exact row to add (3804 = 3760+44). The zero-export
   EXE shape is also the natural fit for the wave-44 "census-missing
   ordinal" Ghidra re-creation machinery: D2VidTst has zero ordinals to
   re-create, so a w2 round is purely census-pool widening.
4. naming: fleet docs that say "D2VidTst.dll" should say D2VidTst.exe
   (this outbox + D2VIDTST_MODULE_DIFFTEST.md are the correction
   record; no other doc names the module).

NEXT: with D2VidTst landed, every remaining PC-100x binary has a
differential stratum except none — the module graph now covers all 21
prior PEs plus this 22nd. Strongest follow-ons: (a) canonical-refresh-5
pinning 3804 (data-only, fast); (b) `d2vidtst-widen2` per PROPOSALS 1
(159-body non-leaf pool + float stratum); (c) if a 23rd family is
wanted, the only un-probed executables left in PC-100x are the
patcher-side tools — lower value than widening the existing 22.
