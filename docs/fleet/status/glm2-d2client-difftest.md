# status — glm2-d2client-difftest (wave 44, bench #47)

Lane: point the module-agnostic difftest harness at a SIXTH module —
D2Client.dll, the client-side render/input module — beyond Game.exe,
Storm, D2Game and D2Common (the storm/d2game/d2common selection recipe
is reused). LANDED.

1. **Corpus `d2client-w1`: 64 new rows** on the real D2Client.dll 1.14b
   PC-100x (sandbox reflink, sha256 `f9cb265e6bda…` == priv,
   1,175,609 B) — module fact: only **4 export slots** (ordinal base
   10001, ALL code-bearing, 1 named export "QueryInterface", zero empty
   slots), so census leaves carry the corpus where D2Common's 1246
   ordinals did. Six strata, frozen pre-run, no priors (first D2Client
   selection): ord_leaf = ALL 2 census-leaf ordinals; ord_call = ALL 2
   non-leaf ordinals; small 12 (≤48 insns) / medium 12 (≤200) /
   leafwide 24 (≤400, new band sized to the module) / nonleaf 12 (≤200;
   no float, no computed jump anywhere). Census 2,845 functions / 874
   thunks / 327 leaves. Prepared: 64 bodies / 24,333 ops / 39 distinct
   ops; 1,146 imports validated; 35 BRANCHIND all resolved (157 table
   targets across 5 functions, largest a 16-site switch in `0x6fb9af70`).
2. **Verdicts: 62 VERIFIED-IDENTICAL (96.9%) / 2 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 DIVERGED / 0 UNSUPPORTED-OPS.** Per
   stratum: ord_leaf 2/2, ord_call 2/2, small 12/12, medium 12/12,
   leafwide 22/24, nonleaf 12/12. Op-type coverage 100% (39/39 in
   VERIFIED rows); mean pass coverage 64.5% (14 rows at 100%); 57/64
   rows run a seed to function end; static-CRT `_strncpy` + `_strchr`
   and the biggest row `FUN_6fba09bf` (1,840 ops) verified.
3. **Every non-pass row is classified and named** (both leafwide,
   standard budget-edge prefix dead-flag class): `0x6fb9af70` — seed 2
   CF/PF/SF/ZF dead-write prefix, 3 seeds complete clean;
   `0x6fb9e740` — seeds 0/3 CF/OF/PF/SF/ZF + PF/SF/ZF prefixes, 2 seeds
   complete clean. Doubled-budget probe (`--seeds 8 --prefix 40001`):
   ALL 16 seeds stay pass / untriaged-liveness; zero semantic classes.
   Reruns run2/run3 == run1 (64/64 verdicts AND per-seed outcomes).
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   D2Client.dll (no MANIFEST row) and both 1.14d patch installers'
   patch.lst (1153 + 215 lines, 0 bad) carry ZERO D2Client targets — a
   1.14d install runs the base-install D2Client.dll, the exact bytes
   verified here (base-install reuse now four DLLs wide: storm,
   d2game, d2common, d2client).

## Corpus after the lane

Canonical 958 (17 families) + d2common-w1 280 (post-canonical) + this
lane 64 = **1302 unique rows** (1227 VERIFIED / 22 VERIFIED-DEADFLAG /
37 UNTRIAGED-LIVENESS / 13 RECORD-ARTIFACT / 2 classified DIVERGED / 1
INCONCLUSIVE / 0 UNSUPPORTED); zero cross-family overlap possible
(distinct modules). Full table: `build/glm2-d2client-difftest/
d2l1_tables.md`. The canonical report does not yet fold d2common-w1 —
refreshing it is a PROPOSAL (not this lane's edit).

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2client_difftest_test.py` → 16 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2client-difftest/ (gitignored, unique per-run dirs); tool
state = the frozen wave-44 canonical set (scale `3096995e…`, run
`20180a04…`, compare `bc4146d6…`, pcodelift `fc227259…`, lifter/runtime
`a1eff3f044d9`).
