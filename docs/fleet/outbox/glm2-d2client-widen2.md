# outbox — glm2-d2client-widen2 (wave 44, bench #62b)

FILES:
- tests/glm_wave2/d2client_widen2_test.py (owned, new; 15 fast tests:
  widen2 selection recipe on synthetic census fixtures via
  scale.select_candidates (12 leaf + 52 nonleaf shapes, bounds,
  chained-exclude disjointness, determinism), real export-directory
  facts on this lane's reflink sandbox (sha256 == priv, base 0x6fad0000,
  ordinals 10001-10004 all code-bearing, "QueryInterface"), 1.14d
  provenance (MANIFEST negative + live patch.lst rescan, zero d2client
  targets), corpus artifacts SKIP-not-fail: selection shapes + w1
  disjointness, prepared jsonl == selection, verdict table 59/5 at
  `--prefix 20001`, zero-DIVERGED invariant + the five named rows'
  frozen per-seed pins, op coverage 37/39 in VERIFIED rows (INT_DIV/
  INT_REM confined to classified-UL bodies; 39 total), rerun stability
  x2 (verdicts AND per-seed outcomes), probe class stability (the only
  doubled-budget fail is the named boundary artifact; 0x6fb83e70's two
  HL-003 INCONCLUSIVE seeds resolve to UL), boundary-artifact pins
  (40000/40001/40002), delta arithmetic 2349+157+67+64=2637)
- docs/fleet/D2CLIENT_WIDEN2.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2client-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2client-widen2/: sandbox reflink
  D2Client.dll (sha256 `f9cb265e6bda…` == priv, 1,175,609 B, cp
  --reflink=always), select_widen2.py + d2l2_leaf.txt/d2l2_nonleaf.txt
  + all_entries.txt + selection.json (frozen pre-run), d2l2_pcode.json
  (filtered export, fresh persistent project d2client114b-w2 — the w1
  project was wiped from /tmp; 88 s one-time re-analysis), prepared
  d2client/, d2l2-run{1,2,3}/ (runs), probe-seeds8/ (doubled budget,
  all 5 non-pass rows), probe-seeds8-pfx20001/ + probe-pfx40000/ +
  probe-pfx40002/ (0x6fadc940 boundary probes), d2l2_tables.md,
  provenance.json, run{1,2,3}.log + probe logs + export log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane; w1 lane dir read-only
  (census + all_entries reused as frozen inputs)

VERIFY:
- python3 tests/glm_wave2/d2client_widen2_test.py
  -> Ran 15 tests in 0.278s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in ~2.8s — OK (harness untouched)
- corpus (d2l2-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  TOTAL  59  0  0  5  0  0  0  0  0  0  0  0
  VERIFIED-IDENTICAL 59 (92.2%) / UNTRIAGED-LIVENESS 5 (named) /
  RECORD-ARTIFACT 0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum leaf
  12/12, nonleaf 47/52; mean pass coverage 51.6% (5 rows at 100%);
  op coverage 37/39 distinct ops inside VERIFIED rows (INT_DIV/INT_REM
  appear only in the classified-UL bodies — 39/39 corpus-wide); 52/64
  rows run a seed to its sentinel; biggest verified `FUN_6fb448c0`
  (1,326 ops); run.py wall 7.2 s (exits non-zero by design while a
  non-pass verdict exists, all three runs alike)
- rerun stability x2: d2l2-run2 + d2l2-run3 (fresh workdirs) == run1
  on all 64 verdicts AND per-seed outcomes (python-verified True/True)
- the five non-pass rows, named + classified (zero unexplained):
  four budget-edge elided dead-flag prefixes (LIFTER.md §11; zero
  pc/register/write/call differences): `0x6fb61770` s1 (CF/OF/PF/SF),
  `0x6fb00b60` s2 (CF/OF/PF/SF/ZF), `0x6fadc940` s0/1/3 (PF/SF/ZF,
  PF/SF, PF/SF), `0x6fb70cd0` s3 (CF/PF/SF/ZF); `0x6fb83e70` s0/3
  (PF/SF/ZF) + s1/s2 INCONCLUSIVE (unequal write/call log lengths at
  the prefix boundary — the documented HL-003 budget-edge class,
  d2game-widen2 `0x6fc680b0` flavor; d2win fault-esp sibling) —
  named, not re-litigated: probe at `--seeds 8 --prefix 40001` shows
  ALL 8 seeds untriaged-liveness, both INCONCLUSIVE seeds resolve
- probe honesty (the lane's one surprise): the doubled-budget probe
  surfaced ONE fail — `0x6fadc940` s5 "prefix divergence after
  `0x6fadc956`: PF expected 1 got 0" (first cmp's PF-bit derivation,
  `INT_EQUAL(INT_AND(x,1),0)`). Boundary probes prove prefix-PLACEMENT
  artifact (the astra `0x4b7180` pattern): s5 classified UL at BOTH
  40000 and 40002, fail exists ONLY at exactly 40001; the 40002 run
  flips s3->fail and s1->record-artifact the same way; under the
  LANDED policy (`--prefix 20001`) ALL 8 seeds are {pass,
  untriaged-liveness} — zero fail at any seed. run1's zero-DIVERGED
  stands: fails == [] asserted by test_zero_diverged_and_nonpass_
  classified
- delta vs the combined corpus: canonical 2349 (21 families,
  CANONICAL_CORPUS_REPORT.md) + d2win-widen2 NEW 157 (D2WIN_WIDEN2.md)
  + d2cmp-w1 67 (D2CMP_MODULE_DIFFTEST.md) = 2573 before; +64 here ->
  **2637 unique rows** (2466->2525 V / 47 VD / 30->35 UL / 27 RA /
  2 classified D / 1 INC / 0 UO); zero overlap possible (distinct
  module/selection per family; this lane excludes all 64 w1 entries)
- provenance: sandbox reflink sha256 `f9cb265e6bda8437a474bf53
  436ea782515620c4b64d84bb62ef1b8cbcc13b7a` == priv (suite-pinned);
  1.14d MANIFEST lists no D2Client.dll and the live patch.lst rescan
  finds zero d2client targets (base-install 1.14b bytes, w1 finding
  carried + re-asserted)
- selection reuse honored: w1 census (d2client_census.json) +
  all_entries.txt consumed read-only via scale.select_candidates;
  frozen selection written pre-run (selection.json, 12+52, pools 270
  leaves / 1,423 non-leaf / 64 excluded)
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Mission bar met with honest numbers: 64 new rows (>= 48
required), same recipe (frozen-census reuse, scale.py selection,
prepare/run/report, runs x3, doubled-budget probe), rerun stable x2,
zero unexplained DIVERGED (run1 has ZERO fail rows under the landed
policy; every non-pass row named + classified; the probe's single
fail is proven a prefix-boundary placement artifact by the +/-1
probes and vanishes under the landed policy). The HL-003 family rows
are named with their document anchors, not re-litigated. One new
witness documented for lifter owners: `0x6fadc940`'s first-cmp PF
site, where the verdict class is boundary-dependent.

PROPOSALS:
1. canonical-refresh-2 (already queued as this lane's sibling): fold
   d2cmp-w1 + d2win-widen2 + d2client-widen2 into the canonical
   FAMILIES table; until it lands, cite 2637 as the combined
   denominator (this lane's delta table is the arithmetic).
2. pcodelift owners: the prefix judge's boundary sensitivity is now
   witnessed twice (astra `0x4b7180`, this lane `0x6fadc940`): a
   verdict that flips fail->UL with prefix +/-1 is placement, not
   semantics — a documented rule ("boundary-flip = artifact, require
   stability across +/-1 before calling fail") would make the probe
   discipline mechanical. No comparator change made by this lane.
3. d2client-widen3 (successor): 238 qualifying leaves remain <= 200
   (270 pool - 12 taken - w1 overlap), the 400-insn non-leaf band via
   --max-insns 400, and the float strata via --float-count /
   --nonleaf-float (7 float-hinted leaves in the census; d2common-w2
   recipe) — all zero-new-machinery on the same prepared-project flow
   (d2client114b-w2 now persists in /tmp for reuse).

NEXT: d2client-widen3 per PROPOSALS 3, or fold this family into the
queued canonical refresh. The D2Client module now carries two
independent strata (64 + 64 = 128 rows, 121 verified) with a
reusable persistent Ghidra project for the next widening.
