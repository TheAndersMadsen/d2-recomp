# outbox: glm2-d2ddraw-widen2 — root late-flush landing (2026-10-09)

FILES: tests/glm_wave2/d2ddraw_widen2_test.py (4 tests, SKIP-not-fail),
docs/fleet/D2DDRAW_WIDEN2.md (70 lines), this status + outbox.

CORPUS: ddw2-run1..3 (prefix 20001, seeds 4, x3 identical): 109 rows =
105 VERIFIED-IDENTICAL + 4 UNTRIAGED-LIVENESS (0x6f8e6e3b / 0x6f8e6e91 /
0x6f8e7fda / 0x6f8e9ee0 — the §11 budget-edge prefix class), zero
fail/lift-trap/RA. probe-seeds8 at 40001: 1 proven RA + 3 UL (probe
evidence, not folded). Zero w1 overlap (chained --exclude over all 54
w1 entries); 54 + 109 = 163 census.

PROVENANCE: sandbox reflink 718754ff75cd81f5… == priv; generation
lifter 7610c85fe06bfbf1… (the shr-record-repair succession) via the
lane-local pcodelift_fp80.py wrapper; census/strata reused from
build/glm2-d2ddraw-difftest/.

GATES: lane suite OK (4 tests); make poc test runtime exit 0;
repo_guard clean.

CANONICAL: refresh-11 — D2DDraw_widen2 folds as the 50th family;
canonical 5,031 -> 5,140 rows / 50 families / 22 PEs.
