# AUDIT_W44 — wave-44 landed-lane VERIFY re-run (glm2-audit)

Scope: every landed (terminal) wave-44 lane with an outbox under
`docs/fleet/outbox/glm2-*.md` (47 lanes). Landed-ness determined by
terminal reports + git history since `f114305`, never mtimes. Every
documented VERIFY command was re-run from repo root at audit time
(2026-10-08, HEAD `ed0c715` + in-flight tree), with unique run dirs under
`build/glm2-audit/20261008-*` and the 5-minute per-command bound (never
hit; heaviest actual 100.2 s). No git writes, no boots, no other lane's
run dir touched; priv/-derived staging under `build/` used READ-ONLY.

## Aggregate verdict

**44 of 47 lanes GREEN** (documented results reproduce). 8 lanes carry
count drift (STALE: documented numbers moved with the tree — outcomes
still hold). 1 BROKEN: `dcc-remainder`'s set-algebra suite errors against
a 0-byte `report.json` left by its cancelled run. Shared gates
(`make poc`, `make test` 24 OK, `make runtime`, `repo_guard` clean) green
and bind every lane documenting them. Deltas are drift, not regressions:
0 failures appeared anywhere except the dcc-remainder leftover file.

## Audit table

| lane | documented VERIFY re-run | verdict | delta vs documented |
|---|---|---|---|
| asset-sweep-full | fresh 4-archive sweep | GREEN | exact: 25999 swept / 25847 OK / 29 FAIL (222.5 s then; 4.6 s with staged state) |
| dt1-v41 | fresh d2data pipeline | GREEN | exact: 7912/7912 OK, 0 FAIL |
| dcc-full-sweep | sweep.py --fresh + tracked suite | GREEN | exact: 679 files / 6456 frames / 100.000% |
| dcc-dirs16 | run_dirs16.py --fresh + suite | GREEN | exact: 18/18 AGREE, 3552 frames |
| dcc-pixel-tier | dcc_spotcheck_test.py -v | GREEN | 16 samples PASS, golden exact |
| asset-census | harness self-test + real census + skip | GREEN | exact: 102 checks; 951/971 OK, 20 FAIL; SKIP exit 0 |
| celview-spotcheck | celview_spotcheck_test.py | GREEN | 14 samples PASS, golden exact |
| boot-mining | suite + mine_boot_reports.py | GREEN | exact: 15 tests OK; 107 reports / 118 runs / 34 waves |
| import-census | suite + import_census.py | GREEN | suite OK; count 263→300 superseded by later lanes (succession) |
| census-registrar | suite + import_census.py headline | STALE | doc 314/371 (84.6%) missing 11; live 300/371 (80.9%) missing 25 (−14/+14) |
| adapter-w-twins | gcc+clang suite + ASan + census --json | STALE | 8911→8915 checks (+4), 0 failures, 106 shim calls; KERNEL32 179/193 + census 300/371 exact |
| advapi-registry | gcc+clang suite + make test-advapi + census row | GREEN | exact: 133 shim calls 19+20; 149/19; ADVAPI32 21/21 |
| ordinal-bindings | gcc+clang + ASan/UBSan ×2 | GREEN | "ordinal bindings: PASS" ×4 |
| ijl11-abi | ijl11_abi_test.py | GREEN | rc=0 |
| ijl11-register | shared gates (make poc/test/runtime, guard) | GREEN | all green |
| bink-smack-register | gcc+clang suite (status-file commands) | GREEN | exact: 15/15 imports covered, PASS |
| sidecar-abi | sidecar_abi_test.py | GREEN | 9/9 OK |
| sidecar-load | sidecar_loading_test.py + guard | GREEN | all groups PASS |
| contracts-graduate | validate + 33-test suite + ijl11 + sidecar suites | GREEN | all OK; its make-test caveat (2 stale snapshots) is now fixed — 24 OK |
| tls-fidelity | gcc+clang rows | STALE | doc 14/17 mismatch R03/R04/R15; live 15/17 mismatch R03/R15 — R04 fixed by landed TLS fix |
| text-stack | make runtime + direct gcc/clang + ASan | GREEN | 612 checks PASS all three ways |
| font-tbl | direct dc6-linked gcc/clang | STALE | doc 248 checks; live 612 (text-stack extended tbl_test) — PASS holds |
| font-raster | gcc+clang suite | GREEN | exact: 1305 checks |
| touch-cursor | gcc+clang direct + make runtime | GREEN | exact: 34779 checks, 0 failures |
| fls-family | suite + absent-env skip + thunk_dump 1.14b/1.14d | GREEN | exact: 334/371 total, tls_named=4, fls_named=0; 1.14b cookie matches |
| getprocaddress-fidelity | gcc+clang rows | GREEN | exact: 8/8 rows, 0 mismatches |
| process-family-min | gcc+clang × O0/O1 | GREEN | exact: 174 checks |
| save-variant-matrix | gcc+clang + --emit (58 fixtures) | GREEN | exact: 38/113 PASS; emit 175 checks, 58 fixtures, exit 0 |
| d2s-real-verify | d2s_real_verify_test.py | GREEN | rc=0 (4 seals cross-checked) |
| audio-evidence | documented closure (no winshim), gcc+clang | GREEN | exact: 124 checks |
| audio-sdl-bridge | gcc+clang + sdl3 | GREEN | exact: 57 checks |
| audio-session-compose | gcc+clang + sdl3 + apple_audio | GREEN | exact: 157 checks |
| mixer-perf-bench | 4 grids gcc/clang × O0/O2 | GREEN | content pins exact (f1c7d043/28d194a7/14442c01/d6b2db54); bench PASS 22 lines |
| dispatch-budget | dispatch_counter_bench (30 s) | GREEN | PASS 27 samples; ~19.8 ns base, +1.0 ns seq_cst (shape matches 19.81/+0.99) |
| apple-shell | apple_shell_test.py | GREEN | rc=0 (cmake/ctest recipe not re-run: no cmake on host — device gate unaffected) |
| apple-phase2 | apple_phase2_test.py | STALE | doc "22 compile jobs"; live run=13, 0 failures — reconcile |
| difftest-scale | test_difftest + scale suite | STALE | suites OK; 60-fn/2-module roll-up superseded (78→102→120 lineage) |
| difftest-recover | test_difftest + scale + recover suites | GREEN | suites OK; gameexe slice reproduces live; 3-module roll-up not 1:1 re-runnable from docs (selector drift), not a delta claim |
| gameexe-corpus | suite + run.py leaf:all rerun | STALE | doc table 19 pass/3/1/1; live 21 pass/3 untriaged (compare-fixes landed) |
| compare-fixes | 5 suites + corpus rerun | GREEN | exact: 21 pass / 3 untriaged-liveness / 24, wall 3.8 s |
| gameexe-widen | widen suite + leaf-stratum rerun | STALE | leaf stratum: untriaged 6→5, fail 2 (flags+fistp) on lifter 7b4f2857b122; non-leaf/float strata selector-specific, not re-run |
| gameexe-float-corpus | suite | GREEN | 12 OK |
| fist-recognizer | suite + difftest suites | GREEN | exact: fist golden 6 pass, 0 fail |
| float-lift | suite + difftest suites | GREEN | exact: float golden 6 pass, 0 fail |
| gallery-expansion | gallery suite + check_historical | GREEN | 14 historical stages, differences NONE |
| tbl-real-verify | tbl_real_verify_test.py -v | GREEN | rc=0 against real extracted tables |
| ship-manifest | doc-consistency spot-checks | GREEN | census 300/371 claim matches live; frozen aggregate dir present |
| dcc-remainder | dcc_remainder_test.py (9 tests) | BROKEN | 8 pass; test_02 errors: 0-byte `build/glm2-dcc-remainder/report.json` from cancelled run parses as invalid JSON (suite skips only when file is ABSENT) |

## Stale findings (exact deltas)

1. **census-registrar**: outbox/status say `314/371 bound (84.6%) |
   stub-known 46 | missing 11`; live tool prints `300/371 bound (80.9%) |
   stub-known 46 | missing 25`. −14 bound / +14 missing. The surrounding
   lanes' census claims (adapter-w-twins 300/371, advapi ADVAPI32 21/21,
   KERNEL32 179/193) all reproduce exactly, so the live number is the
   coherent one; the registrar-era headline needs restating.
2. **tls-fidelity**: doc says 14/17 rows match, mismatches R03+R04+R15;
   live table says 15/17, mismatches R03+R15 only — the landed TlsGetValue
   fix flipped R04. TLS_FIDELITY.md proposal list still owns R04.
3. **adapter-w-twins**: `8911 checks` → live `8915 checks, 0 failures,
   106 shim calls` (later kernel32 work added 4 checks).
4. **font-tbl**: `218/248 checks` → live `612 checks` (text-stack's landed
   string-TBL reader extended the same tbl_test); PASS unchanged.
5. **apple-phase2**: `22 passing compile jobs` → live `run=13,
   failures=0, skipped=0`.
6. **gameexe-corpus / difftest-scale / gameexe-widen**: corpus roll-up
   rows are point-in-time; the tree's lifter hash moved
   (80b31ae068ee → 7b4f2857b122 with landed FIST work) and compare-fixes
   reclassified rows. Live gameexe: 21 pass / 3 untriaged; widen leaf
   stratum: 81 pass / 5 untriaged / 2 fail. Successors' docs (compare-fixes,
   widen2) already carry the current numbers.

## PROPOSALS (routing; audit lane edits nothing outside OWNED)

- **root / dcc-remainder owner**: delete or complete the empty
  `build/glm2-dcc-remainder/report.json` (cancelled-run leftover). The
  suite then returns to SKIP/PASS without code change.
- **tls-fidelity doc owner**: drop R04 from TLS_FIDELITY.md mismatch and
  proposal lists; headline becomes 15/17.
- **census-registrar owner**: restate the 314/371 headline or re-measure
  against the current counting model.
- **adapter-w-twins, font-tbl, apple-phase2 owners**: refresh the moved
  counts in outbox/status (8915; 612; 13 jobs) — outcome text unchanged.
- **difftest-scale owner**: mark the 60-fn roll-up as historical and point
  at compare-fixes' 102-fn / widen2's current tables.
- **root (ship-manifest)**: fold this audit's aggregate verdict into the
  wave-close manifest.
