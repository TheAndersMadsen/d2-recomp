# outbox — glm2-storm-widen2 (wave 44, bench #31)

FILES:
- tests/glm_wave2/storm_widen2_test.py (owned, new; 13 fast tests:
  block-selection recipe on synthetic fixtures, real export-directory
  facts + sandbox==priv sha256, corpus artifacts with SKIP-not-fail,
  zero-unexplained-DIVERGED invariant (zero DIVERGED rows + the
  record-artifact row's named site), op-coverage 36/37 with the gap
  named and located, rerun stability x2, 8-seed probe pins, Storm
  module corpus delta 100 -> 167)
- docs/fleet/STORM_WIDEN2.md (owned, new; 64 lines)
- docs/fleet/status/glm2-storm-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-storm-widen2/: sandbox reflink
  Storm.dll (sha256 `602dcd199e9f…` == priv), select_storm_widen2.py +
  selection.json + all_entries.txt + 2 block strata files,
  stormw2_pcode.json (filtered export, persistent project
  storm114b-b24 reused), prepared storm-widen2/, stormw2-run{1,2,3}/,
  probe-seeds8/, stormw2_tables.md + report_rollup.log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (compare.py + scale.py were
  concurrently modified by the deadflag lane mid-session; my runs 1-3
  predate the change, the probe postdates it and still reproduces
  run1's window per-seed — documented in STORM_WIDEN2.md)

VERIFY:
- python3 tests/glm_wave2/storm_widen2_test.py
  -> Ran 13 tests in 0.051s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.401s — OK (no shared file changed by this lane;
     the concurrent deadflag lane's compare.py/scale.py edits also
     stay green against it)
- test registration: check_test_registration marks this test
  UNREGISTERED — same status as the predecessor's
  storm_difftest_test.py at its landing; root registers at commit
- corpus (run1, `--funcs all --seeds 4 --jobs 3 --cache-dir ""
  --prefix 20001`): 67 rows = VERIFIED-IDENTICAL 62 (92.5%) /
  UNTRIAGED-LIVENESS 4 (ords 537/540/529/643) / RECORD-ARTIFACT 1
  (ord 640 `0x6ffb49e0`, record after `test` @ `0x6ffb4a03`, CF/OF/PF
  require 0 claim 1) / DIVERGED 0 / UNSUPPORTED-OPS 0; mean pass
  coverage 90.6%; op-type coverage 36/37 (FLOAT_ADD only in ord 540's
  untriaged row)
- rerun stability x2: stormw2-run2 + stormw2-run3 (fresh workdirs) ==
  run1 on all 67 verdicts AND per-seed outcomes
- 8-seed probe (probe-seeds8, 5 non-pass rows): 40 seed-pairs, ZERO
  fail outcomes (24 pass / 12 untriaged / 4 record-artifact); seeds
  0-3 == run1 per-seed; ord 640's class reproduces on seeds 3+4
- delta vs the 670-row combined corpus: +67 rows -> 737 (673 V / 47 UL
  / 3 RA / 10 classified D / 4 UO); Storm module corpus 100 -> 167
  (155 V / 9 UL / 2 RA / 1 classified D) — stormw2_tables.md
- selection: 67 entries disjoint from all three priors; blocks 521-552
  = 30 code slots − 3 priors − 2 empty = 27, 601-647 = 47 − 7 priors =
  40; all census non-leaf, 12 float-hinted, ≤ 400 insns, no computed
  jumps (recipe gates verbatim)
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar met with honest numbers: 67 new rows (>=48
required) into exactly the mission's ordinal blocks; strata table +
verdict table + delta table vs the 670-row combined corpus; rerun
stable x2; zero unexplained DIVERGED (zero DIVERGED at all; the single
flag row is the FLAG_POLICY theorem class with a named producer site;
the known ord 492/494 neighborhood untouched by this corpus).

PROPOSALS:
1. lifter owners (pcodelift.py): ord 640's `test`-producer stale record
   joins the FLAG_POLICY.md seven + Storm's ord 492/494 instances —
   same class, now seen in a second ordinal region; the float-hinted
   budget-edge trio (ords 537/540/529, 16.5k-20k-insn prefixes) would
   likely close with the widen4 recipe (--seeds 8 / --prefix 40001) if
   a successor wants them; no comparator change made by this lane.
2. difftest-lane successors: Storm's remaining untouched ordinal
   surface is 561-581 (+ scattered slots below 500); the
   select_storm_widen2.py blocks-as-strata recipe generalizes to any
   block list with zero new machinery. A third module (D2Game.dll) is
   already queued as bench #32.
3. minor: run.py `--only-failed` currently aborts ("selection contains
   no functions to test") when the re-test set needs non-default
   --verdicts on a corpus whose non-pass rows are all
   untriaged-liveness/record-artifact — a doc note or default widening
   would save successors one detour (observed, not fixed — shared file).

NEXT: bench #32 glm2-d2game-module-difftest (third module) is the
highest-value next step for the differential track; if a fourth Storm
widen is wanted instead, blocks 561-581 are the only contiguous
untouched ordinal run left.
