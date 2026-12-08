# outbox — glm2-d2game-widen2 (wave 44, bench #34)

FILES:
- tests/glm_wave2/d2game_widen2_test.py (owned, new; 18 fast tests:
  widen2 selection recipe on synthetic fixtures incl. prior exclusion +
  float band + determinism, real sandbox sha == priv + ord_rest == the
  w1-disjoint eligible set, corpus artifacts with SKIP-not-fail:
  selection shapes 57 = 24+12+3+12+3+3, disjointness from all 57 w1
  rows, prepared jsonl == selection, verdict table 52/2/2/1 at
  `--prefix 20001`, zero-DIVERGED invariant, FLAG_POLICY seed pins for
  the 2 record-artifact rows, honest naming of the 2 budget-edge
  liveness rows + 1 HL-003 row, float stratum 6/6, op-type coverage
  over VERIFIED rows, rerun stability x2, probe verdict stability,
  727 -> 784 delta)
- docs/fleet/D2GAME_WIDEN2.md (owned, new; 70 lines, <= 70)
- docs/fleet/status/glm2-d2game-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2game-widen2/: sandbox reflink
  D2Game.dll (sha256 `a9f8f9c014a7…` == priv), frozen census + meta
  copied sha-identical from the w1 tree, select_d2game_widen2.py +
  d2w2_*.txt strata + all_entries.txt + selection.json, d2w2_pcode.json
  (Ghidra export, persistent project d2game114b-b44), prepared d2game/,
  d2w2-run{1,2,3}/, d2w2-probe-seeds8/, d2w2_tables.md, run/probe logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane

VERIFY:
- python3 tests/glm_wave2/d2game_widen2_test.py
  -> Ran 18 tests in 0.319s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> 23 tests OK (harness untouched; re-run below in gates)
- corpus (d2w2-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2w2 | 52 | 2 | 2 | 1 | 57 |
  VERIFIED-IDENTICAL 52 (91.2%) / RECORD-ARTIFACT 2 / UNTRIAGED-LIVENESS
  2 / INCONCLUSIVE 1 / DIVERGED 0 / UNSUPPORTED-OPS 0 / FAIL 0; mean
  pass coverage 40.8%; op-type coverage 100% (49/49 distinct ops in
  VERIFIED rows)
- >=48 new rows: 57 new rows, disjoint from all 57 landed d2game-w1
  entries (test_selection_shapes_and_w1_disjointness enforces
  intersection == empty)
- the 5 non-pass rows, classified: RECORD-ARTIFACT 0x6fc695e0 (ord
  10053; UNSAT `shr` record after 0x6fc695fb CF/PF/ZF, `xor` after
  0x6fc695f3 OF) + 0x6fc696d0 (ord 10054; UNSAT `xor` after 0x6fc696e2
  OF, `shr` after 0x6fc696ea PF/ZF) — FLAG_POLICY.md stale dead-write
  class, stream identical both sides; UNTRIAGED-LIVENESS 0x6fc69ef0
  (ord 10017; seed 3 prefix dead-flag CF/OF/PF/SF/ZF, 3 seeds complete)
  + 0x6fd252f0 (leaf_mid; seeds 1+3 on a 17,147-insn emu-limited
  prefix, 5 seeds pass); INCONCLUSIVE 0x6fc680b0 (ord 10003; HL-003
  unequal write/call log lengths at the prefix boundary, all seeds)
- rerun stability x2: d2w2-run2 + d2w2-run3 (fresh workdirs) == run1 on
  all 57 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- budget probe (d2w2-probe-seeds8, --seeds 8 --prefix 40001 on the 5
  non-pass rows): zero verdict flips (40 seed-pairs: 18 pass / 8 RA /
  6 UL / 8 INC) — budget-edge rows honestly stay classified, not forced
- float stratum (gameexe-widen2 pattern, first for this module): 6/6
  VERIFIED, incl. two 100%-coverage bodies
- delta vs the combined corpus (d2w2_tables.md): 727 -> 784 rows
  (718 V / 47 UL / 4 RA / 1 INC / 10 classified D / 4 UO); D2Game
  module corpus 57 -> 114 rows
- gates: make poc test -> exit 0; make runtime -> exit 0 (no C touched);
  python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar met with honest numbers: 57 new D2Game rows
(>= 48 required), 6 frozen pre-run strata, verdict table above, delta
table vs the 727-row combined corpus, rerun stable x2, ZERO unexplained
DIVERGED (zero DIVERGED at all; the 2 flag-record rows are
FLAG_POLICY-classified with exact producer sites; all 3 budget-edge
rows named with seed-level pins and probe-verified stable at doubled
budget). The w1 recipe transferred unchanged; the float extension (its
one precedent-backed addition) verified 6/6. No fallback needed.

PROPOSALS:
1. a `d2game-widen3` could take the 4 census `computed_jump` bodies
   (BRANCHIND without a resolved table — the only export-ordinal
   surface now untouched) and/or deeper non-leaf bands (pools 96 in
   201–400 / 22 left in 401–800 / 5 at 801+); the 16 float bodies: 6
   now landed, 10 remain (pools 1 leaf + 9 non-leaf after this lane).
2. the HL-003 inconclusive row (0x6fc680b0) is a NEW row class for this
   module: unequal write/call log lengths at the prefix boundary leaves
   no complete shared reference. FLAG_POLICY-style rule widening (judge
   stream-identical prefixes without a complete reference image) would
   also need a liveness/growth rule for the write log — lifter-owner
   design decision, flagged for DIFFTEST/triage owners.
3. the 2 record-artifact rows re-confirm FLAG_POLICY's cross-module
   UNSAT-record pattern (`shr`/`xor` producers here vs `test` in w1 —
   3 modules now); the proposed judge widening would upgrade both
   automatically.
4. carried: the d2game w1 outbox's D2Client.dll/D2Win.dll suggestion is
   still the cheapest next-module move (same zero-new-machinery path).

NEXT: none from this lane (terminal). Successor material: widen3 pools
above, or the fourth module.
