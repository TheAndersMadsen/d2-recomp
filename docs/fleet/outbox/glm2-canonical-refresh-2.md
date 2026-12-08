# outbox — glm2-canonical-refresh-2 (wave 44, delegated)

FILES:
- tests/glm_wave2/canonical_corpus_report_test.py (owned, succession
  edit; 19 → 21 tests, still stdlib-only, deterministic, SKIP-not-fail.
  FAMILIES +4 in landing order: d2cmp-w1 `d2m1-run3`, d2gdi-w1
  `d2g1-run3`, d2net-w1 `d2n1-run3`, d2win-widen2 `d2w2-run3` (newest
  full rerun each; widen2's `d2w2-verify-r2` runs are verdict-identical
  to run3 — checked in-lane). CANONICAL_TOTALS 2349 → 2678, DRIFT +5
  pins (d2win_w1_widen2_overlap 17, d2cmp_proposal_2416,
  widen2_proposal_2506, raw_landed_2718, canonical_2678). New test
  `test_refresh2_family_delta_proposals` (family-delta supersession
  chains + the 17 w1/w2 shared rows' per-row verdict agreement);
  `test_overlaps_exactly_the_two_documented` → `..._three_documented`;
  disjointness test extended to d2cmp/d2gdi/d2net (widen2 excluded — it
  owns the documented same-PE overlap); two-classified-divergences test
  extended (new families pin zero fail/flags/inconclusive); row-count,
  sweep-succession and roll-up-reconciliation tests updated to the new
  denominators. Predecessor's reconciliation guard kept and passing.)
- docs/fleet/CANONICAL_CORPUS_REPORT.md (owned, rewritten; the 25-family
  table + total 2678, glossary + PE count 7 → 10, reconciliation prose
  names the third overlap group, drift section + refresh-2-era deltas
  2416/2506 with the pre-sweep-split caveat)
- docs/fleet/status/glm2-canonical-refresh-2.md (owned, new)
- this outbox
- regenerated untracked artifacts under build/glm2-canonical-corpus-
  report/: canonical_table.md, canonical_report.json (per-family
  raw/unique, 40 overlaps, combined 2678, drift dict, tool sha256s),
  scale_report_all_families.md (raw scale.py report over all 25 family
  report specs — total row 2718 raw)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py
  byte-unchanged after every invocation (post-run sha256s == the frozen
  wave-44 state: scale `3096995e…`, run `20180a04…`, compare
  `bc4146d6…`, pcodelift `fc227259…`) — read-only proven.

VERIFY:
- python3 tests/glm_wave2/canonical_corpus_report_test.py
  -> Ran 21 tests in 0.170s — OK   (also 0.161s / 0.169s on the
  stability runs; OK every time)
- rerun stability across three separate invocations (sha256 of all
  three artifacts compared pairwise between runs):
  canonical_table.md `008d82a3…` / canonical_report.json `971c1121…` /
  scale_report_all_families.md `85580bed…` — X2 BYTE-IDENTICAL (x3 runs)
- make poc test runtime -> exit 0 (tail: "PASS runtime/winshim")
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

CANONICAL NUMBERS (docs/fleet/CANONICAL_CORPUS_REPORT.md is the single
citable denominator): **2678 unique rows over 25 families / 10 PEs** =
VERIFIED-IDENTICAL 2565 + VERIFIED-DEADFLAG 47 + UNTRIAGED-LIVENESS 36
+ RECORD-ARTIFACT 27 + DIVERGED 2 (both classified, unchanged:
storm-widen1 ord 492 `0x6ffcd5a0`; d2common-w1 ord 10621 `0x6fd75d10`)
+ INCONCLUSIVE 1 (`0x6fc680b0`, HL-003) + UNSUPPORTED-OPS 0. Landed raw
2718 = union 2678 + the three documented overlaps (22 + 1 + 17).

CROSS-CHECK (mission item): the predecessor pinned 2349; the d2cmp
lane's family delta 2349→2416 (+67) and d2win-widen2's 2349→2506 (+157
NEW of 174 rows) reconcile WITHOUT double counting — 2678 = 2349 + 67 +
42 + 63 + 157, where widen2's 174 landed rows carry 17 w1
re-verifications owned by w1 (first-verifier rule, all 17 verdicts
agree row-for-row — suite-asserted). The family deltas are pinned as
DRIFT constants with supersession chains; the suite fails if any future
edit breaks the arithmetic.

ALREADY-CURRENT VERIFICATION (mission items animdata-w1 +22,
d2client-w1 +64, gameexe-verified-sweep VD/UL/RA shifts): all three
were folded by the predecessor (bench #50 FAMILIES + bench #56
constants) — verified against the frozen reports this run (ad-run1 22
rows, d2l1-run3 64 rows = 62 V + 2 UL, VD 47 = 22 + 25 sweep
conversions, RA 22 = 16 + 6 refolds). Nothing to fold; the real delta
was the four families above.

STATUS: done. Evidence bar met: canonical table with per-family +
total; reconciliation green (sum of families == 2678 == deduped union,
no double counting — predecessor's guard kept); roster cross-check
reconciled via pinned delta chains; rerun stable ×2 byte-identical (×3
runs total); scale.py invoked read-only (shas unchanged post-run);
`make poc test runtime` exit 0; repo_guard clean. Honesty notes:
(a) d2net-w1 folded from on-disk evidence while its files were still
git-untracked — root gate-committed the lane mid-fold (139a337), so all
four folded families are committed landings;
(b) the family docs' own PE ordinals disagree with each other (d2cmp
"8th PE", d2gdi and d2net both "9th") — the canonical table's count
(10 PEs) is the reconciled claim.

PROPOSALS:
1. docs/fleet/D2NET_MODULE_DIFFTEST.md + docs/fleet/D2GDI_MODULE_DIFFTEST.md
   (not mine): both claim "the corpus's 9th PE"; with d2cmp as 8th, they
   are the 9th and 10th in landing order (d2gdi's doc also says 9th
   before d2net landed). Evidence-only wording fix for their owners;
   the canonical table carries the authoritative count (10 PEs).
2. docs/fleet/D2CMP_MODULE_DIFFTEST.md + D2WIN_WIDEN2.md (not mine):
   their delta tables cite the pre-gameexe-sweep 21-family split
   (VD 22 / UL 51 / RA 16) of the same 2349 rows. Row totals are the
   reconcilable part and are pinned in the canonical suite; a successor
   touching those docs may add "split predates the verified sweep
   (1a2b3ed); current split in CANONICAL_CORPUS_REPORT.md".
3. docs/reversing/DIFFTEST_SCALE.md (recover lane's edit rights): if
   the predecessor's PROPOSALS 2 pointer line ("cite 2349") was
   applied, update to "cite 2678 (25 families / 10 PEs)". Same for any
   other doc citing 2349 as the denominator (WAVE44 roster lines are
   historical snapshots — leave them).
4. Succession rule unchanged (predecessor PROPOSALS 3): land the
   family, add one FAMILIES row, update CANONICAL_TOTALS — the
   doc-freshness test fails until the doc matches. fog-difftest r2's
   doc is already on disk mid-landing (FOG_MODULE_DIFFTEST.md: 96 new
   rows) — it is the immediate next succession (an ELEVENTH PE);
   d2common-w3 and d2client-widen2 follow. None touch anything else.

NEXT: fog-difftest r2 and d2common-w3 are the live lanes most likely to
land next — each is a one-row FAMILIES succession under the proven
recipe (this lane's edit took ~4 bounded steps). If the wave closes
first, this table is the wave-44 exit denominator: 2678 / 25 / 10.
