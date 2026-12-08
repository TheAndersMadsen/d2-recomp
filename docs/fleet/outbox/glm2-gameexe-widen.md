# outbox — glm2-gameexe-widen (wave 44)

FILES:
- tools/recomp/difftest/scale.py (edit right, selection widening only:
  `select_candidates(..., nonleaf_count=)` + `select --nonleaf N` —
  reserves slots for NON-leaf census candidates, band-picked like the
  rest, float-hinted and computed-jump rows kept out, disjoint from the
  leaf picks, fully additive: all existing flags/behaviour/pinned keys
  unchanged, rationale line gains a nonleaf-reserved note)
- tests/glm_wave2/gameexe_widen_test.py (new, owned; 12 fast synthetic
  tests: nonleaf stratum disjointness/clamping/composition, float-stratum
  leaf pool, unchanged leaf behaviour + rejection counts, cmd_select
  plumbing, exclude-chaining disjointness, 96-entry batch partitioning,
  fp80 variant anchor-uniqueness + parse)
- docs/reversing/GAMEEXE_WIDEN.md (new, owned, 110 lines: stratified
  method, verdict×stratum table + gameexe roll-up, all 12 non-pass rows
  root-caused, fp80-vs-binary64 control, reproduction, honesty notes)
- docs/fleet/status/glm2-gameexe-widen.md, this outbox (owned)

VERIFY:
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.583s — OK
- python3 tests/glm_wave2/difftest_scale_test.py
  -> Ran 6 tests in 0.008s — OK
- python3 tests/glm_wave2/difftest_recover_test.py
  -> Ran 12 tests in 0.011s — OK
- python3 tests/glm_wave2/gameexe_corpus_test.py
  -> Ran 12 tests in 0.011s — OK
- python3 tests/glm_wave2/compare_fixes_test.py
  -> Ran 18 tests in 0.001s — OK
- python3 tests/glm_wave2/gameexe_widen_test.py
  -> Ran 12 tests in 0.036s — OK
- headline (widen, seeds 0–3, jobs 3, cache off):
  binary64 run: [96/96] fail=2 pass=88 untriaged-liveness=6 (wall 7.1 s;
  leaf 81 pass, NON-LEAF 7 PASS of 8 — first non-leaf evidence on the
  monolith; coverage mean 56.0%, 14 fns at 100%)
  float stratum, fp80-standalone (12 fns): pass=7 fail=1 lift-trap=4
  (wall 2.5 s; lifter hash c9af814f8000)
  merged widen corpus: 84 pass / 6 untriaged / 2 DIVERGED / 4
  UNSUPPORTED-OPS
- gameexe roll-up (scale.py report, corpus report + widen merged):
  | gameexe114d | 21 | 3 | 0 | 0 | 24 |
  | gameexe114d-widen | 84 | 6 | 2 | 4 | 96 |
  | **total** | **105** | **9** | **2** | **4** | **120** |
  120 fns / 105 verified-identical (87.5%) / 9 untriaged-liveness / 2
  DIVERGED / 4 UNSUPPORTED-OPS; tables:
  build/glm2-gameexe-widen/widen_tables.md
- extended seeds 4–7 on the 6 untriaged rows: 4 complete all-pass
  (build/glm2-gameexe-widen/widen-run-ext/report.json)
- python3 tools/repo_guard.py tree -> clean (0 violations)

STATUS: done. Selection widened 24 -> 96 stratified (float/small/medium/
non-leaf), all disjoint from the prior corpus (120 unique entries on the
monolith); exports entry-filtered in 4 batches (10 BRANCHIND, all
resolved; 41,625 ops, 49 distinct ops); ONE Ghidra project paid the
~103 s analysis, batches 1–3 reused it, removed at lane close. Non-leaf
harness support CONFIRMED (stub policy identical both sides; 7/8 pass)
and selection machinery landed (`--nonleaf`). Float stratum lifted
fp80-standalone via the sanctioned private-lifter variant; finding:
exact mode is more faithful but narrower than binary64 today (4 FIST
guards trap; DT-010 surfaces). Both DIVERGED rows reduced + classified
(0x604fe0 = DT-010 model gap; 0x4b7180 = comparator-suspect unsat flag
record). Budget respected: all wall-clock runs well inside the 45-min
envelope. No boot, no git writes, priv/ read-only, Python stdlib only,
unique dirs under build/glm2-gameexe-widen/.

PROPOSALS:
1. compare.py / run.py (difftest-recover owners): FUN_004b7180 seed 1
   records a prefix divergence whose flag triple (PF/SF/OF all flipped
   at `sub esp,8`, 0x4b7183) is UNSATISFIABLE under either semantics
   while CF/ZF agree — a prefix-window record artifact on a budget-cut
   seed (oracle status `pages`). Worth a prefix_check/first_divergence
   audit for the pages-status path; NO weakening proposed until then.
2. run.py (difftest-scale/recover owners): a per-function `--x87` choice
   would let a corpus record best-of float mode per function (fp80
   passes 7/12 today vs binary64 11/12; per-function best-of 11/12).
   Alternative: fix the 4 fp80-unrecognized-FIST-dataflow guards (the
   binary64 path folds image-backed FIST per LIFTER.md; the guards
   reject the exact-mode shapes) and the DT-010 fnstsw TOP/C1 gap —
   then exact mode dominates.
3. scale.py prepare (self, if wanted): the IJL11.DLL name-vs-ordinal
   meta note from the corpus lane reproduces (cosmetic; slot VAs agree
   371/371).
4. (carried, not mine) priv/manifest.json Game.exe stale sha256 —
   still open (see glm2-gameexe-corpus outbox PROPOSALS 3).

NEXT: (a) land the two compare/run proposals above and re-run the widen
corpus — 0x4b7180 + 0x604fe0 are the likeliest flips; (b) scale the
selection toward the ~1,900 remaining census leaves (--count is the
only knob; the machinery now includes non-leaf strata); (c) float:
extend the FIST dataflow support so the exact mode stops rejecting
real-game float leaves, then re-run the float stratum fp80-first.
