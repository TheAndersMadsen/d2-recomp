# status — glm2-d2cmp-widen2 (wave 44, bench)

Lane: d2cmp-w2 — the second D2CMP difftest stratum (successor to the
landed glm2-d2cmp-difftest, `d2cmp-w1`, 67 rows). Continuation of a
killed prior instance of THIS lane: its build tree
(`build/glm2-d2cmp-widen2/` — census, frozen selection, prepared
module, run1, partial triage scripts) was intact on disk and was
reused verbatim; run1's results were never re-litigated, only
re-pinned.

Delivered:
- 343 new D2CMP rows (`d2cmp-w2`): ord_nonleaf ALL 63 remaining
  non-leaf ordinals <=400 insns, float ALL 18 float-hinted census
  bodies (incl. the module's only float-hinted export ordinal
  0x6fe19640 = ord 10000) under the fp80 wrapper, census_nonleaf ALL
  262 remaining non-leaf bodies <=200 insns; zero w1 overlap.
- Verdicts (run1, seeds 0-3, prefix 20001): VERIFIED-IDENTICAL 317
  (92.4%) / UNTRIAGED-LIVENESS 21 / DIVERGED 5 (all five classified
  and named: 2 fnstsw IE-bit float rows, 1 oracle tail-CALLIND stop,
  2 FLAG_POLICY-uncovered stale-flag rows) / 0 RECORD-ARTIFACT rows /
  0 UNSUPPORTED-OPS. Float stratum 15/18 with ZERO float-arithmetic
  divergences; 0x6fe19640 VERIFIED-IDENTICAL.
- Reruns d2m2-run2/run3 == run1 (verdicts AND per-seed outcomes);
  doubled-budget probe (26 rows x 8 seeds x prefix 40001) with
  row-movement pins and zero forbidden-class seeds.
- Suite tests/glm_wave2/d2cmp_widen2_test.py: 13 tests OK.
- Delta: canonical refresh-5 4125 (44 families) + 343 -> 4468 rows /
  45 families; D2CMP family 67 -> 410; still 22 PEs.

Gates: `make poc test runtime` exit 0; `python3 tools/repo_guard.py
tree` clean; shared difftest tools byte-identical to the frozen
wave-44 state (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py
`3096995e…`, pcodelift.py `fc227259…`).

Honest notes:
- The prior instance died mid-triage (~12:28 Oct 9); its triage
  scripts were completed/re-run under `build/venv/bin/python` (the
  system python lacks unicorn — run.py RE-EXECs under the venv when
  imported, which is why the triage drivers must be venv-launched).
- The two uncovered-producer fail rows upgrade to UL at 2x budget —
  their stale-flag intervals close; the fnstsw IE rows are NOT
  budget-edge (NaN-draw dependent; a290 gains s7, afd0 gains s5/s7).
- Out of scope, documented: 5 census-missing ordinals, 1 ordinal
  >400 insns, 1 unresolved-BRANCHIND VA (exported+prepared, not run).

## placement succession (root, 2026-10-09)

The lane's own doubled-budget probe prediction verified at the 40001 window:
`d2m2-run5-40001`/`d2m2-run6-40001` (343 rows — 319 V + 18 UL + 3 RA + 3
DIVERGED; rerun x2 identical): the two budget-edge FAIL rows 0x6fe210fb /
0x6fe2365d classify untriaged-liveness; two UL rows pass outright (0x6fe19070,
0x6fe28a1a); three UL rows upgrade to proven RECORD-ARTIFACT (0x6fe12f90,
0x6fe13540, 0x6fe27caf — the FLAG_POLICY xor producers). The three IE rows
(a290/afd0/20070) keep failing at 40001 as probed. Canonical cites
run5-40001; DIVERGED 7 -> 5 corpus-wide.
