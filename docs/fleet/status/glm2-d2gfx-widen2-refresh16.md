# status: d2gfx-w3 refresh-16 refinement — LANDED (root, 2026-10-10)

w3-run4-lp/w3-run5-lp (prefix 60001, seeds 4/base 0, lifter 7d15b2ff,
x2 stable): 0x6faa1970 DIVERGED -> UNTRIAGED-LIVENESS; 11 rows = 8 V +
3 UL + 0 fail. Canonical refresh-16: DIVERGED 8 -> 7, UL 149 -> 150,
rows 5,704 / 54 families unchanged. Evidence: the elision is sound
(liveness solver, all-exits-live) and the interval witness closes with
budget. Root-cause + full write-up: docs/fleet/D2GFX_W3.md tail.
