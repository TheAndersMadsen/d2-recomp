# outbox — glm2-d2glide-difftest (wave 44, bench)

FILES:
- tests/glm_wave2/d2glide_difftest_test.py (owned, new; 18 fast tests:
  selection recipe on synthetic fixtures incl. the exhaustive 1-ordinal
  mode + the nonleaf 8->16 sizing note and the >=40-row bar, real
  export-directory facts incl. image base 0x6f870000 and the
  1-slot/1-unique-VA/zero-named shape with the pinned ord-10000 VA,
  1.14d provenance incl. a live patch.lst rescan via tools/intake.py,
  corpus artifacts with SKIP-not-fail, selection row/uniqueness shapes,
  prepared jsonl == selection, verdict table 38/3/0 at `--prefix 20001`,
  zero-unexplained-DIVERGED invariant (zero fail/flags/lift-trap at all)
  + the 3 named non-pass rows' seed pins, op coverage 37/37 over VERIFIED
  rows, rerun stability x2 (verdicts AND per-seed outcomes), probe pins
  incl. the HONEST budget-edge flip (UL -> fail at prefix 40001) and
  probe determinism x2, 2838 -> 2879 delta)
- docs/fleet/D2GLIDE_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2glide-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2glide-difftest/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink D2Glide.dll (sha256
  `042d82ff…` == priv, 94,264 B), patch_lst_scan.json, d2glide_census.json,
  select_d2glide.py + d2gl1_*.txt strata + all_entries.txt + selection.json,
  provenance.json (incl. the 1.14d patch.lst scan + PE/census/selection/
  prepared/run/probe facts + tool states), d2gl1_pcode.json (filtered
  export, persistent project d2glide114b-b44), prepared d2glide/,
  d2gl1-run{1,2,3}/ (runs), probe-seeds8/ + probe-r2/ (24-pair
  doubled-budget probe, deterministic x2), d2gl1_tables.md (scale.py
  report roll-up), run{1,2,3}.log, probe{,_r2}.log, census/pcode export
  logs, gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 state
  (scale.py `3096995e…`, run.py `20180a04…`, compare.py `bc4146d6…`,
  pcodelift.py `fc227259df26c768`, export_pcode.py `a30aa813e49a5a88`,
  lifter/runtime `a1eff3f044d9`)

VERIFY:
- python3 tests/glm_wave2/d2glide_difftest_test.py
  -> Ran 18 tests in 0.166s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.445s — OK (harness untouched)
- corpus (d2gl1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | d2glide | 38 | 3 | 41 |
  VERIFIED-IDENTICAL 38 (92.7%) / UNTRIAGED-LIVENESS 3 (named) /
  RECORD-ARTIFACT 0 / DIVERGED 0 / UNSUPPORTED-OPS 0; per stratum
  ord_leaf 1/1, ord_call — (empty pool), small 11/12, medium 11/12,
  nonleaf 15/16; mean pass coverage 65.5% (10 rows at 100%); op-type
  coverage 100% (37/37 distinct ops in VERIFIED rows); 31/41 run a seed
  to function end
- rerun stability x2: d2gl1-run2 + d2gl1-run3 (fresh workdirs) == run1 on
  all 41 verdicts AND per-seed outcomes
- the 3 non-pass rows, all classified budget-edge dead-flag (streams
  identical): _strncpy 0x6f87d2a0 (medium; seeds 1/2 OF/PF/SF/ZF then
  +CF; seeds 0/3 pass), _memset 0x6f87c810 (small; seed 0 37-insn, seed 3
  24-insn CF/PF/SF/ZF windows; seeds 1/2 pass), 0x6f8771d0 (nonleaf;
  seed 0 CF/SF/ZF; seeds 1/2/3 pass). ZERO DIVERGED anywhere
- probe (probe-seeds8, 24 seed pairs at --seeds 8 --prefix 40001, rerun
  identical in probe-r2): zero flags/lift-trap anywhere; ONE honest
  budget-edge finding — _strncpy seed 1 exits its class at the doubled
  prefix: "prefix divergence: after 0x6f87d2c6: PF: expected 1 got 0"
  (insn 15 of the body, the POPCOUNT parity op); at the pinned 20001
  prefix the SAME seed is classified elided-dead (UL). Streams identical
  up to the site. _memset gains 2 UL seeds (4/5); 0x6f8771d0 stays 1 UL.
  No comparator edit made — named for the FLAG_POLICY/DEADFLAG owners
- delta vs the canonical combined corpus (CANONICAL_CORPUS_REPORT.md,
  refresh-2, landed): 2678 (25 families) + d2client-widen2 64 + fog-w1 96
  = 2838 combined before; +41 -> **2879 combined after** (2745 V / 47 VD /
  55 UL / 28 RA / 2 D classified / 2 INC / 0 UNSUP). D2Glide module
  corpus 0 -> 41; canonical-refresh-3 was in flight and is NOT folded
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2Glide.dll; patch.lst
  scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 glide targets — the sandbox's
  1.14b D2Glide.dll IS the D2Glide.dll a 1.14d install runs (the
  base-install carryover finding, now TEN modules wide: storm, d2game,
  d2common, d2win, d2client, d2cmp, d2net, d2gdi, fog, d2glide)
- export-table surprise, documented: D2Glide is the smallest ordinal
  surface in the corpus — exactly ONE export slot (ord 10000 ->
  0x6f871000, a 2-insn census leaf), zero named exports — while the DLL
  statically links the 3dfx Glide 3.x runtime (Ghidra FunctionID names 36
  gr*/gu* census bodies); the ord_leaf stratum is exhaustive at 1 entry
  and the >=40-row bar is met by the deeper census strata (nonleaf 16)
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched); python3 tools/repo_guard.py tree -> clean
- note: run.py exits 1 on any non-pass verdict by design; all three runs
  and both probe workdirs alike

STATUS: done. Evidence bar met with honest numbers: 41 new D2Glide rows
(>= 40 required), 5 frozen strata, verdict table above, delta table vs
the canonical 2678-row corpus plus the two landed post-canonical module
families, rerun stable x2, ZERO unexplained DIVERGED (zero fail/flags/
lift-trap at the pinned budget; all 3 non-pass rows named with seed-level
pins + a doubled-budget probe that is itself deterministic x2 and carries
one NAMED budget-edge boundary movement, not hidden). D2Glide functions
did NOT resist the harness: 92.7% verified including the complete
export surface (1/1 ordinals) and 2 of 4 named static-CRT bodies. The
mission's provenance-first question — which D2Glide.dll bytes a 1.14d
install loads — is answered by evidence, not assumption: no MANIFEST row,
zero patch.lst targets, base-install 1.14b PC-100x bytes, sha256-pinned.

PROPOSALS:
1. difftest-lane successors: the untouched D2Glide surface is (a) the 27
   float-hinted census bodies — glide vertex/texture math, the natural
   explicit fp80 float stratum (d2common-widen2 recipe applies), (b) the
   3 bodies over the 400-insn bound, (c) the 176-row non-leaf census pool
   beyond the 16 banded picks. select_d2glide.py + frozen census reuse
   needs no new tooling.
2. lifter/comparator owners (pcodelift.py/compare.py — no edit made):
   D2Glide adds a budget-edge BOUNDARY specimen: _strncpy 0x6f87d2a0
   seed 1 is classified elided-dead at prefix 20001 but fails at prefix
   40001 with a single PF-image divergence after 0x6f87d2c6 (POPCOUNT
   parity op); streams identical up to the site. The dead-flag elision
   classification is prefix-length-sensitive on this body — the same
   _strncpy CRT shape seen in D2Win/Fog.
3. canonical roll-up succession: the next canonical refresh folds
   fog-w1 (96) + d2client-widen2 (64) + d2glide-w1 (41) into
   CANONICAL_CORPUS_REPORT.md -> 28 families / 2879 rows / 12 PEs; this
   lane's delta table carries the exact arithmetic (2879 = 2678+64+96+41).
   Owner-style edit, not made by this lane.

NEXT: with Fog + D2Glide landed, the remaining un-probed PC-100x
stragglers are D2Lang (rate-limit casualty, requeued), D2Launch,
D2sound/d2gfx/d2ddraw/d2direct3d (in flight per roster), Bnclient,
D2MCPClient, D2Multi. Same zero-new-machinery path. Strongest follow-ons:
(a) d2glide-widen2 float stratum (PROPOSALS 1a — the module's actual
render math); (b) the canonical refresh pinning 2879 (data-only, fast);
(c) d2lang requeue when the limiter proves quiet.

FLEET_COORDINATION: canonical-refresh-3 (native) is folding fog and
earlier families into CANONICAL_CORPUS_REPORT.md while this lane runs —
my persistent Ghidra project is d2glide114b-b44 (separate lock file) and
my build dir was never touched by another lane. If refresh-3 lands first,
its table subsumes this lane's "combined before" rows; the arithmetic in
PROPOSALS 3 stays the reconciliation anchor.
