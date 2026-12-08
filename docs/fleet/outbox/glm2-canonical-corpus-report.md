# outbox — glm2-canonical-corpus-report (wave 44, bench #39)

FILES:
- tests/glm_wave2/canonical_corpus_report_test.py (owned, new; 15 tests,
  stdlib-only, deterministic, SKIP-not-fail if build/ evidence pruned.
  The suite IS the generator: it runs scale.py report (read-only
  subprocess) over all 18 frozen family reports, partitions the union by
  first-verifier ownership, writes the canonical artifacts, and asserts
  the reconciliation: combined total == column-wise sum of the family
  tables == deduped union; overlaps pinned (22 + 1) with row-for-row
  verdict agreement; drift arithmetic (749/784/670/863/626/959/958)
  permanent tests; doc-table-freshness check so CANONICAL_CORPUS_REPORT.md
  cannot silently go stale; rerun byte-identical x2; tool sha256 prefixes
  pinned)
- docs/fleet/CANONICAL_CORPUS_REPORT.md (owned, new; exactly 70 lines;
  the canonical table — one row per family + one combined total — lives
  here, with the drift-retirement section)
- docs/fleet/status/glm2-canonical-corpus-report.md (owned, new)
- this outbox
- untracked scratch under build/glm2-canonical-corpus-report/:
  canonical_table.md, canonical_report.json (machine-readable: per-family
  raw/unique, overlaps, combined, drift, tool sha256s, generation date),
  scale_report_all_families.md (the raw scale.py report output over all
  families — per-module table + full per-function listing)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py all
  read-only this lane (sha256s at lane end == the frozen wave-44 state
  every family rerun ran under: scale `3096995e…`, run `20180a04…`,
  compare `bc4146d6…`, pcodelift `fc227259df26c768`)

VERIFY:
- python3 tests/glm_wave2/canonical_corpus_report_test.py
  -> Ran 15 tests in 0.170s — OK
- rerun stability across separate invocations (sha256 of all three
  artifacts checked between two full runs):
  build/glm2-canonical-corpus-report/canonical_report.json: OK
  build/glm2-canonical-corpus-report/canonical_table.md: OK
  build/glm2-canonical-corpus-report/scale_report_all_families.md: OK
- the read-only aggregation over the full family set (18 specs, invoked
  by the suite) -> per-module total row:
  | **total** | **912** | **22** | **34** | **11** | **1** | **1** | **981** |
  (raw landed rows; canonical layer dedupes 981 − 22 − 1 = 958)
- make poc test runtime -> exit 0 (33/33 runtime PASS lines; full log
  build-free, tail: "PASS runtime/winshim")
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

CANONICAL NUMBERS (docs/fleet/CANONICAL_CORPUS_REPORT.md is the single
citable denominator): 958 unique rows over 17 families = VERIFIED 892 +
VERIFIED-DEADFLAG 22 + UNTRIAGED 31 + RECORD-ARTIFACT 11 + DIVERGED 1
(classified: storm-widen1 ord 492 `0x6ffcd5a0`, flag-record emit defect,
stream-identical) + INCONCLUSIVE 1 (d2game-widen2 `0x6fc680b0`, HL-003)
+ UNSUPPORTED 0. Family rows use each family's NEWEST full rerun
(flag-policy for gameexe corpus + widen1-3; deadflag-verify-all verified
reruns for widen5/6 + storm-widen1/2 + d2game-w1/widen2 = the 22 VD;
fist-recognizer for float). Drift retired: storm-track 749 vs
d2game-track 784 both rolled up the same 670-row shared base (union
through widen3 = 863); ROUND6's 626 double-counted the 22 widen1∩float
overlaps (admitted there); DEADFLAG 959 = 863 + widen6 predates
animdata-w1 and keeps both overlaps; canonical 958 = 981 raw − 22 − 1.

STATUS: done. Evidence bar met: canonical table with per-family + total;
the two disagreeing roll-ups named (storm-track vs d2game-track) with
the why (shared 670-row base rolled up twice) plus the two secondary
double-counts (ROUND6's admitted 22; storm/crypto's documented row);
reconciliation assertion passing in the suite (not prose); rerun stable
x2 byte-identical; honest scoping — d2common-difftest (bench #38) has
run reports (d2c1-run1: 280 rows, 273 pass) but NO landed doc/status at
lane start, so it is NOT in the canonical table (adding a mid-flight
family would re-open the exact drift this lane closes); in-flight lanes
(difftest-round5/6-era diagnostics, probes, dsetup-40abd0 single-row
recoveries) are correctly outside: canonical = full-corpus family reruns
only.

PROPOSALS:
1. docs/reversing/DIFFTEST_SCALE.md (I do not own it — the brief's
   allowed pointer target `docs/fleet/DIFFTEST_SCALE.md` does not exist;
   the recover lane holds edit rights): add one line under the Result
   table — "Canonical all-family denominator (17 families, refreshed
   verdict sets): docs/fleet/CANONICAL_CORPUS_REPORT.md — cite 958, not
   this page's 78." Exact text ready on request.
2. Succession rule for future corpus lanes: land the family, then add
   one (label, report-path) row to FAMILIES in
   canonical_corpus_report_test.py and update the two total constants —
   the suite then re-proves the reconciliation and refreshes the doc
   table (doc-freshness test fails until both are updated, so the
   denominator cannot drift again).
3. When d2common-difftest lands (bench #38): its 280 rows join as the
   18th family (unique — different PE, disjoint by construction); the
   DEADFLAG_VERIFY_ALL 31 remaining UL rows (dsetup __chkstk, gameexe
   corpus/float, widen1-4) are the next cheap canonical upgrade via the
   same one-command verified-policy recipe.

NEXT: deadflag-verify-all's documented NEXT — sweep the remaining 31
untriaged gameexe-side rows under the opt-in verified policy; the
canonical table then moves ~31 UL -> VD with one suite-constant update.
