# ULFOLD_W83 — the UL-fold campaign record (w83-ulfold, root-driven)

## CAMPAIGN COMPLETE (refresh-71, 2026-10-13, commit 5e8c326a)

**The canonical corpus's UNTRIAGED-LIVENESS column is ZERO.** Final
state: 7,827 rows = 7,492 VERIFIED + 248 VERIFIED-DEADFLAG + 75
RECORD-ARTIFACT + 8 ORACLE-REPLEAK + 4 INCONCLUSIVE — ZERO DIVERGED,
ZERO UNSUPPORTED, ZERO untriaged. Campaign record: **UL 217 -> 0**
across refreshes 42–71 (2026-10-12 → 2026-10-13), every fold x2-verified
via the promoted wrapper tools/recomp/difftest/wrappers/verify_deadflag.py,
the invariant ZERO pass->X held throughout. The folds after refresh-51
(52–71) are recorded in CANONICAL_CORPUS_REPORT.md's refresh chain.

Post-campaign classification of every non-pass row (333 total):
- 248 VERIFIED-DEADFLAG — elided dead-flag writes witnessed live-state
  equal under the verified comparator policy.
- 75 RECORD-ARTIFACT — lifted flag records UNSAT for their own operand
  images (named per-row producers; the FLAG_POLICY class).
- 8 ORACLE-REPLEAK — the EMU-REP-FLAG-LEAK oracle-side artifact class.
- 4 INCONCLUSIVE — the HL-003 no-evidence oracle class.
Every row is verified, explained, or named-classified. What remains is
integration work (the runtime/gameplay milestones), not corpus triage.


The delegation (w83-ulfold-r1) stalled (70 min zero-output); root ran
the folds directly. Campaign status after refresh-51:

| refresh | family | UL rows | result |
|---|---|---|---|
| 43 | d2client-widen6 | 28 | 27 VD + 1 RA (0x6fb84940) |
| 44 | d2cmp-widen2 | 19 | 14 VD + 5 RA (0x6fe210fb stayed §11 UL — budget-edge placement) |
| 45 | d2common-w2 | 11 | 9 VD + 2 RA |
| 46 | d2client-widen2 | 5 | 5 VD |
| 47 | fog-widen2 | 3 | 3 VD |
| 48 | d2gfx-widen2 | 1 | 1 RA (0x6faa68ac — a historical "true defect core" row explains) |
| 49 | d2cmp-widen2 0x6fe210fb | 1 | RA via the M1/M2 memory-form cmp policy (run.py 2adbbe26) |
| 50 | d2vidtst-widen2 | 1 | 1 VD (60000-window upgrade) |
| 51 | d2cmp-w1 (9), d2gdi-w1 (3), d2net-w1 (3) | 15 | 10 VD + 5 RA |

Corpus after refresh-51: **7,492 V + 139 VD + 133 UL + 51 RA + 8
ORACLE-REPLEAK + 4 INCON, ZERO DIVERGED** across 7,827 rows.

## Recipe (for the remaining UL 133)

1. Read the family's FAMILIES entry in
   tests/glm_wave2/canonical_corpus_report_test.py (the cited report
   path); extract the UL rows (verdict == 'untriaged-liveness').
2. Locate the family's pcode/pe/meta (usually
   build/<fam>-difftest/<fam>/<fam>_pcode.jsonl + _meta.json +
   sandbox/<PE>).
3. Run the promoted wrapper
   tools/recomp/difftest/wrappers/verify_deadflag.py x2
   (--funcs <UL rows> --seeds 8 --prefix 20001), nice -n 10.
4. Classify: VD / RA / FAIL→40001 probe (budget-edge placement stays
   §11 UL with the probe documented). ZERO pass->X is the invariant.
5. Merge successor-wins into the cited report + merge_note; update
   CANONICAL_TOTALS, the deadflag ledger (+VD with the per-family
   pin), the keeps-list exits, the doc rows + total, a Refresh
   paragraph. Gates: canonical corpus test (38 OK), the family's own
   test, repo_guard.

## Remaining UL 133 clusters (approx, per the keeps-list + families)

UPDATE 2026-10-13 (refresh-59): d2lang-widen1 folded (8 UL: 7 VD + 1 RA,
w83-ulfold/d2lang-widen1-r1/r2, x2) — the table above stops at
refresh-51; the later folds (53..58) are recorded in
CANONICAL_CORPUS_REPORT.md. Corpus now 204 VD / 59 UL / 60 RA,
ZERO DIVERGED. Remaining UL clusters: d2glide-widen2 (7),
d2common-w1 (6), d2direct3d-widen2 (6), and the small remainders.

d2launch-w1 (4), d2sound-widen2 (6), d2direct3d-w1 (5), d2mcpclient-w1
(3), d2multi-w1 (2), fog-w3 (1), d2client-w1/d2win-w1/d2cmp-w1(exited)/
d2gdi-w1(exited)/d2net-w1(exited) remainders, d2win-widen2, d2gfx-w1,
d2glide-w1, d2ddraw-w1, bnclient-w1 — plus the older w1 families not in
the keeps-list.
