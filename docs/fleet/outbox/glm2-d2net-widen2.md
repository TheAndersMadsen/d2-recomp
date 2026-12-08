# outbox — glm2-d2net-widen2 (wave 44, bench)

FILES:
- tests/glm_wave2/d2net_widen2_test.py (owned, new; 16 fast tests:
  the closure recipe on synthetic census fixtures (remaining = EVERY
  non-thunk census body not in the frozen w1 strata, no eligibility
  filter, thunks excluded, deterministic) + the REAL artifacts
  SKIP-not-fail: sandbox sha256 == priv == pinned 1.14b bytes,
  selection shapes (73 entries / closure 136 of 136 / disjoint from
  w1's 63 / float bodies + 275-insn max pinned), prepared jsonl ==
  selection, the duplicate-pair 82-byte displacement-only delta
  computed live from the sandbox, verdict table 71/2/0/0 at
  `--prefix 20001`, the zero-unexplained-DIVERGED invariant, the
  nonleaf_rest 70/70 headline, the two named budget-edge rows' seed
  pins, the float/unresolved-BRANCHIND/CALLOTHER/entry rows verified,
  op coverage 36/36 over VERIFIED rows, rerun stability x2 (verdicts
  AND per-seed outcomes), probe budget stability, 3760 -> 3833 delta)
- docs/fleet/D2NET_WIDEN2.md (owned, new; 68 lines)
- docs/fleet/status/glm2-d2net-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2net-widen2/: sandbox reflink
  D2Net.dll (sha256 `b2bf278c4f13d457…` == priv, 53,302 B),
  select_d2net_w2.py + d2n2_leaf_rest.txt/d2n2_nonleaf_rest.txt +
  all_entries.txt + selection.json, d2n2_pcode.json (filtered export,
  persistent project d2net114b-w2b — NEW project, never touched the
  w1 lane's d2net114b-b44), prepared d2net/, d2n2-run{1,2,3}/ (runs),
  d2n2-probe-seeds8/ (16-pair doubled-budget probe), d2n2_tables.md
  (scale.py report roll-up), provenance.json (incl. tool state),
  run{1,2,3}.log + probe.log + select/prepare/export logs, gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); the w1 lane's build dir used READ-ONLY (census + strata
  files, sha256-asserted); one tool state across all runs (run.py
  `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259df26c768`, lifter/runtime `a1eff3f044d9` —
  the frozen wave-44 state, same as every canonical family)

VERIFY:
- python3 tests/glm_wave2/d2net_widen2_test.py
  -> Ran 16 tests in 0.097s — OK (SKIP-not-fail proven separately:
  14 skips, 0 failures with artifacts absent)
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.657s — OK (harness untouched)
- corpus (d2n2-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  VERIFIED-IDENTICAL 71 (97.3%) / UNTRIAGED-LIVENESS 2 (named) /
  RECORD-ARTIFACT 0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum
  nonleaf_rest 70/70 (the ENTIRE remaining non-leaf surface),
  leaf_rest 1/3; op-type coverage 100% (36/36 distinct ops in
  VERIFIED rows; module union with w1 = 38); all 71 passing rows run
  a seed to function end; mean pass coverage 67.2% (24 rows at 100%)
- run.py exit 1 on all three runs + the probe is BY DESIGN (run.py
  counts untriaged-liveness as non-pass; run.py:1396)
- rerun stability x2: d2n2-run2 + d2n2-run3 (fresh workdirs) == run1
  on all 73 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the 2 non-pass rows, both classified, zero record-artifacts, zero
  fail/flags/lift-trap/lift-error anywhere — budget-edge dead-flag
  class only (LIFTER.md §11, no trace divergence): `0x6fc327c0`
  (leaf, seeds 0-1 UL / seeds 2-3 pass) and `0x6fc34250` (leaf,
  seeds 0-2 pass / seed 3 UL) — the SAME 664-byte CRT jump-table
  dispatcher duplicated in the binary: identical instruction streams,
  82 differing bytes all in displacement/jump-table fields (each
  copy's private table; asserted live from the sandbox by the suite)
- probe (16 seed-pairs at --seeds 8 --prefix 40001 over both rows):
  NO seed exits the dead-flag class into any semantic class —
  0x6fc327c0 6 pass + 2 UL, 0x6fc34250 4 pass + 4 UL; zero
  fail/flags/lift-trap/record-artifact at doubled budget
- hard rows all VERIFIED 4/4: float-hinted `0x6fc33e5b` + `0x6fc34085`
  (zero actual FP p-code ops in these bodies — the census hint is
  conservative; default path, no fp80 needed), `0x6fc34008` (the w2
  export's 2 UNRESOLVED BRANCHIND at 0x6fc34022/0x6fc34037),
  CALLOTHER rows `0x6fc36220`/`0x6fc362f0` (LOCK-family spinlock
  userops), DLL entry `0x6fc32bce`, static-CRT `__exit`/`_malloc`/
  `__nh_malloc`/`__global_unwind2`/`__local_unwind2`; biggest
  verified row `0x6fc349e2` (809 B, 1,844 ops)
- delta vs the current canonical corpus: 3760 rows (40-family
  CANONICAL_CORPUS_REPORT.md, d2net-w1's 63 among them) -> 3833 after
  (3635 V / 48 VD / 95 UL / 38 RA / 11 classified D / 2 INC / 4 UO);
  D2Net module corpus 63 -> 136 — **w1 ∪ w2 = 136/136 non-thunk
  census bodies, disjoint (asserted): the module census is CLOSED**
  (d2sound-widen2 precedent); 37 census thunks excluded by the frozen
  recipe (jmp stubs, every module lane's convention)
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar exceeded with honest numbers: 73 new D2Net
rows (>= 48 required), verdict table above, delta table vs the current
3760-row canonical corpus, rerun stable x2, ZERO unexplained DIVERGED
(zero DIVERGED at all; both non-pass rows are the named budget-edge
dead-flag class with seed-level pins + a doubled-budget probe, and
both are literally the same body twice). The mission's "75 non-leaf
census bodies" reconciled honestly: that figure is w1's nonleaf pool
count (75 = its 8 samples + band-excluded bodies); the exact w1-left
remainder from the census walk is 70 non-leaves + 3 leaves = 73, and
THIS lane took all 73 — D2Net is the second module in the graph with
a closed census (136/136 non-thunk bodies across the two lanes).

PROPOSALS:
1. canonical fold-in succession (d2net-difftest PROPOSAL 3 chain, now
   FOUR families pending in the worst case): landing this family = add
   one (label, report-path) row + the total constants to the canonical
   suite's FAMILIES (3760 -> 3833, family 40 -> 41). Owner-style edit,
   not made by this lane; coordinate with any other families landing
   this beat.
2. d2net-difftest PROPOSAL 2 stands: the recurring static-CRT UL row
   (_strncpy/_memset) deserves its one-line LIFTER.md §11 note — this
   lane adds a second datum: duplicated CRT bodies (0x6fc327c0 pair)
   hit the same class, so the note could cover "budget-edge dead-flag
   class recurs in static-CRT bodies across modules".
3. whole-module-census closure pattern: d2sound-widen2 (first) and
   d2net (second, smallest) prove the recipe — remaining modules'
   widen2 lanes can reuse select_*_w2.py's "remaining = census −
   landed strata" walk verbatim (census + strata read-only, sha
   assert, no new tooling).

NEXT: the module graph's remaining unclaimed DLLs (D2Gdi/D2Gfx-widen
successors, Bnclient/D2MCPClient/D2Multi/D2Lang/D2Launch/D2sound
widen2 rounds) via the same closure walk; D2Net needs nothing further
except the canonical fold-in.

FLEET_COORDINATION: ran concurrently with the wave-44 native lanes; my
persistent Ghidra project is d2net114b-w2b (separate lock file, the
w1 lane's d2net114b-b44 never opened); build dir glm2-d2net-widen2
only. No shared runtime/src or tools/recomp/difftest files modified.
