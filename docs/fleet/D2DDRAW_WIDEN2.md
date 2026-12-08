# D2DDRAW_WIDEN2 — the D2DDraw.dll widen round (wave-44 bench)

**Lane:** glm2-d2ddraw-widen2 (flash, native; launched 2026-10-09; root
late-flush landing after the lane went quiet post-run pre-write — the
evidence was complete on disk).

**Provenance:** D2DDraw.dll reflink sandbox under `build/glm2-d2ddraw-widen2/sandbox/`
(sha256 `718754ff75cd81f5…` == priv); prepared corpus + census reused from
`build/glm2-d2ddraw-difftest/` (the w1 lane's frozen artifacts); selection
frozen pre-run with chained `--exclude` over ALL 54 w1 entries — zero
overlap, asserted in the suite. Wrapper: the lane-local
`pcodelift_fp80.py` pattern (imports the live lifter per run — generation
lifter `7610c85fe06bfbf1…`, the shr-record-repair succession).

## Result (ddw2-run1..3, prefix 20001, seeds 4, x3 verdict-identical)

| category | rows |
|---|
| VERIFIED-IDENTICAL | 105 |
| UNTRIAGED-LIVENESS | 4 |
| **total** | **109** |

Zero fail / zero lift-trap / zero UNSUPPORTED-OPS / zero
RECORD-ARTIFACT in the corpus generations. `probe-seeds8` (5 rows × 8
seeds at prefix 40001): 1 proven RECORD-ARTIFACT + 3 untriaged — the
probe's own classification, recorded as probe evidence (not folded; the
canonical cites the 20001 corpus generations).

## The 4 named UL rows (budget-edge liveness, no trace divergence)

`0x6f8e6e3b` / `0x6f8e6e91` / `0x6f8e7fda` / `0x6f8e9ee0` — the §11
prefix class (identical streams, budget-edge liveness), consistent with
every widen2 family.

## Selection

Census remainder after excluding all 54 w1 rows; the largest clean
slice at the standard recipe. Zero w1 overlap is suite-asserted
(test_disjoint_from_w1).

## Gates

- `python3 tests/glm_wave2/d2ddraw_widen2_test.py` — OK
- `make poc test runtime` — exit 0
- `python3 tools/repo_guard.py tree` — clean

## Canonical fold

refresh-11 (root): D2DDraw_widen2 folds as the 50th family — canonical
5,031 → **5,140 rows / 50 families / 22 PEs**.
