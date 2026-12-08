# outbox: glm2-d2direct3d-widen2 — root landing (2026-10-10)

FILES: tests/glm_wave2/d2direct3d_widen2_test.py (24 tests),
docs/fleet/D2DIRECT3D_WIDEN2.md (70 lines), this status + outbox.

CORPUS: d3w2-run1..3 (prefix 20001, seeds 4, x3 identical): 177 rows =
171 VERIFIED-IDENTICAL + 6 UNTRIAGED-LIVENESS (the §11 budget-edge
prefix class), zero fail/lift-trap/RA/INCONCLUSIVE. Zero w1 overlap
(chained --exclude over all 41 w1 entries, suite-asserted); 41 + 177 =
218 = every non-thunk census body (census CLOSED, second module after
D2sound to close end-to-end).

PROVENANCE: sandbox D2Direct3D.dll reflinked from priv
(cb1437e7aa435748… == priv, 110,651 B); generation lifter 3006113ef6…
(wrapper snapshot; the live lifter at run time was 7d15b2ff… via the
lane-local pcodelift_fp80.py wrapper); census/strata reused from
build/glm2-d2direct3d-difftest/.

GATES: lane suite OK (24 tests); make poc test runtime exit 0;
repo_guard clean.

CANONICAL: refresh-14 — D2Direct3D_widen2 folds as the 53rd family;
canonical 5,387 -> 5,553 rows / 53 families / 22 PEs.
