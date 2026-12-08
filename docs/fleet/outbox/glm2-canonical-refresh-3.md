# outbox — glm2-canonical-refresh-3 (wave 44, native) — r2

FILES:
- tests/glm_wave2/canonical_corpus_report_test.py (owned, succession
  edit; 22 → 23 tests, still stdlib-only, deterministic, SKIP-not-fail.
  FAMILIES +11 in landing order — d2sound-w1 `d2s1-run3` (86), d2gfx-w1
  `d2f1-run3` (71), d2glide-w1 `d2gl1-run3` (41), d2ddraw-w1
  `ddw1-run3` (54), bnclient-w1 `bnclient1-run3` (54), fog-widen2
  `fog2-run3` (54), d2direct3d-w1 `d3r1-run3` (41), d2sound-widen2
  `d2w2-run3` (172), d2lang-w1 `d2l1-ver4` (79 — cited at its NEWEST
  verified-DEADFLAG generation, deadflag-verify-all convention),
  d2mcpclient-w1 `d2m1-run3` (79), d2launch-w1 `d2l1-run4-r2` (41).
  Every cited generation verified verdict-identical to its sibling
  runs FIRST-HAND (per-entry dict equality; d2lang across runs 1-5 AND
  ver1-4, d2launch across run1-3 AND run4-r2, d2mcpclient runs 1-3).
  CANONICAL_TOTALS 2838 → 3610 (V 3418, VD 48, UL 90, RA 37, D 11,
  INC 2, UO 4). DRIFT +19 pins: ds1_proposal_2924, d2gfx_proposal_2909,
  d2glide_proposal_2879, d2ddraw_base_2774/proposal_2828,
  bnc_proposal_2892, post3_base_3144, fogw2_proposal_3198,
  d2d3d_proposal_3185, d2sw2_base_3239, d2lang_proposal_3318,
  d2mcpc_proposal_3318, d2mcpc_union_3569, d2launch_proposal_2920,
  raw_landed_3451/canonical_3411 (the beat's superseded intermediate),
  raw_landed_3650/canonical_3610. `test_two_classified_divergences` →
  `test_classified_divergences`: ELEVEN DIVERGED, each family's exact
  fail-entry set pinned (storm-widen1 `0x6ffcd5a0`, d2common-w1
  `0x6fd75d10`, fog-widen2 `0x6ff66330`, d2lang `0x6fc44d40`,
  d2launch `0x6fa858d0`, d2mcpclient's six EMU-REP-FLAG-LEAK rows);
  `test_no_lift_traps_survive` honestly rewritten (UNSUPPORTED stays
  4 = d2sound-widen2's fp80 transcendental gap, gameexe-side zeros
  pinned per-family, nothing new from the fold); disjointness test
  extended to all eleven (fog-widen2/d2sound-widen2 same-PE
  disjoint-by-selection; the other nine disjoint by PE, asserted
  against the full union); sweep-succession UL/RA/VD arithmetic
  extended (VD 22+25+1=48 incl. d2lang's verified-generation witness,
  UL 20+32+38=90, RA 22+6+9=37); row-count, scale-report,
  no-double-counting and roll-up-reconciliation tests moved to the
  3650/3610 denominators (3610 = 3650 - 22 - 1 - 17 = 2838 + 772).
  Predecessor's reconciliation guard kept and passing.)
- docs/fleet/CANONICAL_CORPUS_REPORT.md (owned, rewritten; the
  38-family table + total 3610, glossary + PE count 11 → 20 (D2sound,
  D2gfx, D2Glide, D2DDraw, D2Direct3D, Bnclient, D2Lang, D2MCPClient,
  D2Launch), reconciliation prose 3650 raw / the SAME three overlap
  groups / carryover finding twenty DLLs wide, verdict-generations
  paragraph (ELEVEN classified DIVERGED with all six mechanisms
  named, VD 48, RA 37, UL 90 per-family breakdowns, UNSUP 4),
  drift section + refresh-4-era deltas
  2924/2909/2879/2828/2892/3185/3198/3239/3318x2/3569/2920 with the
  in-flight-sibling caveat PLUS two same-beat doc-vs-report drifts
  pinned roster-62 style (d2lang's UL/RA generation split;
  d2launch's delta-table UL/D miscount vs its own §2), in-flight
  NOT-folded list updated)
- docs/fleet/status/glm2-canonical-refresh-3.md (owned, rewritten for
  the r2 instance)
- this outbox
- regenerated untracked artifacts under build/glm2-canonical-corpus-
  report/: canonical_table.md, canonical_report.json (per-family
  raw/unique, the 40 pinned overlaps, combined 3610, drift dict, tool
  sha256s), scale_report_all_families.md (raw scale.py report over all
  38 family report specs — total row 3650 raw)
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py
  byte-unchanged after every invocation (post-run sha256s == the frozen
  wave-44 state: scale `3096995e…`, run `20180a04…`, compare
  `bc4146d6…`, pcodelift `fc227259…`) — read-only proven. No game
  assets touched at all (pure data lane; build/ writes are the three
  artifacts only).

VERIFY:
- python3 tests/glm_wave2/canonical_corpus_report_test.py
  -> Ran 23 tests in 0.249s — OK   (baseline pre-edit suite also run:
  22/22 OK before this lane touched anything)
- rerun stability x2 (sha256 of all three artifacts compared between
  two full invocations): canonical_table.md `e415cf54…` /
  canonical_report.json `24a92a9b…` / scale_report_all_families.md
  `66bf2291…` — RERUN-BYTE-IDENTICAL-X2
- make poc test runtime -> exit 0 (tail: "PASS runtime/winshim")
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
- first-hand generation-identity check (python, per-entry verdict
  dicts): d2lang runs1-5+ver1-4 all True; d2mcpclient runs1-3 True;
  d2launch run1-3+run4-r2 True (plus the eight first-wave families
  runs1-3 True)

CANONICAL NUMBERS (docs/fleet/CANONICAL_CORPUS_REPORT.md is the single
citable denominator): **3610 unique rows over 38 families / 20 PEs** =
VERIFIED-IDENTICAL 3418 + VERIFIED-DEADFLAG 48 + UNTRIAGED-LIVENESS 90
+ RECORD-ARTIFACT 37 + DIVERGED 11 (ALL named-classified: flag-record
emit x2, dead-PF elision x1, budget-edge placement x2, EMU-REP-FLAG-
LEAK oracle-side x6) + INCONCLUSIVE 2 (HL-003) + UNSUPPORTED-OPS 4
(d2sound-widen2's fp80 transcendental gap). Landed raw 3650 = union
3610 + the three documented overlaps (22 + 1 + 17).

CROSS-CHECK (mission item): the eleven new lanes' published deltas
reconcile WITHOUT double counting — 3610 = 2924+71+41+54+54+54+41+172
+79+79+41 (d2sound-w1's chain completed) = 3318+172+79+41 (d2lang's
chain completed) = 3569+41 (mcpclient's own named disjoint union, one
row short) = 2920+86+71+54+54+41+54+172+79+79 (d2launch's chain
completed); every chain is a same-day snapshot that predates at least
one sibling, and the first-verifier partition makes the canonical the
UNION with zero double counting. fog-widen2 and d2sound-widen2's
zero-w1-overlap claims are per-row asserted; all eleven new families
are suite-asserted zero-overlap. Mission-list families already current
at refresh-3 (gameexe-verified-sweep, deadflag-verify-all, d2net-w1,
fog-w1, d2cmp-w1, d2client-w1, d2gdi-w1, d2client-widen2) were
evidence-checked as already-folded, not re-folded. Deliberately NOT
folded (no landed docs): d2common-w3, d2cmp-widen2 (run1 only),
d2multi (runs but no doc), d2gdi-widen2 (no build output).

STATUS: done — gates all green (suite 23/23, x2 byte-identical,
make exit 0, repo_guard clean), mission target beaten (3610 ≥ 3000,
38 ≥ 30 families).

PROPOSALS:
- none required outside this lane's files. Observations recorded in
  the doc's drift section (roster-62 class, no edit requested):
  d2lang's status prose UL/RA split is generation-dependent (its cited
  ver4 table is self-consistent); d2launch's delta table misclassifies
  its own placement FAIL as UL (+5/+0 instead of +4/+1). Nine of the
  eleven DIVERGED rows are two named artifact classes (placement x2,
  EMU-REP-FLAG-LEAK x6) — a comparator/lifter succession applying the
  DEADFLAG_VERIFY_ALL witness template to those classes would shrink
  the DIVERGED column to the two true flag-record emit rows.

NEXT: fold the raw-only stragglers (d2cmp-widen2, d2multi,
d2gdi-widen2, d2common-w3 — fail rows to resolve first) in the next
refresh instance; then the EMU-REP-FLAG-LEAK/placement witness
succession above is the highest-value corpus-quality move.
