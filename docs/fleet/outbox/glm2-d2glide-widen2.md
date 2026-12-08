# outbox — glm2-d2glide-widen2 (wave 44, bench)

FILES:
- tests/glm_wave2/d2glide_widen2_test.py (owned, new; 14 fast tests:
  the widen2 selection recipe on synthetic fixtures — the four strata
  TILE the w1 remainder exhaustively, float takes ALL hinted bodies
  incl. the over-400 float members, w1-exclusion, determinism; real
  artifacts with SKIP-not-fail: sandbox sha256, shapes 27+1+125+23=176
  disjoint from ALL 41 w1 entries, census-complete pin (w1|w2 == the
  217 non-thunk bodies), prepared jsonl == selection, verdict table
  169/7/0 at `--prefix 20001`, zero-unexplained-DIVERGED invariant,
  the 7 named non-pass rows' seed pins incl. the embedded RA seed at
  cmp `0x6f87d1e1`, float stratum 25/27 with the 18 real-float rows /
  11 float op kinds / both over-400 float bodies passing, op coverage
  51/51 over VERIFIED rows, rerun stability x2 (verdicts AND per-seed
  outcomes), probe zero-class-exits + determinism x2 + the two NAMED
  UL->RA boundary moves (sub `0x6f87d813`), delta pins drift-tolerant
  (fold state: has-d2glide-w1 / has-no-d2glide-w2, monotone union
  >= 3610, the two observed anchors 3786/3936, exact category delta)
- docs/fleet/D2GLIDE_WIDEN2.md (owned, new; 69 lines, <= 70 budget)
- docs/fleet/status/glm2-d2glide-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2glide-widen2/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2Glide.dll (sha256
  `042d82ff…` == priv, 94,264 B), d2glide_census.json + w1_all_entries.txt
  + w1_selection.json (frozen w1 copies), select_widen2.py +
  d2w2_{float,over400,nonleaf,leaf}.txt + all_entries.txt +
  selection.json, d2w2_pcode.json (filtered export, persistent project
  d2glide114b-b44, 6 s), prepared d2glide-w2/, pcodelift_fp80.py
  (regenerated from the landed gameexe_float_corpus_test writer),
  d2w2-run{1,2,3}/, probe-seeds8/ + probe-r2/ (7 rows x 8 seeds x
  prefix 40001, deterministic x2), d2w2_tables.md (scale.py report),
  run{1,2,3}.log + probe{,_r2}.log + prepare/report/export logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); tool state identical to w1's frozen snapshot — scale.py
  `3096995e…`, run.py `20180a04…`, compare.py `bc4146d6…`,
  pcodelift.py `fc227259…`, export_pcode.py `a30aa813…`, lifter/runtime
  `f2afd8c9eddf` (same in all three runs and both probes)

VERIFY:
- python3 tests/glm_wave2/d2glide_widen2_test.py
  -> Ran 14 tests in 0.434s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in ~1.4s — OK (harness untouched)
- corpus (d2w2-run1, seeds 0-3, jobs 3, cache off, prefix 20001, fp80
  wrapper lifter, wall 13 s):
  | d2glide-w2 | 169 | 7 | 176 |
  VERIFIED-IDENTICAL 169 (96.0%) / UNTRIAGED-LIVENESS 7 (named) /
  RECORD-ARTIFACT 0 rows (1 RA seed inside 0x6f87d1e0) / DIVERGED 0 /
  UNSUPPORTED-OPS 0; per stratum float 25/27, over400 1/1, nonleaf
  122/125, leaf 21/23; mean pass coverage 66.4% (59 rows at 100%);
  op-type coverage 100% (51/51 distinct ops in VERIFIED rows); 144/176
  run a seed to an end
- selection: the four strata TILE w1's remainder EXACTLY — float 27 =
  ALL float-hinted census bodies (5 leaf + 22 non-leaf; the 2 over-400
  float bodies 0x6f871b20/0x6f877f80 are float members), over400 1 =
  the non-float 0x6f87d8d7 (417 insns; with float, all 3 over-400
  bodies ran), nonleaf 125, leaf 23; disjoint from ALL 41 w1 entries;
  w1 | w2 == the module's 217 non-thunk census bodies (census CLOSED;
  the 59 thunks stay excluded by the family recipe); zero computed
  jumps remain module-wide
- float stratum under exact software fp80: 18/27 hinted bodies carry
  real float p-code (the other 9 are FLD/FSTP-only x87 movement ->
  binary64 like w1); ALL 11 float op kinds exercised (FLOAT_ADD/SUB/
  MULT/DIV/EQUAL/LESS/NAN, INT2FLOAT, FLOAT2FLOAT, ROUND, TRUNC);
  17/18 real-float rows pass INCLUDING both over-400 float bodies
  (0x6f871b20 542 insns / 0x6f877f80 526 insns, 93 float insns —
  grDrawVertexArray-class glide math); the one real-float non-pass
  (0x6f877700) is budget-edge: seed 0 prefix-agreed for 20,000 insns
- rerun stability x2: d2w2-run2 + d2w2-run3 (fresh workdirs) == run1
  on all 176 verdicts AND per-seed outcomes
- the 7 non-pass rows, all classified budget-edge dead-flag (streams
  identical): 0x6f87ae98 (s1, 20,001-insn prefix), 0x6f877700 (s0),
  0x6f87b980 (s0/s3, the 16-table BRANCHIND switch twin),
  0x6f87c1e6 (s0/s1, 18,336-insn), 0x6f87c23c (s0, 50-insn), 0x6f87d1e0
  (s0/s1/s3 + seed 2 RECORD-ARTIFACT: "lifted flag record after
  0x6f87d1e1 (cmp) is UNSAT for its own operand images"), 0x6f87d810
  (s1/s3). All 6 BRANCHIND-bearing bodies: 5 pass, 0x6f87b980 the one
  UL; the 2 unresolved jumptable records in 0x6f87cbde pass via the
  identical out-of-body dispatcher
- probe (probe-seeds8, 7 rows x 8 seeds x prefix 40001 = 56 pairs,
  rerun identical in probe-r2): ZERO fail/flags/lift-trap anywhere;
  the ONLY per-seed class movement vs run1 is 0x6f87d810 seeds 1/3
  UL -> record-artifact ("lifted flag record after 0x6f87d813 (sub)
  is UNSAT for its own operand images") — boundary movement inside
  classified policy classes, named for the FLAG_POLICY/DEADFLAG
  owners; probe deterministic x2
- delta vs the canonical corpus: the refresh is CONCURRENT to this
  lane — at lane time it measured 38 families / 3610 rows (3610 + 176
  = 3786), by landing 40 families / 3760 rows (3760 + 176 = 3936);
  d2glide-w2 is folded by NEITHER snapshot (test-pinned, drift-
  tolerant: fold state + monotone union + the exact +169 VI / +7 UL
  category delta). D2Glide module corpus 41 -> 217 = 100% of the
  non-thunk census
- make poc test -> exit 0; make runtime -> exit 0 (no C touched);
  python3 tools/repo_guard.py tree -> clean
- note: run.py exits 1 on any non-pass verdict by design (all three
  runs and both probe workdirs alike)

STATUS: done. Evidence bar exceeded with honest numbers: 176 new
D2Glide rows (>= 48 required — 3.7x the bar), the float-hinted stratum
complete (all 27 bodies; fp80 layer verified on 18 real-float rows),
all 3 over-400 bodies run (2 inside the float stratum), and the
non-leaf/leaf pool exhausted — the module's non-thunk census is CLOSED
at 217/217 with w1. Verdict table above, ZERO unexplained DIVERGED
(zero fail/flags/lift-trap at the pinned budget; every non-pass row
named with seed-level pins), rerun stable x2, doubled-budget probe
deterministic x2 with its one boundary movement named, not hidden.

PROPOSALS:
1. canonical roll-up succession: the next canonical refresh folds
   d2glide-w2 (176 = +169 VI / +7 UL) on top of whichever union it
   measures (3786 over the lane-time 3610/38 snapshot, 3936 over the
   landing-time 3760/40); both snapshots on disk, tool state identical
   to this lane's — the arithmetic above is the anchor.
2. pcodelift/comparator owners (no edit made): two clean stale-flag-
   record specimens in this module — 0x6f87d1e0 seed 2 (cmp @0x6f87d1e1,
   OF/PF/ZF images UNSAT) at the pinned budget and 0x6f87d810 seeds 1/3
   (sub @0x6f87d813) at the doubled budget; same FLAG_POLICY class as
   d2common-w2's shr/xor pair. DEADFLAG_COMPARATOR judge-widening would
   absorb both automatically.
3. family closure note for the dashboard/VERIFIED_MILESTONES: D2Glide
   is the corpus's first module whose ENTIRE non-thunk census (217
   bodies, both lanes) is difftest-verified or classified — a natural
   citation alongside d2common's full-ordinal-coverage pin.

NEXT: no in-module D2Glide remainder (thunks only, excluded by recipe).
The recipe's next-best targets: (a) canonical refresh folding
d2glide-w2 (data-only, fast); (b) the same three-stratum close-out
pattern for other landed modules' float-hinted remainders (fog-widen2
already did Fog; d2client/d2win full-census checks are cheap
set-algebra tests over existing censuses); (c) with the module graph
near-complete per the canonical 38-family table, the corpus-level
close-out is the canonical refresh itself.
