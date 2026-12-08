# outbox — glm2-bnclient-difftest (wave 44, bench)

FILES:
- tests/glm_wave2/bnclient_difftest_test.py (owned, new; 17 fast tests:
  selection recipe on synthetic fixtures incl. the no-float ordinal
  rule, real export-directory facts incl. image base 0x6ff20000 and the
  corpus-first ordinal base 1 with 23/23 named code exports, 1.14d
  provenance incl. a live patch.lst rescan via tools/intake.py, corpus
  artifacts with SKIP-not-fail, selection row/uniqueness shapes,
  prepared jsonl == selection, verdict table 52/2/0/0 at
  `--prefix 20001`, zero-unexplained-DIVERGED invariant (zero
  fail/flags/lift-trap/record-artifact/inconclusive at the recipe
  budget) + the 2 named non-pass rows' seed pins, op coverage 38/38
  over VERIFIED rows, rerun stability x2 (verdicts AND per-seed
  outcomes), probe budget pins incl. the named `imul -> OF` flip at
  0x6ff247da and the `_strncpy` in-class pin, 2678+96+64 -> 2838 -> 2892
  delta)
- docs/fleet/BNCLIENT_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-bnclient-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-bnclient-difftest/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink Bnclient.dll (sha256
  `e72b6065ae0a6e72…` == priv, 118,841 B), patch_lst_scan.json,
  bnclient_census.json, select_bnclient.py + bnclient1_*.txt strata +
  all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + PE/census/selection/prepared/run facts),
  bnclient1_pcode.json (filtered export, persistent project
  bnclient114b-b44), prepared bnclient/, bnclient1-run{1,2,3}/ (runs),
  probe-seeds8/ (2 rows x 8 seeds x prefix 40001), bnclient1_tables.md
  (scale.py report roll-up), run{1,2,3}.log, probe.log, census/pcode
  export logs, gate log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 state
  (run.py `20180a04174ae4e5`, compare.py `bc4146d64660e11b`, scale.py
  `3096995e3757cb40`, pcodelift.py `fc227259df26c768`, lifter/runtime
  `a1eff3f044d9`)

VERIFY:
- python3 tests/glm_wave2/bnclient_difftest_test.py
  -> Ran 17 tests in 0.171s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.499s — OK (harness untouched)
- corpus (bnclient1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | bnclient | 52 | 2 | 0 | 0 | 54 |
  VERIFIED-IDENTICAL 52 (96.3%) / UNTRIAGED-LIVENESS 2 / RECORD-ARTIFACT
  0 / INCONCLUSIVE 0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum
  ord_leaf 7/7, ord_call 14/15, small 12/12, medium 11/12, nonleaf 8/8;
  mean pass coverage 68.4% (15 rows at 100%); op-type coverage 100%
  (38/38 distinct ops in VERIFIED rows); 46/54 run a seed to function
  end; 21/22 selected export ordinals verified (the eligible export
  surface fully selected — 7 leaf + 15 banded non-leaf of 23; ord 21
  `UpdateGatewaysFromIni` over the 400-insn bound)
- rerun stability x2: bnclient1-run2 + bnclient1-run3 (fresh workdirs)
  == run1 on all 54 verdicts AND per-seed outcomes
- the non-pass rows (both named): UNTRIAGED-LIVENESS budget-edge
  dead-flag rows, one seed each — `0x6ff247b0` (`PickClosestZone`, ord
  15; seed 0, 19,444-insn prefix) and `0x6ff2beb0` (`_strncpy`, medium;
  seed 2 — the same static-CRT body class D2Win/D2Client/D2Gdi/Fog saw
  budget-edge, fourth/fifth module wide). Doubled-budget probe (16 seed
  pairs, --seeds 8 --prefix 40001): `_strncpy` stays in-class (2/8 UL);
  `0x6ff247b0` seed 0 EXITS its class — a DEFINED `imul -> OF` image
  divergence after `0x6ff247da` (reference OF=1, lifted 0; the
  pc/register/memory stream identical throughout; the dead-flag witness
  cannot re-converge the OF image inside 40,001 insns) — named site,
  single seed, zero flags/lift-trap seeds anywhere. The §11 elision
  class can reach a defined image at 2x budget: recorded honestly; the
  recipe-budget verdict table stands stable x2.
- delta vs the canonical combined corpus (CANONICAL_CORPUS_REPORT.md,
  landed): canonical 2678 (25 families) + fog-w1 96 + d2client-widen2 64
  (landed post-canonical) = 2838 combined before; +54 -> **2892 combined
  after** (2759 V / 47 VD / 54 UL / 28 RA / 2 D classified / 2 INC / 0
  UNSUP). Bnclient module corpus 0 -> 54; 12 distinct PEs in the corpus;
  canonical-refresh-3 was in flight and is NOT folded
- 1.14d provenance: priv/game/1.14d MANIFEST has no Bnclient.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 bnclient targets — the sandbox's
  1.14b Bnclient.dll IS the Bnclient.dll a 1.14d install runs (the
  base-install carryover finding: storm, d2game, d2common, d2win,
  d2client, d2cmp, d2net, d2gdi, fog, now bnclient)
- export-table firsts, documented: Bnclient is the corpus's FIRST
  ordinal-base-1 module and the first ALL-named-CODE export table (23/23
  mangled `BNGatewayAccess` methods + `QueryInterface`) — the mirror
  image of Fog (9 named DATA exports, zero named code); zero aliases
  (23 ords -> 23 unique VAs)
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched); python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar met with honest numbers: 54 new Bnclient rows
(>= 40 required), 5 frozen strata, verdict table above, delta table vs
the canonical 2678-row corpus plus the two landed post-canonical module
families, rerun stable x2, ZERO unexplained DIVERGED (zero
fail/flags/lift-trap/record-artifact/inconclusive at the recipe budget;
both non-pass rows carry named sites + the budget-edge class + the
doubled-budget probe, including the one named seed that honestly exits
its class). Bnclient functions did NOT resist the harness: 96.3%
verified, 5 of 6 static-CRT bodies, the entire eligible export surface
selected. The mission's provenance-first question — which Bnclient.dll
bytes a 1.14d install loads — is answered by evidence: no MANIFEST row,
zero patch.lst targets, base-install 1.14b PC-100x bytes, sha256-pinned.

PROPOSALS:
1. difftest-lane successors: the untouched Bnclient surface — 202
   non-leaf census bodies <= 200 insns beyond the 8 banded picks, ~280
   total census bodies unsampled (module 347 fns), and ordinal 21
   `UpdateGatewaysFromIni` over the 400-insn bound (two-part lift or a
   documented --insn-limit raise). The select_bnclient.py + frozen
   census reuse needs no new tooling.
2. lifter owners (pcodelift.py): Bnclient adds a new probe specimen to
   the dead-flag-elision story — `0x6ff247b0` seed 0 at prefix 40001
   shows the elided `imul -> OF` image (site 0x6ff247da) staying
   OPEN (reference OF=1 vs lifted 0) past the witness's re-convergence
   budget while pc/reg/mem stay identical — i.e. §11 elision reaching a
   DEFINED image at 2x budget. Cross-module: D2Win/D2Client/D2Gdi/Fog
   `_strncpy` budget-edge now five modules wide (Bnclient included). No
   comparator change made by this lane.
3. canonical roll-up: canonical-refresh-3 (in flight) should fold fog-w1
   + d2client-widen2 + bnclient-w1 (+ d2common-w3 when it lands) — this
   lane's delta table carries the exact per-family rows to add (2892 =
   2678+96+64+54).

NEXT: with Bnclient landed, the remaining un-probed PC-100x families are
D2Lang (requeued after its rate-limit death), D2Launch, D2Multi,
D2MCPClient, D2sound, D2gfx, D2DDraw, D2Direct3D, D2Glide — the recipe
transfers unchanged. Strongest follow-ons: (a) canonical-refresh-3's
landing pins the 2892-row denominator (it must re-count with this
lane's rows folded); (b) `bnclient-widen2` per PROPOSALS 1; (c) the
`imul -> OF` probe specimen belongs in the lifter lane's §11 evidence
set (single file, reusable).
