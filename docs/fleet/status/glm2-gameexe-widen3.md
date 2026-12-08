# status — glm2-gameexe-widen3 (wave 44)

Lane: widen round 3 — +96 NEW stratified Game.exe census bodies
(32 float-stratum / 24 small / 32 medium / 8 non-leaf incl. 2
non-leaf-float), disjoint from ALL four prior corpora (220 unique
priors) via chained `--exclude`; first widen round on the fixed
comparator at the astra `--prefix 20001` recipe.

Result: 96 rows → 88 VERIFIED-IDENTICAL (91.7%) / 5 UNTRIAGED-LIVENESS /
3 DIVERGED / 0 UNSUPPORTED-OPS. All 3 DIVERGED rows reduced + classified
comparator-suspect budget-edge record artifacts (xor / sub / shl with
UNSAT or mutually-exclusive lifted-side flag records; 0x47f8c0 resolves
to untriaged-liveness at `--prefix 40001` — the astra class verbatim);
no comparator change made or proposed. First non-leaf-float evidence:
`0x00473470` VERIFIED-IDENTICAL under seeded stubs AND the pin=0 regime
(8/8 seeds each). `0x00604df0` (100 float ops, fp80-standalone, deepest
exact row) budget-prefix with zero arithmetic divergence. Leaf float
hint pool now exhausts to TRUE zero (last 3 hints carry no float
p-code). Cumulative gameexe: 338 rows / 304 verified (89.9%) across 316
unique entries. ONE Ghidra project paid the 110 s analysis, removed at
lane close. Deliverables: GAMEEXE_WIDEN3.md (110 lines),
gameexe_widen3_test.py (11 fast tests, green), status + outbox.
Budget respected; no boot, no git writes, priv/ read-only.
