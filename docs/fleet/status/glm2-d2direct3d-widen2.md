# status — glm2-d2direct3d-widen2 (wave-44)

Lane: extend D2Direct3D.dll in the differential corpus beyond w1's 41
rows — the remaining eligible non-leaf band, the fp80 float stratum,
the over-400 bodies — same recipe + gates. Result: **census CLOSED**
(41 + 177 = 218 = every non-thunk census body; second module after
D2sound to close end-to-end).

- Provenance: sandbox D2Direct3D.dll reflinked from
  priv/game/1.14b/PC-100x/D2Direct3D.dll, sha256
  `cb1437e7aa435748842042f123398ba51152d9b7b879dad1afb877d16ce48fe8`
  (110,651 B, sandbox == priv). 1.14d carryover facts re-asserted (no
  MANIFEST row; zero patch.lst targets — w1's provenance.json).
- Selection FROZEN pre-run on w1's frozen census (select_widen2.py;
  census facts only, no banding): cen_leaf 25 / nonleaf 124 (incl.
  the PE entry 0x6f8ab318) / over400 4 / float 24 = 177 unique
  bodies, disjoint from all 41 w1 entries (asserted); 218-closure
  asserted. The one float+over-400 body (0x6f8a2040, 726 insns) is
  assigned to `float`, keeping `over400` the no-float stratum.
- Export+prepare (project d2direct3d114b-b44 reused, wall 7 s): 177
  fns / 66,328 ops / 49 distinct ops (w1: 38) / 42 BRANCHIND 40
  resolved; the 2 unresolved sites live in FUN_6f8af382 and NO seed
  reaches them — the row PASSES. Float rows lift via the
  pcodelift_fp80 wrapper (fp80-standalone; snapshot `3006113e…`
  byte-identical to d2common-widen2's).
- RESULT (run1, seeds 4, prefix 20001, wall 13.6 s): **171
  VERIFIED-IDENTICAL (96.6%) / 6 UNTRIAGED-LIVENESS (named) /
  0 RECORD-ARTIFACT / 0 DIVERGED / 0 UNSUPPORTED-OPS.** cen_leaf
  23/25, nonleaf 122/124, over400 4/4, float 22/24. 15 of 24 float
  rows carry real float p-code; ZERO float-arithmetic divergence
  (every non-pass seed is the integer dead-flag class). Coverage mean
  64.9% (57 rows at 100%); 141/177 run a seed to function end; op
  coverage 49/49 in VERIFIED rows; LOCK/UNLOCK paths verify.
- The 6 non-pass rows, all LIFTER.md §11 budget-edge dead-flag
  (stream identical): 0x6f8a19b0 (s3), 0x6f8a9bf0 (all 4 seeds),
  0x6f8a9ec0 (s2), 0x6f8ad2ad (s3), 0x6f8aeb90 (s0), 0x6f8aff80
  (s1/s3). Reruns run2/run3 == run1 on all 177 verdicts AND per-seed
  outcomes.
- Probe (6 rows × seeds 0–7 × prefix 40001, 48 pairs): zero
  fail/flags/lift-trap; 27 pass / 18 UL / 3 record; ONE run1-seed
  placement drift (0x6f8aff80 s1 UL → record, adjacent buckets); the
  records name stable producers (xor @ 0x6f8aff8d, sub @ 0x6f8aff83,
  sub @ 0x6f8a9ec0 — the FLAG_POLICY class).
- Delta vs the combined corpus: canonical refresh-4 (3610 / 38
  families / 20 PEs) + d2multi-w1 41 + fog-w3 109 = 3760 before →
  **3937 after**. D2Direct3D module corpus 41 → 218.
- Tool state == the frozen wave-44 set: run.py `20180a04…`,
  compare.py `bc4146d6…`, scale.py `3096995e…`; lifter/runtime
  `f2afd8c9eddf`. No shared file touched.
- Gates: tests/glm_wave2/d2direct3d_widen2_test.py 20/20 OK;
  `make poc test runtime` exit 0; `python3 tools/repo_guard.py tree`
  clean.

Files: tests/glm_wave2/d2direct3d_widen2_test.py,
docs/fleet/D2DIRECT3D_WIDEN2.md (70 lines), this status,
docs/fleet/outbox/glm2-d2direct3d-widen2.md. Scratch (untracked,
regenerable): build/glm2-d2direct3d-widen2/** — no game bytes tracked.

## canonical fold (root, 2026-10-10)

refresh-14 folds this family as the canonical's 53rd (rows 5,387 ->
5,553): 171 V + 6 UL. D2Direct3D census: 218/218 non-thunk bodies
(census CLOSED).
