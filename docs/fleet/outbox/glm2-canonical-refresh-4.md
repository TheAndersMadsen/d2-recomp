# outbox — glm2-canonical-refresh-4 (wave 44, native) — completing instance

FILES:
- tests/glm_wave2/canonical_corpus_report_test.py (owned, succession
  edit COMPLETED on top of the lane's first instance's in-tree
  partial — see STATUS for the takeover provenance). The partial had
  already landed: docstring + FAMILIES +2 (d2multi-w1 `d2mu1-run3`
  41, fog-w3 `fog3-run3` 109), DRIFT +13 pins,
  CANONICAL_TOTALS 3610 → 3760, raw-denominator updates in
  test_no_double_counting / test_scale_report_over_all_families, and
  the disjointness-test extension — every number in it re-derived
  first-hand from the frozen reports BEFORE adoption (it was correct).
  This instance completed the stale remainder the death cut short:
  test_gameexe_verified_sweep_succession UL/RA arithmetic (+2+1 = 93
  UL; +1 = 38 RA) and its UL>0 family list; test_classified_divergences
  zero-D family list (+d2multi-w1, +fog-w3); test_no_lift_traps_survive
  zero-UNSUP list (+both); test_superseded_rollups_reconcile +the 3760
  chains (3800 raw - 22 - 1 - 17; 3610 + 41 + 109; fogw3_base_3651 =
  3610+41 = 2838+813; fogw3_proposal_3760 == canonical; d2multi
  3226 = 2838+388 → 3267; 3760 = 3267 + gap 384 + 109); NEW
  test_refresh4_succession_fold (24th test: d2multi runs 1-4 and
  fog-w3 runs 1-3 verdict-identity asserted first-hand from the
  report.json files; exact per-family shapes 41 = 39 V + 2 UL and
  109 = 107 V + 1 UL + 1 RA; Fog closure 96+54+109 = 259 pairwise
  disjoint; the four named non-pass rows pinned — d2multi
  0x6fa16310/0x6fa12ce0, fog-w3 0x6ff61b40/0x6ff6fc80; the FOG_W3
  doc-split drift pinned via DRIFT fogw3_doc_split_{vd_47,ul_95,d_10}
  with the sum-still-3760 assertion); test_family_row_counts_match_
  landed_docs (+d2multi-w1 41, +fog-w3 109). 23 → 24 tests, still
  stdlib-only, deterministic, SKIP-not-fail. Predecessor's
  reconciliation guard kept and passing.
- docs/fleet/CANONICAL_CORPUS_REPORT.md (owned, updated: header
  succession paragraph — d2multi-w1 as the 21st PE and fog-w3 as the
  Fog family closure, +150 rows, 38 → 40 families / 20 → 21 PEs; the
  "cite THESE numbers" list extended with the succession-era deltas
  3226/3267/3651; NOT-folded list updated (d2multi now folded;
  d2cmp-widen2 in flight; d2common-w3's build evidence pruned); the
  40-family table + total 3760 (V 3564, VD 48, UL 93, RA 38, D 11,
  INC 2, UO 4); glossary + d2multi-w1/fog-w3 sentences, PE count 21
  with D2Multi added to the unpatched-carryover list (its
  no-MANIFEST/no-patch-target intake note included); reconciliation
  prose 3800 raw / 3760 union / same three overlap groups + the
  extended disjointness sentence; verdict-generations paragraph RA 38
  (fog-w3's 0x6ff61b40 named with its all-71-float-ops-exact note) and
  UL 93 (d2multi 2 + fog-w3 1, both rows named); drift section + the
  succession-era bullet with the FOG_W3 doc-split pinned honestly;
  historical supersession chain extended (3760 = 3800 - 22 - 1 - 17
  over 40); reproduce line 23 → 24 tests)
- docs/fleet/status/glm2-canonical-refresh-4.md (owned, written —
  the first instance died before writing it)
- this outbox (same)
- regenerated untracked artifacts under build/glm2-canonical-corpus-
  report/: canonical_table.md, canonical_report.json (40 families,
  combined 3760, raw 3800, the 40 pinned overlaps, drift dict, tool
  sha256s), scale_report_all_families.md (raw scale.py report over
  all 40 family report specs — total row 3800 raw)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py
  byte-unchanged after every invocation (post-run sha256s == the
  frozen wave-44 state: scale `3096995e…`, run `20180a04…`, compare
  `bc4146d6…`, pcodelift `fc227259…`). No game assets touched (pure
  data lane; build/ writes are the three artifacts only).

VERIFY:
- python3 tests/glm_wave2/canonical_corpus_report_test.py
  -> Ran 24 tests in 0.289s — OK
- rerun stability x2 (sha256 of all three artifacts compared between
  two full invocations): canonical_table.md `546af170…` /
  canonical_report.json `5047957c…` / scale_report_all_families.md
  `1bd12a85…` — RERUN-BYTE-IDENTICAL-X2
- make poc test runtime -> exit 0 (tail: "PASS runtime/wavfile" ...
  "PASS runtime/winshim")
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
- shared-tools read-only proof: sha256 of scale.py/run.py/compare.py/
  pcodelift.py identical before and after every suite run
  (TOOLS-BYTE-UNCHANGED diff empty)
- first-hand generation-identity check (report.json per-entry verdict
  dicts): d2mu1-run1..run4 all identical (41 rows); fog3-run1..run3
  all identical (109 rows); fog-w3 ∩ (fog-w1 ∪ fog-widen2) = ∅;
  d2multi-w1 ∩ 38-family union = ∅ (incl. ∩ d2launch-w1 = ∅ — same
  0x6fa00000 preferred base, different bytes)

CANONICAL NUMBERS (docs/fleet/CANONICAL_CORPUS_REPORT.md is the single
citable denominator): **3760 unique rows over 40 families / 21 PEs** =
VERIFIED-IDENTICAL 3564 + VERIFIED-DEADFLAG 48 + UNTRIAGED-LIVENESS 93
+ RECORD-ARTIFACT 38 + DIVERGED 11 (all named-classified: flag-record
emit x2, dead-PF elision x1, budget-edge placement x2, EMU-REP-FLAG-
LEAK oracle-side x6) + INCONCLUSIVE 2 (HL-003) + UNSUPPORTED-OPS 4
(d2sound-widen2's fp80 transcendental gap). Landed raw 3800 = union
3760 + the three documented overlaps (22 + 1 + 17).

CROSS-CHECK (mission item): the canonical denominator reconciles
against the UNION of all families without double counting — 3760 =
3800 raw - 22 - 1 - 17 (suite-asserted; the families partition the
union). The two new lanes' published deltas subsume with zero double
counting: 3760 = 3267 + 384 + 109 (d2multi's chain completed) =
3760 (fog-w3's combined-after IS the canonical; its base 3651 =
3610 + d2multi's 41). Mission-list families verified already-current
at the eleven-family fold (gameexe-verified-sweep, deadflag-verify-all
shifts, d2cmp-difftest r2 = d2cmp-w1, d2client-widen2, fog r2 = fog-w1,
fog-widen2, d2sound-w1, d2sound-widen2, d2gfx-w1, d2ddraw-w1,
d2glide-w1, bnclient-w1) were evidence-checked, not re-folded.
d2cmp-widen2: NOT landed (run1 + triage in flight, no doc) — stays
out. d2multi landed after the eleven-family fold and folds here.

STATUS: done — gates all green (suite 24/24, x2 byte-identical, make
exit 0, repo_guard clean). TAKEOVER PROVENANCE (honest record): the
lane's first instance landed the eleven-family fold (committed) plus
an uncommitted partial test edit at 13:45:53, then died
mid-finalization (no doc/status/outbox; artifacts never regenerated;
silent for 10+ minutes before this instance completed the lane).
That partial was adopted as baseline AFTER first-hand re-derivation
of every number in it from the frozen reports; the stale remainder it
left (suite-failing arithmetic) was completed here. Race note: if the
first instance late-flushes, its stale-memory writes would land on a
now-consistent tree — root's gate-commit should read whichever state
passes `python3 tests/glm_wave2/canonical_corpus_report_test.py`.

PROPOSALS:
- none required outside this lane's files. Observations recorded in
  the doc's drift section (no edits requested): FOG_W3's delta-table
  VD/UL/D columns carry the d2lang/d2launch prose convention (47/95/
  10 vs the raw 48/93/11) — row total and V/RA/INC/UO exact, pinned
  roster-62 style. build/glm2-d2common-w3/ was pruned before its doc
  landed — its fold now requires a fresh run, not just a doc.

NEXT: fold d2glide-widen2 + d2direct3d-widen2 (both actively running
now) and d2cmp-widen2 (after its fail rows resolve) in the next
refresh instance; then the EMU-REP-FLAG-LEAK/placement witness
succession (DEADFLAG_VERIFY_ALL template) remains the highest-value
corpus-quality move — it would shrink the DIVERGED column from 11 to
the 2 true flag-record emit rows.
