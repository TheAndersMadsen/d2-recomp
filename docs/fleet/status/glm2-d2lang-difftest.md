# status — glm2-d2lang-difftest (wave 44, bench, r3 relaunch)

Lane: point the module-agnostic difftest harness at a SIXTEENTH module —
D2Lang.dll, the language/localization module (string tables, font indexes,
case-mapping) — reusing the proven selection recipe unchanged. COMPLETE
(r3): the r1/r2 instances died to rate limits mid-run; the r3 core run
late-flushed doc + test (commit `4239d78`) but died before writing
status/outbox — this relaunch verified the frozen evidence end-to-end,
added fresh x2 stability reruns on both policies, completed the doc to
the ≤70-line family convention, and wrote the missing reports.

1. **Corpus `d2lang-w1`: 79 new rows** on the real D2Lang.dll 1.14b
   PC-100x (sandbox reflink, sha256 `d4fd2f9625bbaf74…` == priv ==
   prepared copy — re-verified this session). Five strata, frozen
   pre-run, no priors: ord_leaf = ALL 32 census-leaf ordinals; ord_call
   = 15 banded non-leaf ordinals; small 12 / medium 12 leaves; nonleaf
   8. Export facts (test-pinned via stdlib PE walk): image base
   0x6fc40000, ordinal base 10000, 61 slots ALL code-bearing, 61 unique
   VAs (zero aliases), 47 named exports ALL `Unicode`-class — the
   game's whole wide-string layer. Ords 10019/10020 are .rdata DATA
   exports (storm ord-561 class, excluded); census 237 functions / 14
   thunks / 64 leaves; 2/2 BRANCHIND resolved; 3 float-hinted excluded.
2. **Verdicts: 76 VERIFIED-IDENTICAL (96.2%) / 1 UNTRIAGED-LIVENESS
   (named) / 1 RECORD-ARTIFACT (named) / 1 DIVERGED — named,
   witnessed budget-edge placement artifact / 0 unexplained DIVERGED /
   0 UNSUPPORTED-OPS.** Per stratum: ord_leaf 32/32, ord_call 15/15,
   nonleaf 8/8, small 11/12, medium 10/12. Op coverage 100% (38/38 in
   VERIFIED rows); mean pass coverage 67.9%; 64/79 run a seed to
   function end.
3. **Stability, now x2-fresh post-landing.** Frozen runs: run2/run3 ==
   run1 and ver2 == ver1 (79 verdicts AND per-seed outcomes). This
   relaunch re-executed the exact recipe into fresh workdirs —
   `d2l1-run4`/`-run5` (default) and `d2l1-ver3`/`-ver4` (verified
   DEADFLAG policy) — all four identical to their frozen baselines,
   verdict-for-verdict and seed-for-seed.
4. **Every non-pass row classified.** `_strncpy 0x6fc44d40` (medium):
   seed-3 PF image born at the 20001-insn boundary; at the doubled
   40001 window the same seed witnesses pass-deadflag (probe: zero
   fail seeds under BOTH policies) — budget-edge placement artifact,
   witnessed. `FUN_6fc49cf0`: seed-3 lifted `cmp` record after
   `0x6fc49cf1` UNSAT for its own operand images (FLAG_POLICY.md
   class). Its seeds 0-2 + `_memset 0x6fc47ee0` seed 1 (24-insn
   prefix) are the budget-edge dead-flag class (pass-deadflag under
   the opt-in verified policy). `_strncpy`/`_memset` = the static-CRT
   body class D2Win named.
5. **1.14d provenance pinned.** No `priv/game/1.14d/` MANIFEST row for
   D2Lang.dll and zero D2Lang patch.lst targets in both 1.14d patch
   installers (intake.py parse; live rescan re-verified: 1153 + 215
   lines, 0 bad) — a 1.14d install runs the base-install 1.14b bytes
   verified here (the base-install carryover finding, twelve DLLs
   wide).

## Corpus after the lane

3239 → **3318 unique rows** (3152 V / 47 VD / 78 UL / 35 RA / 4 D all
named-classified / 2 INC / 0 UO) across **35 families / 18 PEs**;
d2launch-w1 (41 rows) not folded — lane partial. Delta table:
`docs/fleet/D2LANG_MODULE_DIFFTEST.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2lang_difftest_test.py` → 18 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2lang-difftest/ (gitignored, unique per-run dirs). Tool
state == the frozen wave-44 chain (pcodelift `fc227259…`, lifter hash
`a1eff3f044d9` on every run log, r1 through r3-relaunch).

## placement succession (root, 2026-10-09)

The gameexe verified-deadflag sweep wrapper re-run at the 40001 window:
`d2l1-ver5-40001`/`d2l1-ver6-40001` (79 rows — 76 V + 2 VD + 1 RA + 0 DIVERGED;
rerun x2 identical): the 0x6fc44d40 placement FAIL verifies pass-deadflag
exactly as the doc's doubled-window probe predicted (seed 3's PF image born at
the 20001-insn boundary). Canonical cites ver5-40001; DIVERGED 8 -> 7 corpus-wide.
