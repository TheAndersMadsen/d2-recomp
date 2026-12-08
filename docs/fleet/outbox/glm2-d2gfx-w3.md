# outbox: glm2-d2gfx-w3 — root direct landing (2026-10-09)

FILES: tests/glm_wave2/d2gfx_w3_test.py (4 tests, SKIP-not-fail),
docs/fleet/D2GFX_W3.md (50 lines), this status + outbox.

CORPUS: w3-run1..3 (prefix 20001, seeds 4, x3 identical): 11 rows = 8
VERIFIED-IDENTICAL + 2 UNTRIAGED-LIVENESS + 1 classified DIVERGED
0x6faa1970 (the SHL-record emit defect — the SHL twin of the storm SHR
row; the SHL twin of find_shr_of_fixes is the named next lifter
succession). The verified-deadflag wrapper (w3-ver-20001/-ver2-20001,
x2 identical): both UL rows verify pass-deadflag. Zero w1/w2 overlap;
71 + 182 + 11 = 264 of 278 non-CJ census.

PROVENANCE: whole-binary p-code export from the persistent project
d2gfx114b-b44 (6s reuse, 278 functions); the 11 over-200 bodies
extracted; lifter 7610c85fe06bfbf1…; sandbox/pe reused from the w2
tree.

GATES: lane suite OK (4 tests); make poc test runtime exit 0;
repo_guard clean.

CANONICAL: refresh-13 — D2GFX_W3 folds; canonical 5,376 -> 5,387 rows
/ 51 families / 22 PEs (VD 73, UL 146, DIVERGED 5).
