# status — glm2-canonical-refresh (wave 44, bench #50)

Lane: data-only canonical refresh — succession to glm2-canonical-corpus-
report (terminal). Folds every family/stratum landed since the
predecessor into the canonical table: d2common-w1 (280), d2common-w2
(977), d2win-w1 (70), d2client-w1 (64), plus verification that the 11
round-5/6 VERIFIED-DEADFLAG rows and the deadflag-verify-all conversions
were already correctly carried. scale.py invoked read-only (shas
byte-unchanged across all runs); no shared file touched. LANDED.

1. **Canonical denominator: 958 → 2349 unique rows over 17 → 21
   families** = 2257 VERIFIED-IDENTICAL + 22 VERIFIED-DEADFLAG + 51
   UNTRIAGED-LIVENESS + 16 RECORD-ARTIFACT + 2 classified DIVERGED + 1
   INCONCLUSIVE + 0 UNSUPPORTED. Table:
   `docs/fleet/CANONICAL_CORPUS_REPORT.md`. The d2win lane's PROPOSALS 4
   succession is executed: FAMILIES +4 rows, totals updated, suite
   re-proves reconciliation.
2. **Reconciliation green (predecessor's guard kept)**: family rows sum
   == 2349 == the deduped (module, entry) union; landed reports sum to
   2372 with still exactly TWO overlaps (widen1∩float 22,
   storm∩stormcrypto 1). NEW suite test: the four module families
   contribute ZERO overlaps — disjoint by construction (different PEs),
   verified against entry ints.
3. **Second classified divergence pinned**: d2common-w1 ord 10621
   `0x6fd75d10` (stale flag-record emit class, `shl`-record
   neighborhood 0x6fd75d35) joins storm-widen1 ord 492 `0x6ffcd5a0`;
   `test_single_classified_divergence` → `test_two_classified_divergences`.
   Everything else in the new families is pass/UL/RA — d2common-w2's
   float stratum is exact under fp80.
4. **Drift named and resolved (new section in the doc)**:
   (a) wave-roster "D2Client 62 rows / 96.9%" counted PASSES — the
   landed d2l1-run3 report.json has 64 rows (62 V + 2 UL); canonical
   carries 64. (b) Refresh-era intermediate denominators — d2common-w2's
   "2215/19 families", d2win's "958 → 1238 → 1308", d2client's
   "958 → 1302" — each predates another landing; all chains meet at
   2349 (permanent suite test). (c) DEADFLAG_VERIFY_ALL.md prose "13 new
   conversions + 11 re-asserted = 22" contradicts its own table (11
   conversions + 11 re-assertions; 13 = that lane's probe witnessed PD
   seeds) — canonical carries the table's 22, verified against the
   frozen `-ver-1`/`-ver-2` reports; doc fix = PROPOSALS 1.
5. **Verdict-set currency verified**: deadflag `-ver-1` == `-ver-2` for
   all six corpora (the 22 VD fold-in was already current); all three
   runs of each new family report identical verdict distributions; run3
   (newest) is the cited rerun per family.
6. **Rerun stable ×2**: three consecutive full suite runs produce
   byte-identical artifacts (`canonical_table.md`,
   `canonical_report.json`, `scale_report_all_families.md`,
   sha256-checked across runs). Tool state: scale `3096995e…`, run
   `20180a04…`, compare `bc4146d6…`, pcodelift `fc227259…` — unchanged
   from the predecessor's freeze, re-pinned.

Gates: `python3 tests/glm_wave2/canonical_corpus_report_test.py` — 19
tests OK (15 → 19: +disjointness, +intermediate-proposals, +roster-count
resolution, +deadflag-conversions, divergence test widened); `make poc
test runtime` exit 0; `python3 tools/repo_guard.py tree` clean.
SKIP-not-fail if build/ evidence is pruned (provenance in family docs).
