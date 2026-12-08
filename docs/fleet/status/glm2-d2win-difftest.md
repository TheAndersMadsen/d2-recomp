# status — glm2-d2win-difftest (wave 44, bench #48)

Lane: point the module-agnostic difftest harness at a SEVENTH module —
D2Win.dll, the windowing/UI-control module — beyond Game.exe, DSETUP.dll,
Storm.dll, D2Game.dll and D2Common.dll (the proven selection recipe is
reused unchanged). LANDED.

1. **Corpus `d2win-w1`: 70 new rows** on the real D2Win.dll 1.14b
   PC-100x (sandbox reflink, sha256 `5db1c83b1f57dbfc…` == priv). Five
   strata, frozen pre-run, no priors (first D2Win selection): ord_leaf =
   ALL 23 census-leaf code-bearing ordinals; ord_call = 15 banded
   non-leaf ordinals; small 12 / medium 12 leaves; nonleaf 8. Export
   facts: image base 0x6f900000, ordinal base 10000, 206 slots ALL
   code-bearing, zero named exports, zero empty slots, 202 unique code
   VAs; census 546 functions / 87 thunks / 74 leaves; 203 import slots
   validated; 7/7 BRANCHIND resolved.
2. **Verdicts: 66 VERIFIED-IDENTICAL (94.3%) / 3 UNTRIAGED-LIVENESS
   (named) / 1 RECORD-ARTIFACT (named) / 0 DIVERGED / 0
   UNSUPPORTED-OPS.** Per stratum: ord_leaf 23/23, nonleaf 8/8, small
   11/12, medium 11/12, ord_call 13/15. Op-type coverage 100% (39/39
   distinct ops in VERIFIED rows). Mean pass coverage 66.9%. Reruns
   run2/run3 reproduce run1 exactly (70/70 verdicts AND per-seed
   outcomes); the 32 seed-pair doubled-budget probe (`--seeds 8
   --prefix 40001`) exits no classified class.
3. **Every non-pass row is classified.** The RECORD-ARTIFACT
   (`0x6f90c380` ord 10124) is FLAG_POLICY.md stale-record class: UNSAT
   `add` record after `0x6f90c3b5` (PF/SF claims), stream identical.
   The 3 UNTRIAGED-LIVENESS rows are the budget-edge dead-flag class:
   `_strncpy 0x6f914570`, `0x6f90f5d0` (ord 10168; plus 2 deterministic
   HL-003 oracle fault-esp seeds, named), `_memset 0x6f9172d0`
   (24-insn prefix). Zero DIVERGED at all.
4. **1.14d provenance pinned honestly.** `priv/game/1.14d/` ships no
   D2Win.dll and both 1.14d patch installers' patch.lst (1153 + 215
   lines, 0 bad) carry ZERO D2Win targets — a 1.14d install runs the
   base-install D2Win.dll, the exact bytes verified here (the
   storm/d2game/d2common base-install finding, now four DLLs wide).

## Corpus after the lane

Canonical combined corpus 1238 → **1308 unique rows** (1231 VERIFIED /
22 VERIFIED-DEADFLAG / 38 UNTRIAGED-LIVENESS / 14 RECORD-ARTIFACT / 2
classified DIVERGED / 1 INCONCLUSIVE / 0 UNSUPPORTED-OPS); D2Win module
corpus 0 → **70 rows**. Full tables:
`build/glm2-d2win-difftest/d2u1_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2win_difftest_test.py` → 17 tests OK
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2win-difftest/ (gitignored, unique per-run dirs). Tool state
== the frozen wave-44 chain every family ran under (run `20180a04…`,
compare `bc4146d6…`, scale `3096995e…`, pcodelift `fc227259…`).
