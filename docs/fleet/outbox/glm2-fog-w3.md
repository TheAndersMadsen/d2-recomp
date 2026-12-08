# outbox — glm2-fog-w3 (wave-44)

FILES:
- tests/glm_wave2/fog_w3_test.py (owned, new; 18 fast tests: the w3
  selection recipe on synthetic fixtures — EXHAUSTED non-leaf ordinal
  band beyond the frozen w1+w2 picks, float stratum = ALL float-hinted
  ordinal rows, census-missing walk, over-400 budget raise, thunk
  exclusion, disjointness, determinism; sandbox==priv sha256 pin;
  frozen shared-tool sha256-16 pins incl. export_pcode.py; corpus
  artifacts with SKIP-not-fail: selection shapes + zero priors
  overlap + the exact 102-pool walk, the widen3 BRANCHIND gate record
  with the skip's jumptables pinned, the Ghidra re-creation evidence
  (created 3 / failed 0 / seeds.json evidence slots), prepared jsonl
  == gated selection, verdict table 107/1/1 at `--prefix 20001`,
  per-stratum verdicts, zero-UNEXPLAINED-DIVERGED invariant (no
  fail/flags/lift-trap/lift-error/compile-error/driver-error
  anywhere; the 2 non-pass rows are exactly the named set), the two
  named rows' seed/site/ord pins, op coverage 42/44 over VERIFIED
  rows (the two FLOAT ops pinned to the RA row), rerun stability x2
  (verdicts AND per-seed outcomes), the doubled-budget probe (16
  pairs, zero semantic seeds) and the 3651 -> 3760 delta)
- docs/fleet/FOG_W3.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-fog-w3.md (owned, new)
- this outbox
- untracked scratch under build/glm2-fog-w3/ (regenerable; no game
  bytes tracked anywhere): sandbox reflink Fog.dll (sha256
  `896f09a25a4f…` == priv, 176,180 B), fog_census.json (byte-copy of
  the frozen w1 census, project fog114b-b44 — REUSED, no re-census),
  select_fog_w3.py + fog3_ord_call3.txt + fog3_float4.txt +
  fog3_missing3.txt + fog3_ord_over400.txt + fog3_gated.txt +
  all_entries.txt + selection.json (frozen pre-run), seeds.json
  (evidence slots), seed_run/ (meta_w3.json + pcode_w3.jsonl +
  summary_w3.txt + seed.log + seed_failed.json==[]),
  fog3_pcode.json + fog3b_pcode.json + fog3_pcode_sel.json (the
  gated merge), provenance.json, prepared fog/, fog3-run{1,2,3}/,
  probe-seeds8/ (2 rows x 8 seeds x prefix 40001), fog3_nonpass.txt,
  fog3_tables.md (scale.py report), run{1,2,3}.log, probe.log,
  pcode_export{,_over400}.log, pcodelift_fp80.py (byte-copy of the
  d2common-widen2 wrapper, sha256 `3006113e…`)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py/seed_functions.py byte-identical before and after
  every invocation (frozen wave-44 state: run `20180a04…`, compare
  `bc4146d6…`, scale `3096995e…`, pcodelift `fc227259…`, export
  `a30aa813…`); the persistent Ghidra project fog114b-b44 is the one
  intentional mutation (3 functions created — the re-creation recipe,
  d2common-widen3 precedent on its project)

VERIFY:
- python3 tests/glm_wave2/fog_w3_test.py
  -> Ran 18 tests in 0.084s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in ~1.7s — OK (harness untouched)
- corpus (fog3-run1, seeds 0-3, jobs 3, cache off, prefix 20001,
  fp80 wrapper lifter): | fog | 107 | 1 | 1 | | 109 |
  VERIFIED-IDENTICAL 107 (98.2%) / UNTRIAGED-LIVENESS 1 /
  RECORD-ARTIFACT 1 / DIVERGED 0 / INCONCLUSIVE 0 / UNSUPPORTED-OPS 0;
  per stratum ord_call3 101/102, float4 3/4, missing3 2/2,
  ord_over400 1/1; mean pass coverage 80.7% (53 rows at 100%),
  op coverage 42/44 distinct ops in VERIFIED rows, 100/109 run a
  seed to function end
- rerun stability x2: fog3-run2 + fog3-run3 (fresh workdirs) ==
  run1 on all 109 verdicts AND per-seed outcomes
- the 2 non-pass rows (all named): RECORD-ARTIFACT `0x6ff61b40`
  (ord 10198, float4) seed 0 — lifted `and` record @ `0x6ff61b43`
  UNSAT for its own CF/OF/PF images (FLAG_POLICY.md class); seeds
  1-3 pass byte-identical incl. all 71 float ops under exact fp80 —
  zero float-arithmetic divergence (gameexe/d2common finding, now
  three modules wide). UNTRIAGED-LIVENESS `0x6ff6fc80` (ord 10206)
  — seed 0 the same record class (`xor` @ `0x6ff6fc91`), seed 3
  budget-edge dead-flag prefix (LIFTER.md §11)
- probe (probe-seeds8, 16 seed pairs at --seeds 8 --prefix 40001):
  zero fail/flags/lift-trap/lift-error seeds anywhere;
  `0x6ff61b40` 5 pass / 3 UL (dead-flag prefix class at doubled
  budget); `0x6ff6fc80` 5 pass / 2 RA (same xor site) / 1 UL
  (prefix agrees for the full 40000)
- selection (selection.json, frozen pre-run): non-leaf ordinal rows
  150 eligible / 17 w1 / 30 w2 ord_call2 / 1 w2-nonleaf2 overlap
  (`0x6ff6f670`) -> 102 remaining — the brief's "103" is the
  pre-widen2 arithmetic, exact walk = 102, pinned; float ordinal
  rows ALL 4 (10019/10083/10084/10198); census-missing ords
  10134/10207/10214; ord_over400 ord 10190 (564 insns); zero priors
  overlap asserted. Gate (widen3 recipe): re-created ord 10207
  (`0x6ff698f0`, 2,024 insns) excluded — 4 BRANCHIND with 2
  UNRESOLVED 0-target records (pc `0x6ff6a00f`/`0x6ff6a236`) —
  110 frozen -> 109 run
- Ghidra re-creation: seed_functions.py on fog114b-b44 — created 3,
  failed 0 (project 599 -> 763 fns); the 2 verified bodies pass
  4/4 seeds; the 3rd is the named gate skip
- family closure: 206 of 211 unique code ordinal VAs carry a
  differential row; residue = 4 census-thunk aliases (1-insn jmp;
  by-design exclusion in every corpus lane) + ord 10207 (the gate
  skip); Fog module corpus 96 -> 150 -> 259
- delta vs the combined corpus: canonical refresh-3 2838 + the
  twelve landed post-refresh-3 families (813: d2sound-w1 86 +
  d2gfx-w1 71 + d2glide-w1 41 + d2ddraw-w1 54 + bnclient-w1 54 +
  fog-widen2 54 + d2direct3d-w1 41 + d2launch-w1 41 + d2multi-w1 41
  + d2mcpclient-w1 79 + d2lang-w1 79 + d2sound-widen2 172) = 3651
  combined before; +109 -> **3760 combined after** (3564 V / 47 VD /
  95 UL / 38 RA / 10 D all classified / 2 INC / 4 UO). Zero new
  semantic divergence; corpus DIVERGED stays 10, all named-mechanism
- make poc test runtime -> exit 0; python3 tools/repo_guard.py tree
  -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar exceeded with honest numbers: 109 new Fog
rows (>= 60 required), verdict table above, delta table vs the
canonical 2838-row denominator plus the twelve landed
post-refresh-3 families, rerun stable x2, ZERO unexplained DIVERGED
(zero fail/flags/lift-trap anywhere; both non-pass rows carry named
sites + classes + the doubled-budget probe). The Fog.dll ordinal
surface is CLOSED: every non-thunk unique code ordinal VA has a
differential row except ord 10207, re-created in Ghidra and then
named-gated on its 2 unresolved-BRANCHIND records (the widen3 gate
class; lifter-trap risk documented, not hidden). The float stratum
verifies under exact fp80 with zero arithmetic divergence, and the
census-missing recipe (Ghidra re-creation -> verify) is proven 2/2.

PROPOSALS:
1. ord 10207 (`0x6ff698f0`) succession (lifter/comparator owners, not
   this lane): the body's 2 unresolved 0-target BRANCHIND records
   (pc `0x6ff6a00f`/`0x6ff6a236`) sit in the region no seed reaches
   before the trap class fires (the d2sound-widen2 ord_missing
   precedent, "the 40% of its body no seed reaches"); a jumptable
   seed from the switch dispatcher (the resolved pair at pc
   `0x6ff69bdf`/`0x6ff69c8b` came from Ghidra analysis) or a
   documented trap-row class would close the last ordinal VA.
2. canonical refresh: fold the twelve post-refresh-3 families + this
   lane — the exact per-family rows are in FOG_W3.md's delta table
   (3760 = 2838 + 813 + 109); stops the base drift five lanes have
   accrued since refresh-3.
3. FLAG_POLICY record-class census: the UNSAT-lifted-record class now
   has row-level specimens across storm, d2common, d2win, d2sound,
   d2launch, d2mcpclient, d2lang and fog (w1 2 + widen2 4 + w3 2);
   a comparator rule distinguishing "record UNSAT naming its OWN
   entry" (always stream-identical here) is deadflag-comparator-rule
   succession.

NEXT: Fog is closed. The module-graph follow-ons with real value:
(a) the canonical refresh (data-only, fast, stops drift); (b) the
PC-100x stragglers still un-probed as families are down to zero —
the remaining OPEN items are cross-module successions (the gate-skip
class, the record-class rule), not module families.
