# status — glm2-d2net-difftest (wave 44, bench #58)

Lane: point the module-agnostic difftest harness at an ELEVENTH module —
D2Net.dll, the network/protocol module (packet helpers, connection
structs) — beyond Game.exe, DSETUP.dll, Storm.dll, D2Game.dll,
D2Common.dll, D2Win.dll, D2Client.dll and D2CMP.dll (the proven
selection recipe reused with one documented adaptation). LANDED.

1. **Corpus `d2net-w1`: 63 new rows** on the real D2Net.dll 1.14b
   PC-100x (sandbox reflink, sha256 `b2bf278c4f13d457…` == priv,
   53,302 B). Five strata, frozen pre-run, no priors (first D2Net
   selection): ord_leaf = EMPTY (the module exports ZERO census-leaf
   bodies); ord_call = the FULL eligible non-leaf pool — ALL 35
   ordinals ≤400 insns, the documented ≤15-band widening; small 12 /
   medium 8 (pool-limited) / nonleaf 8 census strata. Export facts:
   image base 0x6fc30000, ordinal base 10000, 37 slots — 36
   code-bearing + ONE empty (ord 10009), zero named exports, 36 unique
   VAs, zero aliases, zero census-missing ordinals; census 173
   functions / 37 thunks / 23 leaves; 105 imports; 2 BRANCHIND (1
   resolved). The w1 selection covers 100% of the export surface.
2. **Verdicts: 60 VERIFIED-IDENTICAL (95.2%) / 3 UNTRIAGED-LIVENESS
   (named) / 0 RECORD-ARTIFACT / 0 DIVERGED / 0 UNSUPPORTED-OPS.** Per
   stratum: ord_call 35/35, nonleaf 8/8, small 10/12, medium 7/8.
   Op-type coverage 100% (37/37 distinct ops in VERIFIED rows). Mean
   pass coverage 76.3% (31 rows at 100%). Reruns run2/run3 reproduce
   run1 exactly (63/63 verdicts AND per-seed outcomes); the 24
   seed-pair doubled-budget probe (`--seeds 8 --prefix 40001`) exits
   no classified class (one seed drifts UL→RA, adjacent bucket).
3. **The state-heavy warning did NOT bite.** Zero fail / flags /
   lift-trap / record-artifact anywhere in run 1 — the first module
   family with zero record-artifact rows. The 3 non-pass rows are the
   budget-edge dead-flag class (LIFTER.md §11): `0x6fc34940` (small,
   2,562-insn prefix), the recurring static-CRT `_strncpy 0x6fc35870`
   and `_memset 0x6fc35b60` (24-insn prefix). Ord 10001's
   Ghidra-unresolved indirect branch verified 4/4.
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   D2Net.dll and both 1.14d patch installers' patch.lst (1153 + 215
   lines, 0 bad) carry ZERO D2Net targets — a 1.14d install runs the
   base-install D2Net.dll, the exact bytes verified here (the
   base-install carryover finding, now seven DLLs wide).

## Corpus after the lane

Canonical combined corpus 2416 → **2479 unique rows** (2374 VERIFIED /
47 VERIFIED-DEADFLAG / 29 UNTRIAGED-LIVENESS / 26 RECORD-ARTIFACT / 2
classified DIVERGED / 1 INCONCLUSIVE / 0 UNSUPPORTED-OPS); D2Net module
corpus 0 → **63 rows**; module graph = 9 PEs. Full tables:
`build/glm2-d2net-difftest/d2n1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2net_difftest_test.py` → 20 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, no sockets — D2Net's "network" is data-plane
helpers only; priv/ read-only; run artifacts under
build/glm2-d2net-difftest/ (gitignored, unique per-run dirs). Tool state
== the frozen wave-44 chain every family ran under (run `20180a04…`,
compare `bc4146d6…`, scale `3096995e…`, pcodelift `fc227259…`).
