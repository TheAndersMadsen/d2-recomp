# outbox — glm2-storm-widen3 (wave 44, bench #35)

FILES:
- tests/glm_wave2/storm_widen3_test.py (owned, new; 14 fast tests:
  block-selection recipe on synthetic fixtures incl. the non-census
  export-alias case, real export-directory facts + sandbox==priv
  sha256 + the block's slot shape, corpus artifacts with SKIP-not-fail,
  selection denominators pinned (21/15/6/2/1 -> 12), verdict table
  12 pass / 0 everything, zero-unexplained-DIVERGED invariant, op
  coverage 39/39, rerun stability x2 (verdicts AND per-seed), 8-seed
  probe pins incl. seeds 0-3 == run1 window, Storm module corpus delta
  167 -> 179)
- docs/fleet/STORM_WIDEN3.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-storm-widen3.md (owned, new)
- this outbox
- untracked scratch under build/glm2-storm-widen3/: sandbox reflink
  Storm.dll (sha256 `602dcd199e9f…` == priv, 266,280 B),
  select_storm_widen3.py + selection.json (with per-block denominators)
  + all_entries.txt + stormw3_block_561_581.txt, pcode_export.log,
  stormw3_pcode.json (filtered export, persistent project
  storm114b-b24 reused), prepared storm-widen3/, stormw3-run{1,2,3}/,
  probe-seeds8/, stormw3_tables.md + report_rollup.log,
  tool_state_{run1,end}.txt, run{1,2,3}.log, probe-seeds8.log,
  gate_{poc_test,runtime}.log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane. Comparator state: the
  RUNNING deadflag lane's compare.py/scale.py did NOT change under any
  of my runs — sha256s at run1 and at lane end are identical
  (build/glm2-storm-widen3/tool_state_{run1,end}.txt); every verdict
  above was produced under one tool state: run.py
  `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259df26c768`, lifter/runtime `a1eff3f044d9`
  (same pcodelift sha as widen2's runs).

VERIFY:
- python3 tests/glm_wave2/storm_widen3_test.py
  -> Ran 14 tests in 0.022s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.345s — OK (no shared file changed by this lane)
- test registration: check_test_registration marks this test
  UNREGISTERED — per the root convention note (FLEET_WAVE44.md),
  glm_wave2 lane tests stay STANDALONE; the outbox reproduce lines are
  the runnable contract
- selection (frozen pre-run): block 561-581 = 21 slots, 15
  code-bearing, 6 empty (ords 565-570), 2 priors (ord 563 `0x6ffc2fa0`
  storm; ord 573 `0x6ffdafb0` widen1), 1 non-census (ord 561
  `0x6ffc27e0` — no Ghidra function entry at that VA in the frozen
  census; gap between FUN_6ffc2720 ending 0x6ffc27d5 and FUN_6ffc2860;
  an export alias, not an independently testable entry), 0
  gate-skipped -> **12 new rows** (all census non-leaf, 2 float-hinted
  ords 574/577); disjoint from all four priors
- corpus (run1, `--funcs all --seeds 4 --jobs 3 --cache-dir ""
  --prefix 20001`): 12 rows = VERIFIED-IDENTICAL 12 (100%) / 0
  untriaged / 0 record-artifact / 0 DIVERGED / 0 unsupported; mean
  pass coverage 69.2% (3 bodies at 100%); op-type coverage 39/39
- rerun stability x2: stormw3-run2 + stormw3-run3 (fresh workdirs) ==
  run1 on all 12 verdicts AND per-seed outcomes AND coverage
- probe (widen4 recipe `--seeds 8 --prefix 40001`, all 12 — cheap
  hardening; nothing needed classifying): 12/12 pass, mean coverage
  73.5%, 12/12 with a seed to the function's end, zero fail; seeds 0-3
  == run1 per-seed
- delta vs the 737-row combined corpus: +12 rows -> 749 storm-track
  (685 V / 47 UL / 3 RA / 10 classified D / 4 UO); Storm module corpus
  167 -> 179 (167 V / 9 UL / 2 RA / 1 classified D). The mission's
  >=760 total: met on the all-track roll-up (adding the documented
  d2game families 784-row roll-up + widen2's 67: 851 -> 863 >= 760);
  NOT reachable from the storm-track 737 baseline alone (a 21-slot
  block caps at +12; even a perfect 21-row block gives 758 < 760) —
  stated honestly in STORM_WIDEN3.md
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar met with honest numbers: full coverage of
the code-bearing ordinals in 561-581 with denominators stated (12 new
rows out of 15 code-bearing slots; 2 priors, 1 non-census alias, 6
empty); verdict table + delta table vs the 737-row combined corpus;
zero DIVERGED of any kind (zero unexplained, zero to classify); rerun
stable x2; float-hinted rows probed at the doubled budget. Storm's
contiguous ordinal surface is now fully swept; scattered slots below
500 are all that remain in the module.

PROPOSALS:
1. difftest-lane successors: Storm is DONE as a contiguous-block
   target — remaining Storm surface is scattered single ordinals below
   500 (a `--ordinal-list` recipe variant of select_storm_widen3.py
   would take them with zero new machinery, low row yield expected).
   The module-corpus frontier for scale.py report roll-ups is now
   D2Common.dll (1.14b tree) as a FIFTH family, or widening D2Game.
2. roll-up bookkeeping: the "combined corpus" denominator is now
   tracked in two places (storm-track 737->749 here; d2game-track
   784 in D2GAME_WIDEN2.md) and they double-count the shared
   dsetup+gameexe base. A single canonical roll-up (one scale.py
   report over ALL families' run reports = 863 after this lane) in
   DIFFTEST_SCALE.md would stop the drift; I did not edit it (shared).
3. minor (carried): run.py `--only-failed` still aborts on
   non-default --verdicts re-test sets (widen2 PROPOSAL 3); not hit by
   this lane (zero non-pass rows), not fixed (shared file).

NEXT: the differential track's highest-value open target is a fifth
family (D2Common.dll via the 1.14b tree, same recipe + frozen-meta
pattern), or bench-style widening of D2Game.dll; Storm needs no
further contiguous-block lanes.
