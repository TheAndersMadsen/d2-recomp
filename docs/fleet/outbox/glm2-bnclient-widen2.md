# outbox — glm2-bnclient-widen2 (wave 44, bench)

FILES:
- tests/glm_wave2/bnclient_widen2_test.py (owned, new; 20 fast tests:
  the band-exhaustion selection recipe on synthetic census fixtures
  incl. the unresolved-BRANCHIND exclusion + determinism, sandbox
  sha256 == priv == w1 sandbox, 1.14d provenance (MANIFEST + the w1
  patch.lst scan artifact), wrapper sha pin 3006113ef6050e1f + LIVE
  LIFTER pin 7610c85fe06bfbf1 (shr-record-repair generation),
  selection shapes 3/33/200, ZERO w1 overlap (54 + 236 = 290),
  unresolved-BRANCHIND body absent, prepared jsonl == selection,
  verdict table 229/7/0 at `--prefix 20001`, zero-unexplained-DIVERGED
  invariant + §11 dead-flag witness on every non-pass seed + the named
  7-row set, `_memset` seed pins, float rows 3/3 pass + zero
  float-arithmetic ops + exact op-set delta vs w1 (BRANCHIND/CALLOTHER
  vs INT_DIV/INT_REM), op coverage 38/38, rerun stability x2 (verdicts
  AND per-seed outcomes), probe in-class pins (56/56 seeds machinery-
  clean; RA seeds only on 0x6ff2b240), canonical delta 5140 + 236 =
  5376; SKIP-not-fail when build/ evidence is pruned)
- docs/fleet/BNCLIENT_WIDEN2.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-bnclient-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-bnclient-widen2/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink Bnclient.dll (sha256
  `e72b6065ae0a6e72…` == priv == w1 sandbox, 118,841 B),
  candidates_prelim.txt (246-entry census-remainder pre-filter),
  bnc2_pcode_cand.json (candidate export: 246 fns / 79,887 ops /
  branchind 37, 35 resolved -> ONE excluded body), select_widen2.py +
  bnc2_{float,cen_leaf,cen_nonleaf}.txt + all_entries.txt +
  selection.json (frozen pre-run), bnc2_pcode.json (final export 236
  fns / 53,481 ops / 34/34 BRANCHIND resolved), bnc2_meta.json,
  bnc2/ (prepared), pcodelift_fp80.py (lane-local wrapper, regenerated
  from tests/glm_wave2/gameexe_float_corpus_test.py write_wrapper()),
  bnc2-run{1,2,3}/ (runs), probe-seeds8/ (7 rows x 8 seeds x prefix
  40001), nonpass.txt, bnc2_tables.md (scale.py report roll-up),
  provenance.json, run{1,2,3}.log, probe.log, reruns.sh,
  pcode_cand_export.log, pcode_export.log, meta_export.log, gate log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py/export_meta.py all read-only this lane; one tool
  state across all runs — lifter/runtime `af1cd1bf1699`, wrapper
  snapshot sha `3006113ef6050e1f`, LIVE pcodelift
  `7610c85fe06bfbf1` (the shr full-record repair generation, cited in
  provenance.json and pinned by the suite)

VERIFY:
- python3 tests/glm_wave2/bnclient_widen2_test.py
  -> Ran 20 tests in 0.408s — OK
- corpus (bnc2-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | bnclient-w2 | 229 | 7 | 236 |
  VERIFIED-IDENTICAL 229 (97.0%) / UNTRIAGED-LIVENESS 7 /
  RECORD-ARTIFACT 0 / INCONCLUSIVE 0 / DIVERGED 0 / UNSUPPORTED-OPS 0;
  per stratum float 3/3, cen_leaf 30/33, cen_nonleaf 196/200; mean
  pass coverage 72.8% (94 rows at 100%); op coverage 38/38; 207/236
  run a seed to function end; wall 13.2 s
- rerun stability x2: bnc2-run2 + bnc2-run3 (fresh workdirs) == run1
  on all 236 verdicts AND per-seed outcomes (suite-asserted)
- the 7 non-pass rows (all named, all LIFTER.md §11 budget-edge
  dead-flag prefix class, no trace divergence): 0x6ff21f90, 0x6ff2acd0,
  0x6ff2b240, 0x6ff2d8c2, 0x6ff2ef29, 0x6ff2fd50 (`_memset` — joins
  w1's `_strncpy` as the static-CRT budget-edge body class),
  0x6ff31180. One folded RA seed at recipe budget: 0x6ff2b240 seed 3
  (FLAG_POLICY stale dead-write image at `cmp` 0x6ff2b241). Doubled-
  budget probe (7 rows x 8 seeds, prefix 40001): EVERY row stays
  in-class (untriaged-liveness) — zero exits, zero new
  fail/flags/lift-trap seeds anywhere; 0x6ff2b240 gains proven-RA
  seeds 4/6 at the same site (probe evidence, not folded; the
  canonical cites the 20001 corpus generations)
- float stratum: ALL 3 float-hinted census bodies (0x6ff2bb54,
  0x6ff30c77, 0x6ff30ea1) VERIFIED under the fp80 wrapper — carrying
  ZERO float-arithmetic p-code ops (the census mnemonic hint is x87
  environment shuffling lowered to COPY/LOAD/STORE/INT ops; the
  wrapper's p-code-truth rule lifted them binary64 like control rows).
  Zero FLOAT_*/INT2FLOAT/TRUNC/ROUND ops in any sampled body
  module-wide — the Bnclient float question CLOSES conclusive
  (float-closed like D2Gdi/D2Launch/D2gfx)
- selection: chained `--exclude` over ALL 54 w1 entries (zero overlap
  suite-asserted; 54 + 236 = 290 of the module's census), band
  EXHAUSTION over the census remainder (3 + 33 + 200); pre-run
  p-code exclusion 0x6ff30e24 (unresolved BRANCHIND x2); out of
  scope: 9 over-400 non-thunk bodies (0x6ff21060 @440 … 0x6ff28610
  @1037), 47 thunks; the eligible export surface exhausted by w1
- delta vs the canonical corpus (refresh-11, landed): canonical 5,140
  rows / 50 families / 22 PEs (4885 V + 53 VD + 6 ORACLE-REPLEAK +
  146 UL + 41 RA + 6 D + 3 INC); +236 (229 V / 7 UL) -> **5,376 rows /
  51 families pre-fold**; Bnclient family corpus 54 -> 290 of the
  module's 300 non-thunk census bodies (the eligible surface,
  exhaustively). Canonical refresh-12 NOT folded by this lane (root
  folds at the next refresh)
- 1.14d provenance: unchanged from w1 — no Bnclient MANIFEST row, zero
  Bnclient patch.lst targets in both 1.14d patch installers (1153 +
  215 lines, 0 bad); the sandbox's 1.14b bytes ARE what a 1.14d
  install runs (suite re-asserts from the w1 scan artifact)
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched); python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar met with honest numbers: 236 new Bnclient
rows (>= 48 required — 4.9x the bar), verdict table above, delta table
vs the canonical refresh-11 denominator, rerun stable x2 (verdicts AND
per-seed outcomes), ZERO unexplained DIVERGED (zero fail/flags/
lift-trap/record-artifact/inconclusive rows at the recipe budget; all
7 non-pass rows carry named sites + the §11 class + the doubled-budget
probe showing every row in-class). The mission asks were all met: the
largest clean slice of the census remainder (exhaustion, not banding),
chained --exclude over ALL 54 w1 entries with the zero-overlap
assertion in the suite, the fp80 wrapper pattern as a lane-local copy,
the live lifter sha 7610c85fe06bfbf1 cited in provenance + pinned by
the suite, and the ordinal-base-1 / 23-named-CODE-exports module facts
carried through (the eligible export surface was already exhausted by
w1, so w2 is pure census remainder by construction).

PROPOSALS:
1. canonical roll-up: refresh-12 should fold bnclient-w2 (+236: 229 V
   / 7 UL) — canonical 5,140 -> 5,376 rows / 51 families; this lane's
   provenance.json carries the exact per-family row to add, and the
   w2 report generation to cite is `bnc2-run3` (x3 identical).
2. lifter owners (pcodelift.py): 0x6ff2b240 is a compact new §11
   specimen — a 17-insn leaf where the elided dead-flag image reaches
   FLAG_POLICY record-artifact classification (UNSAT stale dead-write
   at `cmp` 0x6ff2b241) on seeds 3/4/6 at probe budget while the row
   stays liveness-bound on seeds 0/1 — i.e. a single body exhibiting
   BOTH the record-artifact and the liveness faces of §11. Cross-
   module: `_memset` extends the static-CRT budget-edge body class to
   a second body (after `_strncpy`). No comparator change made by
   this lane.
3. family closure bookkeeping: Bnclient is now 290/300 non-thunk
   census bodies sampled with the entire eligible export surface
   verified — the remaining 10 (9 over-400 + 1 unresolved-BRANCHIND)
   are the named, documented remainder; any further bnclient lane
   should be scoped to exactly those (the d2vidtst-widen2 over-400
   shape + a Ghidra jump-table disambiguation pass for 0x6ff30e24).

NEXT: this was the last queued widen round of the wave-44 module-graph
expansion; with the clean remainder exhausted the highest-value
follow-ons are (a) canonical refresh-12 folding bnclient-w2 (stops the
denominator drift), (b) the deadflag-verify-all lever swept over THIS
corpus's 7 UL rows (the opt-in verified policy + witness records —
several may convert to pass-deadflag like d2launch/d2cmp did), and
(c) the over-400 stratum recipe (a --insn-limit raise or two-part
lift) to close the module at 300/300.
