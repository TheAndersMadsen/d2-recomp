# outbox — glm2-d2game-module-difftest (wave 44, bench #32)

FILES:
- tests/glm_wave2/d2game_difftest_test.py (owned, new; 16 fast tests:
  selection recipe on synthetic fixtures, real export-directory facts,
  1.14d provenance incl. a live patch.lst rescan, corpus artifacts with
  SKIP-not-fail, zero-unexplained-DIVERGED invariant (zero DIVERGED at
  all), rerun stability x2, the two named UNTRIAGED rows' seed pins)
- docs/fleet/D2GAME_MODULE_DIFFTEST.md (owned, new; 67 lines, <= 70)
- docs/fleet/status/glm2-d2game-module-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2game-module-difftest/: sandbox
  reflink D2Game.dll (sha256 `a9f8f9c014a7…` == priv), d2game_census.json,
  select_d2game.py + strata/d2w1_*.txt + all_entries.txt + selection.json,
  provenance.json (incl. the 1.14d patch.lst scan), d2w1_pcode.json,
  prepared d2game/, d2w1-run{1,2,3}/ (runs), d2w1_tables.md (scale.py
  report roll-up), census_export.log + pcode_export.log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays green)

VERIFY:
- python3 tests/glm_wave2/d2game_difftest_test.py
  -> Ran 16 tests in 0.180s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in ~1.5s — OK (harness untouched)
- corpus (d2w1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2game | 55 | 2 | 57 |
  VERIFIED-IDENTICAL 55 (96.5%) / UNTRIAGED-LIVENESS 2 (named:
  0x6fcbaaa0, 0x6fce5940) / RECORD-ARTIFACT 0 / DIVERGED 0 /
  UNSUPPORTED-OPS 0; mean pass coverage 58.0%; op-type coverage 100%
  (39/39 distinct ops in VERIFIED rows)
- rerun stability x2: d2w1-run2 + d2w1-run3 (fresh workdirs) == run1 on
  all 57 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the 2 non-pass rows: 0x6fcbaaa0 seed 1 = FLAG_POLICY-proven UNSAT
  `test` record after 0x6fcbaaa6 (stale dead-write image, identical
  stream) + seed 3 prefix dead-flag class; 0x6fce5940 seed 2 = prefix
  dead-flag class (PF/SF/ZF), 3 seeds complete clean — no
  function-semantics divergence anywhere in the module corpus
- delta vs the combined corpus (d2w1_tables.md): 670 -> 727 rows
  (666 V / 45 UL / 2 RA / 10 classified D / 4 UO); D2Game module
  corpus 0 -> 57 rows
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2Game.dll; patch.lst
  scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 d2game targets — the sandbox's
  1.14b D2Game.dll IS the D2Game.dll a 1.14d install runs (base-install
  reuse, storm lane's finding extended to the gameplay module)
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar met with honest numbers: 57 new D2Game rows
(>= 40 required), 5 named strata (10/15/12/12/8), verdict table above,
delta table vs the 670-row combined corpus, rerun stable x2, ZERO
unexplained DIVERGED (zero DIVERGED at all; both non-pass rows named
with seed-level pins). D2Game functions did NOT resist the harness:
the first stratum (including 15 stubbed-call non-leaf ordinals and a
968-insn / 1,573-op body) verified identically — the gameplay-logic
beachhead is established, no fallback needed.

PROPOSALS:
1. difftest-lane successors: the module surface is huge and barely
   touched — 53 code-bearing ordinals (28 outside this stratum) and
   ~2,670 non-thunk non-leaf bodies; the select_d2game.py recipe +
   frozen census reuse needs no new tooling. A `d2game-widen2` could
   take the remaining export ordinals (25 never selected, incl. the 3
   zero-RVA slots' neighborhood) and a computed-jump stratum (only 4
   census bodies have one).
2. the 2 UNTRIAGED-LIVENESS rows are the standard budget-edge class:
   the widen4 recipe (--seeds 8 probes; --prefix 40001) applies
   unchanged if a successor wants them closed; the 0x6fcbaaa0 seed-1
   row additionally folds a policy-proven UNSAT record (FLAG_POLICY
   class, like storm's ord 494).
3. (carried from storm) lifter owners: the UNSAT-record class keeps
   appearing at `test`/`shr`/`xor` producers across modules; the
   FLAG_POLICY.md reduction stands, a policy widening (judge later
   differing images of a stream-identical prefix) would reclassify
   such seeds automatically.

NEXT: `d2game-widen2` on the remaining export ordinals + a deeper
non-leaf band (the corpus's first D2Common-crossing calls via D2Game's
883-slot import surface), or point the same recipe at D2Client.dll /
D2Win.dll (both in the 1.14b tree, same zero-new-machinery path).
