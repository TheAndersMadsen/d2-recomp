# outbox — glm2-fog-widen2 (wave 44, bench)

FILES:
- tests/glm_wave2/fog_widen2_test.py (owned, new; 17 fast tests:
  the widen2 selection recipe on synthetic fixtures (w1-filtered
  pools minus ALL w1 entries, banded ord_call2/nonleaf2, no-float
  rule, chained excludes, determinism), sandbox==priv sha256 pin,
  frozen shared-tool sha256-16 pins, corpus artifacts with
  SKIP-not-fail: selection shapes + zero-w1-overlap, frozen pool
  facts, prepared jsonl == selection, verdict table 44/5/4/1 at
  `--prefix 20001`, per-stratum verdicts, zero-UNEXPLAINED-DIVERGED
  invariant (no flags/lift-trap/lift-error/compile-error/driver-error
  anywhere; the 10 non-pass rows are exactly the named set),
  classified-row seed/site/ord pins, op coverage 39/39 over VERIFIED
  rows, rerun stability x2 (verdicts AND per-seed outcomes), the
  doubled-budget probe (80 pairs, zero semantic seeds on the 9
  UL/RA rows, the classified fail pinned) and the 3144 -> 3198 delta)
- docs/fleet/FOG_WIDEN2.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-fog-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-fog-widen2/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink Fog.dll (sha256
  `896f09a25a4f…` == priv, 176,180 B), fog_census.json (byte-copy of
  the frozen w1 census, project fog114b-b44 — REUSED, no re-census),
  select_fog_w2.py + fog2_ord_call2.txt + fog2_nonleaf2.txt +
  all_entries.txt + selection.json (frozen pre-run), provenance.json
  (pools + runs + probe + delta + tool state), fog2_pcode.json
  (filtered export, 54 fns / 23,681 ops / 39 distinct ops), prepared
  fog/, fog2-run{1,2,3}/, probe-seeds8/ (10 rows x 8 seeds x prefix
  40001), triage-66330*/ (the fail-row dissection: lifted.c C-level
  evidence, both-side trace replays at 20001/40001/7.8M budgets),
  fog2_tables.md (scale.py report roll-up), run{1,2,3}.log,
  pcode_export.log, gate_poc_test_runtime.log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py byte-identical before and after every invocation
  (frozen wave-44 state: run `20180a04…`, compare `bc4146d6…`,
  scale `3096995e…`, pcodelift `fc227259…`, export `a30aa813…`);
  the persistent Ghidra project fog114b-b44 reused read-only

VERIFY:
- python3 tests/glm_wave2/fog_widen2_test.py
  -> Ran 17 tests in 0.129s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.699s — OK (harness untouched)
- corpus (fog2-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | fogw2 | 44 | 5 | 4 | 1 | 54 |
  VERIFIED-IDENTICAL 44 (81.5%) / UNTRIAGED-LIVENESS 5 /
  RECORD-ARTIFACT 4 / DIVERGED 1 (classified) / INCONCLUSIVE 0 /
  UNSUPPORTED-OPS 0; per stratum ord_call2 25/30, nonleaf2 19/24;
  mean pass coverage 56.0%, op coverage 39/39 distinct ops in
  VERIFIED rows, 33/54 run a seed to function end
- rerun stability x2: fog2-run2 + fog2-run3 (fresh workdirs) ==
  run1 on all 54 verdicts AND per-seed outcomes
- the 10 non-pass rows (all named): 5 UNTRIAGED-LIVENESS
  `0x6ff61390`/`0x6ff621b0`/`0x6ff68780`/`0x6ff70770`/`0x6ff7d51e`
  (budget-edge dead-flag prefix class); 4 RECORD-ARTIFACT
  `0x6ff620f0` (ord 10128)/`0x6ff62a50` (ord 10141)/`0x6ff6c480`
  (ord 10064)/`0x6ff67360` (census body) — the FLAG_POLICY UNSAT
  record class, same as w1's. 1 DIVERGED, CLASSIFIED:
  `0x6ff66330` (ord 10188, ord_call2) seed 3, `shr ecx,2` @
  `0x6ff66369` — lifted.c computes the shr's PF mux then ELIDES the
  PF store (architecturally dead: rep movsd/mov touch no flags,
  `and ecx,3` rewrites PF before any reader; LIFTER.md §11, the
  elider working as designed); oracle defines PF=1 anyway, one
  pre-state carries the shl's stale PF=0, observable stream
  byte-identical (21-entry pc stream, GPRs, 19,988 writes, 1 call).
  The automatic dead-flag witness needs the interval to close inside
  the prefix; it stays open at the last collapsed index at ANY
  budget — the rep copies 0x768f990 dwords (497 MB, ~124M iters), so
  the 7.8M-insn probe ends at the oracle's PAGE cap mid-rep
- probe (probe-seeds8, 80 seed pairs at --seeds 8 --prefix 40001):
  zero fail/flags/lift-trap seeds on the 9 UL/RA rows (several gain
  passing seeds; `0x6ff7d51e` seed 3 = budget-edge oracle-stop
  inconclusive); `0x6ff66330` seed 3 keeps the single dead PF image
  at 20001/40001/7.8M, seeds 4-7 draw pass/pass-prefix/RA — no new
  semantic seeds anywhere
- selection pools (selection.json, frozen pre-run): non-leaf
  ordinal rows 150 eligible / 15 w1 picks / 133 remaining -> 30
  banded; census non-leaf bodies 378 (w1 rule) / 370 after all 96
  w1 exclusions -> 24 banded; zero w1 overlap asserted. The brief's
  "152 non-leaf ordinal rows + 379 census bodies" (w1 PROPOSALS 1
  prose) rounds over alias/float-hint/400-bound edge rows; exact
  frozen-census walk: 150/370
- delta vs the combined corpus: canonical refresh-3 2838 (27
  families / 11 PEs, CANONICAL_CORPUS_REPORT.md) + the five landed
  post-refresh-3 families (d2sound-w1 86 + d2gfx-w1 71 + d2glide-w1
  41 + d2ddraw-w1 54 + bnclient-w1 54 = 306) = 3144 combined before;
  +54 -> **3198 combined after** (3040 V / 47 VD / 72 UL / 34 RA /
  3 D all classified / 2 INC / 0 UNSUP). Fog module corpus 96 ->
  150. In flight and NOT folded: d2sound-widen2, d2direct3d,
  d2lang r2, d2launch
- make poc test runtime -> exit 0 (tail: "PASS runtime/winshim");
  python3 tools/repo_guard.py tree -> clean (sandbox bytes
  gitignored)

STATUS: done. Evidence bar met with honest numbers: 54 new Fog rows
(>= 48 required), both targeted pools entered, verdict table above,
delta table vs the canonical 2838-row denominator plus the five
landed post-refresh-3 families, rerun stable x2, zero UNEXPLAINED
DIVERGED — the single DIVERGED row is named, classified
(LIFTER.md §11 dead-flag elision, C-level proven in lifted.c), and
pinned across three budgets with the witness-unreachable mechanism
documented (unbounded rep). Honest caveat: that row counts in the
corpus's DIVERGED bucket (2 -> 3) under the comparator's current
witness rule; its observable stream is byte-identical and the
elision is correct-by-construction — upgrading it is comparator
succession work (PROPOSALS 1), not misreportable as UL/VERIFIED by
this lane.

PROPOSALS:
1. deadflag-comparator-rule succession (compare.py, not this lane's
   file): extend the dead-flag witness to accept an interval whose
   producing instruction's in-trace successor stream contains NO
   reader of the flag before its rewrite — statically provable here
   from the trace's own pc set (rep movsd/mov ecx,edx don't touch
   flags; and ecx,3 at +2 insns rewrites PF); alternatively accept an
   interval opened at the last collapsed index when that instruction
   is a budget-cut string op whose completion is unreachable (page/
   insn cap). Would upgrade `0x6ff66330` to VERIFIED-DEADFLAG (the
   elision proof is already C-level: lifted.c computes the mux and
   drops the store) without weakening the rule's safety property.
2. canonical roll-up: the next canonical refresh should fold
   d2sound-w1 + d2gfx-w1 + d2glide-w1 + d2ddraw-w1 + bnclient-w1 +
   fog-widen2 — this lane's delta table carries the exact rows
   (3198 = 2838 + 86+71+41+54+54 + 54).
3. pcodelift owners: none — the §11 elider behaved correctly on
   `0x6ff66330`; this row is evidence FOR the elider, not against it.

NEXT: `fog-w3` closes the family: the remaining 103 non-leaf ordinal
rows (133 - 30), the 4 float-hinted ordinal rows through an explicit
fp80 stratum (d2common-widen2 recipe), and the 3 census-missing
ordinals via Ghidra re-creation; select_fog_w2.py + the frozen census
reuse unchanged.

## outbox addendum — static-deadflag succession (root, 2026-10-09)

See the status addendum: fog2-run4-sdead/run5-sdead verify four rows under the
static flag-liveness witness; canonical cites run4-sdead. Evidence:
build/glm2-fog-widen2/fog2-run{4,5}-sdead/ + static_dead_data.jsonl.
