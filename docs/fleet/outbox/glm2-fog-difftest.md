# outbox — glm2-fog-difftest (wave 44, bench #62 r2)

FILES:
- tests/glm_wave2/fog_difftest_test.py (owned, new; 18 fast tests:
  selection recipe on synthetic fixtures incl. the no-float extension of
  the ordinal strata + the ord_leaf alias dedupe, real export-directory
  facts incl. image base 0x6ff60000 and the 228-code/9-named-DATA split,
  1.14d provenance incl. a live patch.lst rescan via tools/intake.py,
  corpus artifacts with SKIP-not-fail, selection row/uniqueness shapes,
  prepared jsonl == selection, verdict table 83/11/1/1 at
  `--prefix 20001`, zero-unexplained-DIVERGED invariant (zero
  fail/flags/lift-trap at all) + the 13 named non-pass rows' seed pins,
  op coverage 40/40 over VERIFIED rows, rerun stability x2 (verdicts
  AND per-seed outcomes), probe budget stability with the
  0x6ff71880 flip pin, 2521 -> 2617 delta)
- docs/fleet/FOG_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-fog-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-fog-difftest/ (regenerable; no
  game bytes tracked anywhere): sandbox reflink Fog.dll (sha256
  `896f09a25a4f…` == priv, 176,180 B), patch_lst_scan.json,
  fog_census.json, select_fog.py + fog1_*.txt strata + all_entries.txt
  + selection.json, provenance.json (incl. the 1.14d patch.lst scan +
  PE/census/selection/prepared/run facts), fog1_pcode.json (filtered
  export, persistent project fog114b-b44), prepared fog/,
  fog1-run{1,2,3}/ (runs), probe-seeds8/ (13 rows x 8 seeds x prefix
  40001), fog1_tables.md (scale.py report roll-up), run{1,2,3}.log,
  census/pcode export logs, gate log
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs — the frozen wave-44 state
  (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259df26c768`, lifter/runtime `a1eff3f044d9`)

VERIFY:
- python3 tests/glm_wave2/fog_difftest_test.py
  -> Ran 18 tests in 0.269s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 1.707s — OK (harness untouched)
- corpus (fog1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  | fog | 83 | 11 | 1 | 1 | 96 |
  VERIFIED-IDENTICAL 83 (86.5%) / UNTRIAGED-LIVENESS 11 / RECORD-ARTIFACT
  1 / INCONCLUSIVE 1 (HL-003) / DIVERGED 0 / UNSUPPORTED-OPS 0; per
  stratum ord_leaf 41/49, ord_call 13/15, small 11/12, medium 11/12,
  nonleaf 7/8; mean pass coverage 71.3% (36 rows at 100%); op-type
  coverage 100% (40/40 distinct ops in VERIFIED rows); 69/96 run a seed
  to function end
- rerun stability x2: fog1-run2 + fog1-run3 (fresh workdirs) == run1 on
  all 96 verdicts AND per-seed outcomes
- the non-pass rows (all named): RECORD-ARTIFACT `0x6ff62b60` (ord
  10149) seed 3 — lifted `sub` record after its OWN entry UNSAT for its
  own CF/OF/PF images, stream identical (FLAG_POLICY.md class; seeds
  0-2 pass). INCONCLUSIVE `0x6ff6d130` (ord 10052) — all 4 seeds the
  deterministic HL-003 oracle `fault-esp @ 0x6ff6d629`. 11
  UNTRIAGED-LIVENESS budget-edge dead-flag rows (1-3 seeds each),
  including static-CRT `_strncpy` 0x6ff72ec0 + `_memset` 0x6ff79bf0
  (24-insn prefix) — D2Win's budget-edge CRT pair, third module wide
- probe (probe-seeds8, 104 seed pairs at --seeds 8 --prefix 40001):
  zero fail/flags/lift-trap seeds anywhere — no seed exits its class at
  doubled budget; `0x6ff71880` (ord 10189) flips UL -> the record class
  (7/8 UNSAT `sub` records naming ITS OWN entry — the d2common
  `0x6fdc8ed0` shape); `0x6ff70990` gains 2 passing seeds
- delta vs the canonical combined corpus (CANONICAL_CORPUS_REPORT.md,
  landed): 2349 (21 families) + d2cmp-w1 67 + d2net-w1 63 + d2gdi-w1 42
  = 2521 combined before; +96 -> **2617 combined after** (2496 V / 47
  VD / 43 UL / 27 RA / 2 D classified / 2 INC / 0 UNSUP). Fog module
  corpus 0 -> 96; d2common-w3 was in flight and is NOT folded
- 1.14d provenance: priv/game/1.14d MANIFEST has no Fog.dll; patch.lst
  scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines +
  LODPatch_114d.exe 215 lines, 0 bad, 0 fog targets — the sandbox's
  1.14b Fog.dll IS the Fog.dll a 1.14d install runs (the base-install
  carryover finding: storm, d2game, d2common, d2win, d2client, d2cmp,
  d2net, d2gdi, now Fog)
- export-table surprise, documented: Fog is the first module family
  with NAMED exports that are all DATA (9 .rdata globals, ords
  10228-10236); its 228 code ordinals are contiguous 10000-10227 and
  collapse 17 alias rows to 211 unique VAs; the ord_leaf stratum takes
  all 51 unique census-leaf VAs from 68 leaf rows
- make poc test -> exit 0; make test -> exit 0; make runtime -> exit 0
  (no C touched); python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar met with honest numbers: 96 new Fog rows
(>= 40 required), 5 frozen strata, verdict table above, delta table vs
the canonical 2349-row corpus plus the three landed post-canonical
module families, rerun stable x2, ZERO unexplained DIVERGED (zero
fail/flags/lift-trap anywhere; the 13 non-pass rows carry named sites +
classes + the doubled-budget probe). Fog functions did NOT resist the
harness: 86.5% verified, 7 of 9 static-CRT bodies, and all 3 BRANCHIND
records resolved. The mission's provenance-first question — which
Fog.dll bytes a 1.14d install loads — is answered by evidence: no
MANIFEST row, zero patch.lst targets, base-install 1.14b PC-100x bytes,
sha256-pinned.

PROPOSALS:
1. difftest-lane successors: the untouched Fog surface is large — 152
   non-leaf ordinal rows (15 banded picks taken), 379 non-leaf census
   bodies <= 200 insns, 1 ordinal over the 400-insn bound, 3
   census-missing ordinals (storm ord-561 class; Ghidra re-creation
   recipe exists), and 4 float-hinted ordinal rows for an explicit
   fp80 float stratum (d2common-widen2 recipe applies unchanged). The
   select_fog.py + frozen census reuse needs no new tooling.
2. lifter owners (pcodelift.py): Fog adds two more "UNSAT `sub` record
   after its own entry" specimens (0x6ff62b60 seed 3; 0x6ff71880 at
   7/8 probe seeds) to the cross-module stale-record class (storm ord
   492/494, d2common 0x6fdc8ed0/0x6fd6a210, d2win 0x6f90c380). No
   comparator change made by this lane.
3. canonical roll-up: the next canonical refresh should fold d2cmp-w1
   + d2net-w1 + d2gdi-w1 + fog-w1 (+ d2common-w3 when it lands) — this
   lane's delta table already carries the exact per-family rows to add
   (2617 = 2349+67+63+42+96).

NEXT: with Fog landed, the wave-44 module graph's ten game DLLs (Game.exe
+ Storm + D2Game + D2Common + D2Win + D2Client + D2CMP + D2Net + D2Gdi +
Fog, plus DSETUP) all have a differential stratum. Strongest follow-ons:
(a) a canonical-corpus refresh pinning the 2617-row denominator (data
only, fast); (b) `fog-widen2` per PROPOSALS 1; (c) the PC-100x
stragglers (D2Lang/D2Launch/D2Multi/D2sound/D2gfx/D2Glide/D2DDraw/
D2Direct3D/D2MCPClient/Bnclient) remain un-probed if the module graph
wants them.
