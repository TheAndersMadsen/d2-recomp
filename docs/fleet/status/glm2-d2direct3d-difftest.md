# status — glm2-d2direct3d-difftest (wave-44 bench, RELAUNCH r2)

Lane: point the module-agnostic difftest harness at D2Direct3D.dll (the
Direct3D renderer module — texture, vertex, transform helpers; the last
of the four render-wrapper families). SEVENTEENTH module family, 17th
PE in the corpus. Prior attempt died to a GLM rate limit before writing
anything (the roster's 5th limiter casualty, clean); this r2 landed.

- Provenance FIRST: sandbox D2Direct3D.dll is a reflink of
  priv/game/1.14b/PC-100x/D2Direct3D.dll, sha256
  `cb1437e7aa435748842042f123398ba51152d9b7b879dad1afb877d16ce48fe8`
  (110,651 B, sandbox == priv). A 1.14d install ships no D2Direct3D.dll
  of its own: no MANIFEST row and zero patch.lst targets in BOTH 1.14d
  patch installers (tools/intake.py scan: classic 1153 + LoD 215 lines,
  0 bad) — the base-install 1.14b PC-100x bytes are what a 1.14d
  install runs (carryover finding re-proven).
- Module shape: image base 0x6f8a0000, ordinal base 10000, exactly ONE
  export slot — ord 10000 -> 0x6f8a1000, a 2-insn census leaf
  (COPY/LOAD/INT_ADD/RETURN; the D2DDraw/D2Glide GetProcAddress(10000)
  video-driver dispatch shape), zero named exports. Census 245
  functions / 27 thunks / 54 leaves; 24 float-hinted bodies excluded
  (no-float rule), zero computed jumps, 5 over-400. The PE entry point
  0x6f8ab318 (73 insns) is census-backed but not band-picked — a named
  widen2 pool member.
- Selection frozen pre-run (select_d2direct3d.py, the d2glide-w1
  one-ordinal recipe): 41 unique bodies — ord_leaf 1 (exhaustive),
  ord_call 0, small 12 + medium 12 leaves, nonleaf raised 8 -> 16.
- Prepared 41 / 16,819 ops / 38 distinct ops; 2 BRANCHIND resolved;
  114 imports.
- RESULT (run1, seeds 4, prefix 20001): **36 VERIFIED-IDENTICAL (87.8%)
  / 5 UNTRIAGED-LIVENESS (named) / 0 RECORD-ARTIFACT / 0 DIVERGED / 0
  UNSUPPORTED-OPS.** The complete export surface verified (ord_leaf
  1/1); small 10/12, medium 9/12, nonleaf 16/16. Mean pass coverage
  57.1% (10 rows at 100%), op coverage 38/38, 29/41 run a seed to
  function end. Static-CRT _memset/_strlen/_strchr verify; _strncpy
  budget-edge (the D2Win/Fog/D2Glide/D2Client class, five modules wide).
  Non-pass rows (ALL LIFTER.md §11 dead-flag, stream identical):
  _strncpy 0x6f8afa10 (s1/s3), 0x6f8a6690 (s0), 0x6f8a9420 (s0/s2),
  0x6f8a3390 (s3), 0x6f8ab210 (all 4 seeds, 2562-insn stream class).
- Probe (40 seed pairs, seeds 8 / prefix 40001): zero fail/flags/
  lift-trap; run1 seeds keep outcomes except TWO placement drifts
  (0x6f8a3390 s3 and _strncpy s3 flip UL -> record between adjacent
  policy buckets) each naming a stable producer (test @ 0x6f8a33a8;
  shr @ 0x6f8afa2d); _strncpy/0x6f8a6690 gain in-class UL seeds (4/5).
- Rerun stable x2: d3r1-run2 + d3r1-run3 == run1 on all 41 verdicts
  AND per-seed outcomes (suite-asserted).
- Delta vs the combined corpus: canonical refresh-3 2838 + the five
  landed post-refresh-3 families (d2sound 86 + d2gfx 71 + d2ddraw 54 +
  d2glide 41 + bnclient 54 = 306) = 3144 before -> **3185 after** (3032
  V / 47 VD / 72 UL / 30 RA / 2 classified D / 2 INC / 0 UO).
  D2Direct3D corpus 0 -> 41.
- Harness untouched: run.py `20180a04…`, compare.py `bc4146d6…`,
  scale.py `3096995e…`, pcodelift.py `fc227259…`, export_pcode.py
  `a30aa813…` — the frozen wave-44 state throughout.
- Gates: tests/glm_wave2/d2direct3d_difftest_test.py 19/19 OK;
  `make poc test runtime` exit 0; `python3 tools/repo_guard.py tree`
  clean.

Files: tests/glm_wave2/d2direct3d_difftest_test.py,
docs/fleet/D2DIRECT3D_MODULE_DIFFTEST.md (70 lines), this status,
docs/fleet/outbox/glm2-d2direct3d-difftest.md. Scratch (untracked,
regenerable): build/glm2-d2direct3d-difftest/** — no game bytes tracked.

UPDATE (duplicate-launch instance, 2026-10-09): a further relaunch of
this lane began after the landing (commit `d3602c2`); it re-pinned the
sha256, re-ran the suite (19/19 OK), re-read all three landed reports
(41 rows / 36+5, zero cross-run mismatches), added an INDEPENDENT fresh
workdir `verify-r2/` (36 pass / 5 UL == run1 on all 41 verdicts AND
per-seed outcomes; frozen tool state re-hashed) and re-ran the gates
(`make poc test runtime` exit 0; repo_guard tree clean). Lane stood
down — evidence bar was already met by the landing; nothing rewritten.
