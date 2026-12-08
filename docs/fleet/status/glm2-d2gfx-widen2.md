# status — glm2-d2gfx-widen2 (wave-44 bench, first widen round)

Lane: take the largest clean slice of the D2gfx.dll census remainder
beyond the landed d2gfx-w1 (71 rows), same recipe + gates as the other
widen2 lanes. r2 relaunch (r1 stalled pre-write, zero files; this
instance front-loaded the build dir and landed everything).

- Provenance FIRST: sandbox D2gfx.dll is a reflink of
  priv/game/1.14b/PC-100x/D2gfx.dll, sha256 `e0368aa1…` (81,974 B,
  sandbox == priv); 1.14d carries no D2gfx of its own (w1's frozen
  patch.lst scan re-pinned, byte-copy in the lane dir). Census
  regenerated from the persistent project `d2gfx114b-b44` and
  BYTE-IDENTICAL to the frozen w1 census (wall 3 s).
- Selection frozen pre-run (select_widen2.py; export-before-freeze):
  182 unique bodies — ord_nonleaf ALL 31 remaining non-leaf ordinals
  <=400 insns (exhausted; leaf side empty by construction), float ALL 3
  census-hinted bodies (incl. ord 10023 0x6faa4440), cen_leaf 11 +
  cen_nonleaf 137 (<=200-insn pools exhausted). Chained exclude over
  ALL 71 w1 entries — zero overlap asserted; pre-run p-code exclusion
  of 0x6faaa06d (two unresolved BRANCHINDs).
- Prepared 182 / 29,318 ops / 38 distinct ops / 92 imports / 12
  p-code leaves.
- RESULT (d2fw2-run1, seeds 4, jobs 3, prefix 20001): **177
  VERIFIED-IDENTICAL (97.3%) / 4 UNTRIAGED-LIVENESS (named) /
  1 DIVERGED (classified) / 0 RA rows / 0 INCONCLUSIVE / 0
  UNSUPPORTED-OPS.** Wall 9.0 s; mean pass coverage 73.1%, 58 rows at
  100%, 138/182 run a seed to end, op coverage 38/38 over VERIFIED
  rows. Per stratum: ord_nonleaf 31/31, float 3/3, cen_leaf 11/11,
  cen_nonleaf 133/137.
- The DIVERGED row `0x6faa68ac` (seed 2 only): stale `dec` flag images
  after 0x6faa68b3 (PF/ZF/SF), stream otherwise identical — the
  d2cmp-widen2 FLAG_POLICY-uncovered-producer class; doubled-budget
  probe (seeds 8 / prefix 40001, all 5 non-pass rows) resolves it into
  the §11 prefix class (37,144-insn agreement) — placement, not
  semantics. Zero unexplained DIVERGED; zero semantic-divergence seeds
  in the probe.
- Float question CLOSED module-wide: zero FLOAT_*/conversion p-code
  ops in BOTH dumps (45,343 ops); the 3 census-hinted bodies are x87
  control/data-movement and all VERIFY; the 17 CALLOTHER support ops
  sit in 3 VERIFIED rows. The fp80 wrapper engaged per-p-code (float
  rows would take fp80-standalone; none carried float ops).
- Ordinal surface CLOSED: 71/71 census-eligible unique VAs carry rows
  across w1+w2 (39 + 32); the 11 without = 9 computed-jump ordinals +
  census-missing 10030/10033. Family corpus 71 -> 253 = 253/278
  non-thunk census bodies (91.0%); named residual 25 bodies.
- Rerun stable x2: d2fw2-run2/-run3 == run1 on all 182 verdicts AND
  per-seed outcomes (suite-asserted).
- Delta: canonical refresh-9 (4849 rows / 48 families) -> **5031 / 49
  families** when the owner folds (22 PEs unchanged).
- Tool state: run.py `b5fc6b68…`, compare.py `1c2e0769…`, scale.py
  `87a09df9…`, LIVE pcodelift.py `7610c85fe06bfbf1…` (wrapper-loaded),
  fp80.c `ae515fc5…`, lifter/runtime `af1cd1bf1699`.
- Gates: tests/glm_wave2/d2gfx_widen2_test.py 19/19 OK;
  `make poc test runtime` exit 0; `python3 tools/repo_guard.py tree`
  clean.

Files: tests/glm_wave2/d2gfx_widen2_test.py,
docs/fleet/D2GFX_WIDEN2.md (70 lines), this status,
docs/fleet/outbox/glm2-d2gfx-widen2.md. Scratch (untracked,
regenerable): build/glm2-d2gfx-widen2/** — no game bytes tracked.

## canonical fold (root, 2026-10-09)

refresh-10 folds this family as the canonical's 49th (rows 4849 -> 5031):
319->... this row: 177 V + 4 UL + 1 classified DIVERGED 0x6faa68ac (the
named stale-dec flag-image class, §11 prefix at doubled budget). D2gfx
ordinal surface CLOSED 71/71; float question CLOSED module-wide.

## static-deadflag succession (root, 2026-10-09)

The static-deadflag wrapper re-run: `d2fw2-ver-20001`/`-ver2-20001`
(x2 identical): 3 UL rows verify pass-deadflag (0x6faa513e, 0x6faa687b,
0x6faa9705) and 1 upgrades to proven RA (0x6faaa660 — the probe's
own-entry record class). 0x6faa68ac stays a classified DIVERGED.
Canonical cites ver-20001.
