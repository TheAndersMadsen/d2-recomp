# outbox: glm2-d2lang-widen1 — root late-flush landing (2026-10-10)

FILES: tests/glm_wave2/d2lang_widen1_test.py (4 tests, SKIP-not-fail),
docs/fleet/D2LANG_WIDEN1.md (49 lines), this status + outbox.

CORPUS: d2l2-run1..3 (prefix 20001, seeds 4, x3 identical): 140 rows =
131 VERIFIED-IDENTICAL + 8 UNTRIAGED-LIVENESS + 1 classified DIVERGED
0x6fc45f80 (ZF/OF diverge after the `add eax, ebx` @0x6fc45f87 — the
flag-record emit defect from the generation lifter 0c082b8a…, pre-
repair). Zero w1 overlap (chained --exclude over all 79 w1 entries);
79 + 140 = 219 census.

PROVENANCE: sandbox D2Lang.dll reflinked from priv (d4fd2f9625bbaf74…
== priv); generation lifter 0c082b8abd186a3b… (pre-repair); census/
strata reused from build/glm2-d2lang-difftest/.

GATES: lane suite OK (4 tests); make poc test runtime exit 0;
repo_guard clean.

CANONICAL: refresh-15 — D2LANG_WIDEN1 folds as the 54th family;
canonical 5,564 -> 5,704 rows / 54 families / 22 PEs.
