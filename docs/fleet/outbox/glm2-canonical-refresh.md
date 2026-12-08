# outbox — glm2-canonical-refresh (wave 44, bench #50)

FILES:
- tests/glm_wave2/canonical_corpus_report_test.py (owned, succession
  edit; 15 → 19 tests, still stdlib-only, deterministic, SKIP-not-fail.
  FAMILIES +4 in landing order: d2common-w1 `d2c1-run3`, d2common-w2
  `d2w2-run3`, d2win-w1 `d2u1-run3`, d2client-w1 `d2l1-run3` (newest
  full rerun each; all runs verdict-identical). CANONICAL_TOTALS
  958 → 2349, DRIFT +9 pins (raw 2372, canonical 2349, intermediates
  2215/1308/1302, roster-62 vs rows-64, deadflag 13-prose vs 11-table).
  New tests: module-family disjointness (zero overlaps), intermediate-
  proposal supersession chains, roster-count resolution,
  deadflag-conversions 11+11; `test_single_classified_divergence` →
  `test_two_classified_divergences` (+ d2common ord 10621
  `0x6fd75d10`). Predecessor's reconciliation guard kept and passing.
- docs/fleet/CANONICAL_CORPUS_REPORT.md (owned, rewritten; the 21-family
  table + total, glossary extended with the four module families, drift
  section extended: refresh-era intermediates, roster 62-vs-64,
  DEADFLAG 13-vs-11)
- docs/fleet/status/glm2-canonical-refresh.md (owned, new)
- this outbox
- regenerated untracked artifacts under build/glm2-canonical-corpus-
  report/: canonical_table.md, canonical_report.json (per-family
  raw/unique, 23 overlaps, combined 2349, drift dict, tool sha256s),
  scale_report_all_families.md (raw scale.py report over all 25 family
  report specs — total row 2372 raw)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py
  byte-unchanged after every invocation (sha256s re-checked at lane
  end == the frozen wave-44 state: scale `3096995e…`, run `20180a04…`,
  compare `bc4146d6…`, pcodelift `fc227259…`) — read-only proven.

VERIFY:
- python3 tests/glm_wave2/canonical_corpus_report_test.py
  -> Ran 19 tests in 0.276s — OK   (also 0.278s / 0.276s on the
  stability runs; OK every time)
- rerun stability across three separate invocations (sha256 of all
  three artifacts compared pairwise between runs):
  canonical_report.json / canonical_table.md /
  scale_report_all_families.md — RERUN STABLE x2: byte-identical
- scale.py invoked read-only (by the suite over all 25 specs) —
  post-run sha256 of all four difftest tools identical to pre-run
- make poc test runtime -> exit 0 (56 PASS/ok lines; tail:
  "PASS runtime/winshim")
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

CANONICAL NUMBERS (docs/fleet/CANONICAL_CORPUS_REPORT.md is the single
citable denominator): 2349 unique rows over 21 families / 7 PEs =
VERIFIED-IDENTICAL 2257 + VERIFIED-DEADFLAG 22 + UNTRIAGED-LIVENESS 51
+ RECORD-ARTIFACT 16 + DIVERGED 2 (both classified: storm-widen1 ord
492 `0x6ffcd5a0` flag-record emit defect; d2common-w1 ord 10621
`0x6fd75d10` same stale-record class) + INCONCLUSIVE 1 (d2game-widen2
`0x6fc680b0`, HL-003) + UNSUPPORTED-OPS 0. Landed raw 2372 = union 2349
+ the two documented overlaps (22 + 1). The four new families are
disjoint from everything (suite-asserted zero overlaps).

DRIFT NOTE (which roll-ups disagreed, resolved numbers):
- roster header "D2Client 62 rows / 96.9%" vs landed report.json 64
  rows → 64 was right (62 pass + 2 UL; 62/64 = 96.9% — the header
  counted passes). Canonical carries 64.
- d2common-widen2 PROPOSALS 1 "union to 2215 / 19 families" (predates
  d2win/d2client), d2win PROPOSALS 4 "958 → 1238 → 1308" (predates
  w2/d2client), d2client PROPOSALS 1 "958 → 1302" (omits w2 977) — all
  correct for their moment, all superseded; chains reconcile at
  2349 = 2215+70+64 = 1308+977+64 = 1302+977+70 (permanent test).
- DEADFLAG_VERIFY_ALL.md prose "13 new conversions + 11 re-asserted =
  22" vs its own per-row table (11 conversions; 13 = the probe's
  witnessed PD seeds) → 11 + 11 = 22 carried; the frozen -ver-1/-ver-2
  reports agree row-for-row.
- Historical drift (749/784/626/959/958) stays retired and pinned.

STATUS: done. Evidence bar met: canonical table with per-family +
total; reconciliation green (sum of families == 2349 == deduped union,
no double counting — guard kept from the predecessor); drift note names
every disagreeing roll-up with the resolved numbers; rerun stable ×2
byte-identical (×3 runs total); scale.py invoked read-only (shas
unchanged). animdata-w1 (+22) and the 11 round-5/6 VERIFIED-DEADFLAG
rows + deadflag conversions were verified already-current in the
predecessor's table (evidence-checked against the frozen reports), so
the real delta was the four module families — the suite now proves both
facts permanently.

PROPOSALS:
1. docs/fleet/DEADFLAG_VERIFY_ALL.md (not mine): prose line "13 new
   conversions + 11 re-asserted = 22 VERIFIED-DEADFLAG rows" should
   read "11 new conversions + 11 re-asserted = 22" per its own table
   (13 = the storm-widen2 probe's witnessed PD seeds). Evidence-only
   fix; the canonical table already carries the correct 22.
2. docs/reversing/DIFFTEST_SCALE.md (recover lane's edit rights):
   refresh the canonical pointer line — "cite 2349 (21 families), not
   this page's 78" replacing the predecessor's proposed 958 line if it
   was not yet applied.
3. Succession rule unchanged (predecessor PROPOSALS 2): land the
   family, add one FAMILIES row, update CANONICAL_TOTALS — the
   doc-freshness test fails until the doc matches. d2win-widen2 (178),
   d2common-w3, d2cmp-difftest (NINTH family) each get one-row
   successions; none touch anything else.
4. Wave roster (root): the bench #50 line's "+62" for d2client-w1 is
   the pass count; landed rows are 64 (this lane's table is
   authoritative).

NEXT: d2cmp-difftest (bench, delegated — ninth family, D2CMP.dll) is
the next one-row FAMILIES succession; after it lands, consider the
31 remaining gameexe UL rows' verified-policy sweep (deadflag-verify-all
NEXT) as the cheap canonical upgrade: ~31 UL → VD, one constant update.
