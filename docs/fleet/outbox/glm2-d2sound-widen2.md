# outbox — glm2-d2sound-widen2 (wave 44, bench)

FILES:
- tests/glm_wave2/d2sound_widen2_test.py (owned, new; 18 fast tests:
  the widen2 selection recipe on synthetic fixtures (float_ord/
  float_cen take ALL float-hinted bodies, census-missing VAs ride
  ord_missing, cen_leaf/cen_nonleaf unbounded, closure accounting,
  w1 disjointness, determinism), sandbox==priv sha256 pin, the real
  export/closure facts (71 slots / 70 unique VAs, 252/252 census
  bodies covered, 70/70 VAs witnessed, 7 missing ordinal rows -> 6
  unique VAs with the 10067/10068 alias), re-created seed bodies in
  the post-seed census, corpus artifacts with SKIP-not-fail:
  prepared jsonl == selection, verdict table 161/6/1/4 at
  `--prefix 20001`, the fp80 lifter pin (report lifter_sha256 ==
  the tracked wrapper template's sha256), op coverage 51/54 over
  VERIFIED rows (the 3 uncovered named), rerun stability x2
  (verdicts AND per-seed outcomes), zero-unexplained-DIVERGED
  invariant (the 11 non-pass rows are exactly the named
  FLAG_POLICY / budget-edge / documented-fp80-gap sets), the probe
  pins (88 pairs, zero semantic-divergence seeds) and the
  3239 -> 3411 delta)
- docs/fleet/D2SOUND_WIDEN2.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2sound-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2sound-widen2/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2sound.dll (sha256
  `2c2625b5371f9f2c…` == priv, 90,168 B), d2sound_census.json (w1
  frozen census byte-copy — REUSED, no re-census) +
  d2sound_census_w2.json (post-seed: 280 fns / 258 non-thunk /
  71 leaves), missing_seeds.json + seed_{meta,pcode.jsonl,summary,
  failed} (the 6 re-created VAs; seed_failed == []), select_widen2.py
  + d2w2_{float_ord,float_cen,cen_leaf,cen_nonleaf,ord_missing}.txt +
  all_entries.txt + selection.json, d2w2_pcode.json (filtered export,
  172 fns / 47,718 ops / 54 distinct ops / 0 PCODEFAIL), prepared
  d2sound-w2/, pcodelift_fp80.py (== the tracked WRAPPER template),
  d2w2-run{1,2,3}/ (runs), probe-seeds8/ (11 rows x 8 seeds x prefix
  40001), run{1,2,3}.log + probe.log, provenance.json (incl. the
  dual-instance reconciliation + tool state)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py/seed_functions.py all read-only at the frozen
  wave-44 state (run `20180a04…`, compare `bc4146d6…`, scale
  `3096995e…`, pcodelift `fc227259…`, export `a30aa813…`); the
  persistent Ghidra project d2sound114b-b44 reused (one seed run;
  read-only afterwards)

VERIFY:
- python3 tests/glm_wave2/d2sound_widen2_test.py
  -> Ran 18 tests in 0.256s — OK
- corpus (d2w2-run1, seeds 0-3, jobs 3, cache off, prefix 20001,
  fp80 wrapper):
  | d2soundw2 | 161 | 6 | 1 | 4 | 172 |
  VERIFIED-IDENTICAL 161 (93.6%) / UNTRIAGED-LIVENESS 6 /
  RECORD-ARTIFACT 1 / UNSUPPORTED-OPS 4 (documented fp80 gap) /
  DIVERGED 0 / INCONCLUSIVE 0 / fail+flags 0; per stratum float_ord
  8/10, float_cen 33/36, cen_leaf 12/15, cen_nonleaf 103/105,
  ord_missing 5/6 — the re-created census-missing ordinal bodies
  verify; coverage mean 70.7% (56 rows at 100%); 153/172 run a seed
  to function end; op coverage 51/54 distinct ops in VERIFIED rows
- rerun stability x2: d2w2-run2 + d2w2-run3 == run1 on all 172
  verdicts AND per-seed outcomes — executed by BOTH same-lane
  instances independently (see STATUS), identical
- the 11 non-pass rows (all named): RECORD-ARTIFACT `0x6f9e3770`
  (cen_nonleaf) seed 2 — shr @ 0x6f9e37eb, lifted record UNSAT for
  its own PF/ZF images (FLAG_POLICY.md class; 7/8 pass at 2x budget,
  same shape). UNTRIAGED-LIVENESS (6; budget-edge dead-flag):
  `0x6f9e4580` (ord_missing; re-created ord 10029), `0x6f9e7f40`,
  `0x6f9e85c0`, `0x6f9e9f10`, `0x6f9ea600`, `0x6f9ebabb`.
  UNSUPPORTED-OPS (4): CALLOTHER `log2` ×3 (`0x6f9e5b32` @
  0x6f9e5b7f, `0x6f9e5200` @ 0x6f9e5244, `0x6f9e4fe0` @ 0x6f9e504b)
  + `f2xm1` ×1 (`0x6f9e6c50` @ 0x6f9e6c5a) — the DIFFTEST_FLOAT.md
  documented fp80 transcendental gap (userop ids named from the
  lifter's X86_USEROPS table: 0x77=log2, 0x69=f2xm1); traps are
  seed-path dependent (`0x6f9e4fe0` passes 7/8 seeds)
- probe (probe-seeds8, 88 seed pairs at --seeds 8 --prefix 40001):
  ZERO fail/flags/lift-error/compile-error/driver-error seeds — no
  seed exits its class; `0x6f9e4580` gains one budget-edge
  oracle-stop inconclusive; the RA rows gain same-class RA seeds
  (0x6f9ea600 ×3, 0x6f9ebabb ×1); the record row keeps the same
  seed-2 producer shape
- census closure (selection.json + post-seed census): 252/252
  closable (non-thunk) census bodies covered by w1+w2 (86+166);
  70/70 unique export code VAs witnessed; the brief's 109-row
  non-leaf pool is fully inside cen_nonleaf (109 - 8 picks = 101,
  plus the 4 heavy >200-insn bodies w1's bound excluded — no bound);
  7 census-missing ordinal rows -> 6 unique VAs (10067/10068 alias
  one VA, w1's alias_surplus_rows=1) re-created by seed_functions.py
  in the persistent project d2sound114b-b44 (the storm ord-561
  class); post-seed census 280 fns / 258 non-thunk / 71 leaves
- honest notes: `0x6f9e9cc0` (cen_nonleaf, PASS 4/4) carries two
  0-target BRANCHIND jumptable records — both sit in the 40% of the
  body no seed reaches (coverage 0.6), so the lifter never needs
  their tables; FLOAT_SQRT's only corpus exposure is the trap row
  `0x6f9e5200`; INT_DIV/INT_REM's only exposure is UL row
  `0x6f9e4580`
- delta vs the combined corpus: canonical refresh-3 2838 (27
  families) + the seven landed post-refresh families (d2sound-w1 86,
  d2gfx-w1 71, d2glide-w1 41, d2ddraw-w1 54, bnclient-w1 54,
  fog-widen2 54, d2direct3d-w1 41) = 3239 combined before; +172 ->
  **3411 combined after**. D2sound module corpus 86 -> 258 — the
  ENTIRE closable census. Families landed after d2direct3d-w1 or
  still in flight are NOT folded (canonical refresh's job)
- dual-instance reconciliation: this lane was relaunched as r2 after
  a reported rate-limit death; the prior instance late-flushed a
  complete selection+seed+prepare+run1 (11:03-11:09) and re-ran
  selection/run2/run3/probe (11:59-12:02) under the final strata
  labels (ord_missing scheme) while this instance worked; both
  instances' runs agree on all 172 verdicts and per-seed outcomes;
  the on-disk selection.json + strata files (final labels) are the
  landed record; 4 stale earlier-generation strata files were
  removed
- make poc test -> exit 0; make test -> exit 0; make runtime ->
  exit 0 (no C touched); python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar exceeded with honest numbers: 172 new
D2sound rows (>= 60 required), the module's ENTIRE closable census
closed (252/252 non-thunk bodies + 70/70 export VAs + all 6
census-missing ordinals re-created and verified 5/6), verdict table
above, delta table vs the canonical 2838 plus the landed
post-refresh families to 3411, rerun stable x2 (x2 instances), ZERO
unexplained DIVERGED (the 11 non-pass rows are exactly the named
FLAG_POLICY / budget-edge / documented-fp80-gap sets, each with
site + seed pins and the doubled-budget probe). The 4 UNSUPPORTED-OPS
rows are the documented fp80 transcendental gap — lifter succession
work, not misreportable as verified by this lane.

PROPOSALS:
1. canonical roll-up: the next canonical refresh should fold
   d2sound-w2 (+172): 3411 = 3239 + 172, with this lane's exact
   per-class rows (+161 V / +6 UL / +1 RA / +4 UNSUP); provenance.json
   carries the machine-readable delta.
2. lifter owners (pcodelift.py): the fp80 transcendental gap is now
   4 rows wide in D2sound (log2 x3, f2xm1 x1, sites pinned) — a
   future fp80 CALLOTHER table (libm-backed with documented precision
   loss, or software series) is the only path past 161/172; no
   comparator change made by this lane.
3. scratch hygiene: select_widen2.py's docstring claims
   "10064/10067/10068 alias one VA" — the actual single intra-table
   alias is 10067/10068 -> 0x6f9e4a90 (per the export walk and w1's
   alias_surplus_rows=1); harmless to the data (the strata come from
   the walk, not the prose), corrected in D2SOUND_WIDEN2.md and
   provenance.json.

NEXT: D2sound is finished — no w3 exists to write. The family's
residual value is (a) the canonical refresh folding this lane (data
only, fast), and (b) module-agnostic: the fp80 CALLOTHER succession
(PROPOSALS 2) upgrades the same 4-row class in every float stratum
landed so far (d2common-w2 19/20, this lane 43/47 bodies touched by
the same wrapper).

## outbox addendum — fp80 transcendental succession rerun (root, 2026-10-09)

See the status addendum: d2w2-run5-succ/run6-succ (172 rows, 165 V + 6 UL +
1 RA + 0 lift-traps, rerun x2) verify the four formerly-trapped rows under
the succession lifter; canonical cites run5-succ. Evidence:
build/glm2-d2sound-widen2/d2w2-run{5,6}-succ/.
