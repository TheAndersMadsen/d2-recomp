# status — glm2-canonical-refresh-2 (wave 44, delegated)

Lane: data-only canonical refresh — succession to glm2-canonical-refresh
(terminal; itself succession to glm2-canonical-corpus-report). Folds
every family landed since the 21-family refresh into the canonical
table: d2win-widen2 (174 rows, 17 of them w1 re-verifications → 157
unique), d2cmp-w1 (67), d2gdi-w1 (42), d2net-w1 (63). animdata-w1 (+22),
d2client-w1 (+64) and the gameexe-verified-sweep VD/UL/RA shifts were
verified already-current in the predecessor's 2349 table (their frozen
reports are the cited FAMILIES rows; evidence-checked, nothing to fold).
scale.py invoked read-only (shas byte-unchanged across every run); no
shared file touched. LANDED.

1. **Canonical denominator: 2349 → 2678 unique rows over 21 → 25
   families / 7 → 10 PEs** = 2565 VERIFIED-IDENTICAL + 47
   VERIFIED-DEADFLAG + 36 UNTRIAGED-LIVENESS + 27 RECORD-ARTIFACT + 2
   classified DIVERGED + 1 INCONCLUSIVE + 0 UNSUPPORTED. Table:
   `docs/fleet/CANONICAL_CORPUS_REPORT.md`. The +329 = 157 + 67 + 42 +
   63 (d2win-widen2 unique, d2cmp-w1, d2gdi-w1, d2net-w1).
2. **Reconciliation green (the predecessor's guard kept)**: family rows
   sum == 2678 == the deduped (module, entry) union; landed reports sum
   to 2718 with exactly THREE overlap groups (widen1∩float 22,
   storm∩stormcrypto 1, NEW d2win-w1∩d2win-widen2 17 — all 17 re-verify
   w1 with verdicts agreeing row-for-row, w1 keeps ownership as first
   verifier). The three new module PEs (D2CMP/D2Gdi/D2Net) are
   suite-asserted ZERO-overlap, extending the disjointness test.
3. **Roster cross-check reconciled, not double-counted**: the d2cmp
   lane's published delta 2349→2416 (+67) and d2win-widen2's 2349→2506
   (+157 NEW) are pinned as DRIFT constants with supersession chains
   2678 = 2416+42+63+157 = 2506+67+42+63 (permanent suite test
   `test_refresh2_family_delta_proposals`, including a per-row
   verdict-agreement check over the 17 shared w1/w2 entries). No
   double counting: widen2's 174 landed rows appear as 157 unique.
4. **Verdict shape unchanged in the new families**: zero DIVERGED / zero
   INCONCLUSIVE across all four (suite-asserted against the frozen
   reports; each family doc's result table agrees). UL 20 → 36 (+6 d2cmp,
   +3 d2gdi, +3 d2net, +4 widen2), RA 22 → 27 (+4 d2cmp named producers,
   +1 widen2 — which reproduces the SAME producer w1 named), VD 47
   unchanged.
5. **Rerun stable ×3**: consecutive full suite runs produce
   byte-identical artifacts (canonical_table.md `008d82a3…`,
   canonical_report.json `971c1121…`, scale_report_all_families.md
   `85580bed…`; sha256-compared pairwise across runs). Tool state
   re-pinned post-run: scale `3096995e…`, run `20180a04…`, compare
   `bc4146d6…`, pcodelift `fc227259…` — unchanged from the frozen
   wave-44 state (the deadflag-comparator landing left all four
   byte-identical to the predecessor's pins).

Gates: `python3 tests/glm_wave2/canonical_corpus_report_test.py` — 21
tests OK (19 → 21: +refresh2-delta-proposals, overlaps test widened to
the three documented groups; doc-freshness guard updated and passing);
`make poc test runtime` exit 0; `python3 tools/repo_guard.py tree`
clean. SKIP-not-fail if build/ evidence is pruned (provenance in family
docs). Honesty note: the d2net lane's tracked files were untracked-in-
git at fold time; root gate-committed them mid-lane (139a337, "d2net-
difftest landed: ELEVENTH family - 63 rows"), so all four folded
families are now committed landings.
