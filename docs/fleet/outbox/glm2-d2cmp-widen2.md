# outbox — glm2-d2cmp-widen2 (wave 44, bench)

FILES:
- tests/glm_wave2/d2cmp_widen2_test.py (owned, new; 13 fast tests:
  the widen2 exhausted-pool selection recipe on synthetic fixtures
  (ord_nonleaf w1-filtered, float ALL float-hinted, census_nonleaf
  chained excludes minus unresolved-BRANCHIND, disjointness,
  determinism), sandbox==priv sha256 pin, frozen census shape
  523/28/116 + exactly 18 float-hinted bodies + float ordinal
  10000 -> 0x6fe19640, selection facts (63/18/262 pools,
  unresolved-BI exclusion, zero w1 overlap), prepared jsonl == 343
  selection entries + the excluded body, 52 distinct ops, verdict
  table 317/21/5 at `--prefix 20001`, zero record-artifact/flags/
  lift-trap rows, all 26 non-pass rows named with per-seed outcome
  pins, RA producer pins, op coverage 50/52 over VERIFIED rows,
  rerun stability x2 (verdicts AND per-seed outcomes), the
  doubled-budget probe (26 rows x 8 seeds x prefix 40001: no
  forbidden-class seeds, per-row verdict pins incl. the 13540 RA
  upgrade + 12f90's 4-RA-seeds-yet-UL fold, run1-fail seeds stay
  fail on the stable rows, budget-edge inconclusive seeds pinned,
  the a290 s6 RA producer site) and the 4125 -> 4468 canonical
  delta arithmetic)
- docs/fleet/D2CMP_WIDEN2.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2cmp-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2cmp-widen2/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2CMP.dll (sha256
  `08535bef41b2…` == priv, 159,798 B), d2cmp_census_w1.json (the
  frozen w1 census bytes; regenerated fresh in persistent project
  d2cmp114b-w2, sha256-identical), select_d2cmp.py (w1's, reused)
  + select_widen2.py + d2m2_*.txt strata + all_entries.txt +
  selection.json (FROZEN pre-run), provenance.json, d2m2_pcode.json
  (filtered export, 344 fns / 74,083 ops / 52 distinct ops),
  prepared d2cmp-w2/, d2m2-run{1,2,3}/ (seeds 0-3, jobs 3, cache
  off, prefix 20001, fp80 wrapper lifter), probe-seeds8/ (26
  non-pass rows x 8 seeds x prefix 40001), d2m2_tables.md (scale.py
  report roll-up over runs 1-3 + probe), run{1,2,3}.log, probe.log,
  census/pcode/meta export logs, triage_*.py (read-only triage
  drivers: fails/20070/deep/window/pages/ie), reruns.sh, nonpass.txt
- NOTE (continuation): a prior instance of this lane died mid-triage
  after run1; its build tree was reused verbatim (no re-selection,
  no re-preparation, run1 never re-litigated — only re-pinned). The
  triage drivers import run.py, which RE-EXECS under build/venv when
  unicorn is missing — they must run under build/venv/bin/python.
- NO shared files touched: run.py `20180a04…`, compare.py
  `bc4146d6…`, scale.py `3096995e…`, pcodelift.py `fc227259…`
  (frozen wave-44 state, re-hashed after every invocation); the
  persistent Ghidra project is d2cmp114b-w2 (separate lock file).

VERIFY:
- python3 tests/glm_wave2/d2cmp_widen2_test.py
  -> Ran 13 tests in ~0.4s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in ~1.8s — OK (harness untouched)
- corpus (d2m2-run1, seeds 0-3, jobs 3, cache off, prefix 20001,
  pcodelift_fp80 wrapper):
  VERIFIED-IDENTICAL 317 (92.4%) / UNTRIAGED-LIVENESS 21 /
  DIVERGED 5 (all classified) / RECORD-ARTIFACT rows 0 /
  UNSUPPORTED-OPS 0; per stratum ord_nonleaf 59/63, float 15/18,
  census_nonleaf 243/262; mean pass coverage 74.3%, 130 rows at
  100%, 282/343 run a seed to function end; 52 distinct ops, 50/52
  covered by VERIFIED rows (BRANCHIND + FLOAT_SQRT only in non-pass
  bodies)
- rerun stability x2: d2m2-run2 + d2m2-run3 (fresh workdirs) ==
  run1 on all 343 verdicts AND per-seed outcomes
- the 5 DIVERGED rows, all classified (zero unexplained; seed pins
  in the suite, triage evidence in triage_*.py outputs):
  1. `0x6fe1a290` s1+s2 (float, 840 insns): fnstsw IE-bit — after
     FCOMP unordered (NaN from seeded pages vs image constant) the
     lifted host-x87 FSW sets IE (bit 0), Unicorn leaves it 0; EAX
     differs by exactly that bit (axor==0x1) at the `fnstsw ax`
     record; masked AH identical (0x7d/0x45) at every such record.
  2. `0x6fe1afd0` s2 (float): same class.
  3. `0x6fe20070` s1: oracle tail-CALLIND stop — `call [esp+0x28]`
     is the body's last insn; oracle stops ok at 85 events, lifted
     continues through the stub to limit; prefix + 3 calls
     byte-identical.
  4. `0x6fe210fb` s0: stale CF/PF images from `cmp dword [ebp+0xc],0`
     (memory form = FLAG_POLICY-uncovered); stream identical for all
     20,001 records; at 2x budget the interval closes -> UL.
  5. `0x6fe2365d` s1: stale PF/ZF from `dec ebx` (uncovered
     producer); 18,573 identical records; UL at 2x budget.
- probe (probe-seeds8, 26 rows x 8 seeds, prefix 40001): ZERO
  flags/lift-trap/lift-error/compile-error/driver-error seeds;
  `0x6fe28a1a` passes outright; `0x6fe13540` upgrades to
  RECORD-ARTIFACT (xor@`0x6fe13571` s3/s6); `0x6fe12f90` gains 4
  proven-RA seeds (sub@`0x6fe12fa5` s0/s1/s7, xor@`0x6fe12fc3` s5)
  yet stays UL (s6 liveness-witnessed — RANK fold); rows 4-5
  classify UL; the IE rows keep failing (a290 +s7, afd0 +s5/s7)
  while a290 s6 classifies RA at the run1 producer site
  (xor@`0x6fe1a2a4`); 20070 s1 stays fail; 2 budget-edge
  oracle-stop inconclusive seeds (28a1a s1, 138f0 s2)
- float stratum: `0x6fe19640` (ord 10000 — the module's only
  float-hinted export ordinal, 1,227 B / 87 float insns)
  VERIFIED-IDENTICAL at 66% coverage under exact fp80; `__ftol
  0x6fe21420` 100%; INT2FLOAT/TRUNC/ROUND + the FLOAT_* set all
  agree — zero float-arithmetic divergences (gameexe + d2common-w2
  result, now three modules wide)
- 1.14d provenance (carried from w1, asserted by w1's suite): no
  MANIFEST row, zero patch.lst targets — base-install 1.14b bytes
- make poc test -> exit 0; make runtime -> exit 0 (no C touched);
  python3 tools/repo_guard.py tree -> clean (sandbox bytes
  gitignored)

STATUS: done. Evidence bar met with honest numbers: 343 new D2CMP
rows (>= 48 required), all three targeted strata exhausted
(non-leaf ordinals + float-hinted bodies incl. the float ordinal +
census non-leaf bodies), verdict table above, delta table vs the
canonical refresh-5 4125-row denominator (which deliberately did
NOT fold this in-flight lane), rerun stable x2, zero UNEXPLAINED
DIVERGED — all five are named with seed-level pins, producer-site
pins, mechanism classification, and a doubled-budget probe. The
canonical owner folds +343 -> 4468 rows / 45 families at landing.

PROPOSALS:
1. canonical roll-up: add the d2cmp-w2 family row + fold the two
   totals (4125 -> 4468, 44 -> 45 families) in
   CANONICAL_CORPUS_REPORT.md + its suite constants (owner-style
   edit, not made by this lane; the delta test here carries the
   arithmetic).
2. FLAG_POLICY successor note: `_strncpy` (w1/d2common/d2win) and
   now memory-form `cmp` + `dec` producers sit in the uncovered
   class by design; a one-line LIFTER.md §11 note naming the
   "uncovered producer + stream-identical prefix" row shape (and
   its fail->UL budget-close behavior seen here on 210fb/2365d)
   would save future lanes a triage round.
3. fnstsw IE fidelity: the lifted fp80 runtime sets the x87
   exception flag on unordered compare where Unicorn's FCOMP does
   not; if the fp80 lane ever wants these two rows VERIFIED, an
   oracle-side FSW exception-flag model (or a comparator rule with
   the same conservatism as FLAG_POLICY) is the lever — analysis
   first, pcodelift/runtime edits = PROPOSALS.
4. D2CMP census-missing ordinals (10015/10057/10066/10068/10075)
   remain; the d2common-w3/d2sound-w2 seed_functions re-creation
   precedent covers them if a successor lane wants the last 5
   export slots.
5. The triage drivers live in build/ and import run.py — they must
   be launched with build/venv/bin/python (run.py re-execs under
   the venv when imported bare); worth one line in DIFFTEST.md if
   the harness owner agrees.

NEXT: the remaining 1.14b DLLs with widenable surfaces (D2Game-w3?
D2Common-w3 evidence was pruned — re-run needed) or the
cof-firing-path-re lane, which now has 410 verified D2CMP bodies
(incl. the whole float surface) to anchor on. Rows remain cheap
(wall 23 s for 343).

FLEET_COORDINATION: ran concurrently with the wave-44 lanes; build
dir glm2-d2cmp-widen2 only; no shared runtime/src or tools/recomp
files modified; Ghidra project d2cmp114b-w2 (own lock file).
