# status — glm2-d2win-widen2 (wave 44, bench #52b)

Lane: the d2win-difftest NEXT — extend D2Win.dll with the 178-row
non-leaf ordinal band taken WHOLE (the w1 ord_call pool, no band
sampling). Same recipe + gates. LANDED.

1. **Corpus `d2win-widen2`: 178 ordinal rows -> 174 unique bodies,
   157 NEW rows** (>= 60 bar). Sandbox reflink (sha256
   `5db1c83b1f57dbfc…` == priv == the w1 sandbox — the 1.14d
   base-install provenance carries over unchanged). All 4 of the
   module's surplus alias rows live in the band: `0x6f910900` (3
   insns) carries ordinals 10064/10085/10092/10103/10181. Zero
   float-hinted rows; 5/5 BRANCHIND resolved; 203 imports validated;
   persistent Ghidra project `d2win114b-b44` reused (export wall
   10 s, no re-analysis). Frozen wave-44 tool state (run `20180a04…`,
   compare `bc4146d6…`, scale `3096995e…`, pcodelift `fc227259…`,
   export_pcode `a30aa813…`).
2. **Verdicts: 167 VERIFIED-IDENTICAL (96.0%) / 5 UNTRIAGED-LIVENESS
   (named) / 2 RECORD-ARTIFACT (named) / 0 DIVERGED / 0
   UNSUPPORTED-OPS.** The 157 new rows: 152 V (96.8%) + 4 UL + 1 RA.
   Mean pass coverage 71.2% (52 rows at 100%); 126/174 run a seed to
   function end; op-type coverage 37/37 distinct ops in VERIFIED rows.
   Reruns run2/run3 == run1 on all 174 verdicts AND per-seed outcomes;
   the 17 overlap rows == w1's independent d2u1-run1 likewise.
3. **Every non-pass row classified; zero unexplained DIVERGED (zero
   DIVERGED at all).** RECORD-ARTIFACT: `0x6f90c380` seeds 0/1 — the
   SAME row AND `add @ 0x6f90c3b5` producer w1 named (FLAG_POLICY
   stale-record class, stream identical), reproduced; NEW
   `0x6f90d220` seed 1 (`test @ 0x6f90d27c`, same class).
   UNTRIAGED-LIVENESS (budget-edge dead-flag prefixes, LIFTER.md §11):
   `0x6f90cd40`, `0x6f90e8d0`, `0x6f90cf20`, `0x6f913c70`,
   `0x6f90f5d0` (whose seeds 1/3 are the documented HL-003 oracle
   class, `fault-esp @ 0x6f90f760` — the exact recurring site w1
   recorded; named, not re-litigated). Doubled-budget probe
   (`--seeds 8 --prefix 40001`): no seed exits its class; every RA
   names the same two producers; the HL-003 site unchanged (1/3/7).
4. **Ordinal closure.** 23 leaf ordinals (w1) + 178 non-leaf rows
   (this lane) = 201 of 206 slots witnessed; the 5 unseen are 2
   census-missing (10056/10059), 1 thunk, 2 over-400 bodies — nothing
   cheap remains unrun in the D2Win ordinal band.

## Corpus after the lane

Combined corpus **2349 → 2506 unique rows** (canonical 958 / 17
families + d2common-w1 280 + d2common-w2 977 + d2win-w1 70 +
d2client-w1 64 + this lane's 157 new; 22 families): 2409 VERIFIED /
22 VERIFIED-DEADFLAG / 55 UNTRIAGED-LIVENESS / 17 RECORD-ARTIFACT /
2 classified DIVERGED / 1 INCONCLUSIVE / 0 UNSUPPORTED-OPS. D2Win
module corpus 70 → **227 unique rows**. Full table:
`build/glm2-d2win-widen2/d2w2_tables.md`.

## Verification (all green, see outbox)

- `python3 tests/glm_wave2/d2win_widen2_test.py` → 23 tests OK
- `python3 tests/glm_wave2/d2win_difftest_test.py` → w1 suite OK (17)
- `python3 tools/recomp/difftest/test_difftest.py` → harness OK (untouched)
- `make poc test runtime` → exit 0
- `python3 tools/repo_guard.py tree` → clean (sandbox bytes gitignored)

No git writes, no boot, priv/ read-only; run artifacts under
build/glm2-d2win-widen2/ (gitignored, unique per-run dirs). No shared
runtime/src or tools/recomp file touched.

## Finalize r2 (2026-10-09) — prior attempt's numbers re-verified REAL

The first instance was restart-cancelled mid-finalization (doc + status
+ evidence tree landed; outbox missing). r2 re-verified every claimed
number by fresh execution before writing the outbox: frozen selection
re-derived byte-identical (178 rows -> 174 bodies / 17 overlap / 157
new / 0 float); corpus re-run x2 into d2w2-verify-r2-run{1,2}/ with the
exact frozen recipe + tool state gives the identical table (167/2/5/0)
and coverage stats (71.2% mean / 52 at 100% / 126 seed-to-end); five
runs (run1/2/3 + verify-r2 x2) are IDENTICAL on all 174 rows at verdict
AND per-seed granularity; non-pass set == the named seven; zero
DIVERGED; probe + w1-overlap cross-checks still hold. No corrections
to D2WIN_WIDEN2.md were needed. Evidence: build/glm2-d2win-widen2/
verify-r2/ (+ gates.txt, compare_runs.out). All gates green.
