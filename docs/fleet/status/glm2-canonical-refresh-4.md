# status — glm2-canonical-refresh-4 (wave 44, native) — completing instance

Lane: data-only canonical refresh — the completing instance of
glm2-canonical-refresh-4. The lane's first instance (launched per
roster 928d0bd) folded the ELEVEN post-refresh-3 families into the
38-family canonical (3610 rows, committed e87246d/4e9840b-era) and
died mid-finalization after landing a partial in-tree test edit at
13:45:53 (no doc, no status/outbox, no regenerated artifacts — the
fleet's died-mid-finalization class). This instance adopted that
verified-correct partial edit as its baseline (every number in it was
re-derived first-hand from the frozen reports before adoption) and
completed the lane: the TWO families whose docs materialized after
the eleven-family fold are now folded. Succession to the
glm2-canonical-refresh-3 line (terminal). Mission-list families
verified already-current, not re-folded: gameexe-verified-sweep and
deadflag-verify-all shifts (cited ver-1 generations are the table's
rows), d2cmp-difftest r2 (= `d2cmp-w1`, folded at refresh-2),
d2client-widen2 (refresh-3), fog/widen2, d2sound/widen2, d2gfx,
d2ddraw, d2glide, bnclient (the eleven). Deliberately NOT folded (no
landed docs): d2cmp-widen2 (`d2m2-run1` + triage, lane in flight),
d2gdi-widen2 (no build output at all); d2common-w3's build evidence
was pruned before any doc landed — nothing on disk to fold. d2multi
IS now landed (D2MULTI_MODULE_DIFFTEST.md + status + outbox + runs
1-4) and folds. scale.py invoked read-only (tool sha256s
byte-unchanged across every run, pinned by `test_tool_shas_recorded`);
no shared file touched. LANDED.

1. **Canonical denominator: 3610 → 3760 unique rows over 38 → 40
   families / 20 → 21 PEs** = 3564 VERIFIED-IDENTICAL + 48
   VERIFIED-DEADFLAG + 93 UNTRIAGED-LIVENESS + 38 RECORD-ARTIFACT +
   11 classified DIVERGED + 2 INCONCLUSIVE + 4 UNSUPPORTED-OPS.
   Table: `docs/fleet/CANONICAL_CORPUS_REPORT.md`. The +150 =
   d2multi-w1 41 (`d2mu1-run3`; runs 1-4 verdict-identical, asserted
   first-hand — D2Multi.dll, the 21st PE, ordinal base 1 with ONE
   named export, the COM `QueryInterface` 2-insn leaf) + fog-w3 109
   (`fog3-run3`; runs 1-3 verdict-identical, asserted first-hand —
   the Fog family CLOSED at 96+54+109 = 259, 206/211 unique code
   ordinal VAs, the 5-VA residue named: 4 census-thunk aliases by
   design + re-created ord 10207 gate-skipped on its 2
   unresolved-BRANCHIND records).
2. **Reconciliation green (the predecessor's guard kept)**: family
   rows sum == 3760 == the deduped (module, entry) union; landed
   reports sum to 3800 with exactly THREE overlap groups (widen1∩float
   22, storm∩stormcrypto 1, d2win-w1∩widen2 17 — unchanged). Both new
   families suite-asserted ZERO-overlap: fog-w3 same-PE as fog-w1 +
   fog-widen2 and disjoint by selection (per-row check: none of its
   109 entries appears in either), d2multi-w1 a PE the corpus never
   touched (0x6fa0… band, disjoint by address space; its own
   ∩d2launch check is also zero — same preferred base, different
   bytes).
3. **Family-delta cross-check reconciled, not double-counted**: the
   two new lanes' published deltas each cite a same-day snapshot —
   d2multi 3226→3267 (base 2838 + its seven w1 families' 388; omits
   384 landed rows + fog-w3), fog-w3 3651→3760 (its combined-before
   is exactly canonical-3610 + d2multi's 41, so its combined-after IS
   this canonical). All subsume into 3760 with no double counting
   (permanent suite test `test_refresh4_succession_fold`). One
   doc-vs-report split pinned honestly (the established d2lang/
   d2launch convention class): FOG_W3's delta-table VD/UL/D columns
   (47/95/10) classify d2lang's witness row and d2launch's placement
   row as UNTRIAGED; the canonical carries the raw report verdicts
   (48/93/11). Row totals and V/RA/INC/UO agree exactly.
4. **Verdict shape moves (all named in family docs)**: DIVERGED stays
   ELEVEN (both new families zero fail/flags — d2multi's two non-pass
   rows are `_memset 0x6fa16310`-class UL (static-CRT budget-edge, now
   nine modules wide) + `FUN_6fa12ce0` (seed-0 UNSAT-cmp record, row
   UL); fog-w3's are RA `0x6ff61b40` (float4 FLAG_POLICY and-record;
   seeds 1-3 byte-identical incl. ALL 71 float ops) + UL `0x6ff6fc80`).
   VD stays 48. UNSUPPORTED stays 4. UNTRIAGED 90 → 93; RECORD-ARTIFACT
   37 → 38.
5. **Gates:** suite 24/24 OK (23 + the new succession test;
   stdlib-only, deterministic, SKIP-not-fail); rerun byte-identical x2
   (sha256 of all three artifacts equal across two invocations:
   canonical_table.md `546af170…`, canonical_report.json `5047957c…`,
   scale_report_all_families.md `1bd12a85…`);
   `make poc test runtime` exit 0; `python3 tools/repo_guard.py tree`
   clean. Shared tools byte-unchanged (scale `3096995e…`, run
   `20180a04…`, compare `bc4146d6…`, pcodelift `fc227259…`).

NEXT: the next refresh instance folds whatever lands after this beat —
d2glide-widen2 and d2direct3d-widen2 are actively running, and
d2cmp-widen2's triage must resolve its fail rows before its fold; the
EMU-REP-FLAG-LEAK/placement witness succession (9 of the 11 DIVERGED)
remains the highest-value corpus-quality move.
