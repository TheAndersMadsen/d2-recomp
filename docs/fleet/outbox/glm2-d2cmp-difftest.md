# outbox — glm2-d2cmp-difftest (wave 44, delegated ninth-family slot)

FILES:
- tests/glm_wave2/d2cmp_difftest_test.py (owned, new; 19 fast tests:
  selection recipe on synthetic fixtures incl. the VA-dedupe rule,
  real export-directory facts incl. the 107->105 unique-VA 3-way alias
  and image base, 1.14d provenance incl. a live patch.lst rescan,
  corpus artifacts with SKIP-not-fail, selection row/uniqueness
  shapes, prepared jsonl == selection, verdict table 57/6/4/0 at
  `--prefix 20001`, zero-unexplained-DIVERGED invariant (zero DIVERGED
  at all) + all ten named non-pass rows' seed pins, record-artifact
  producer pins, op coverage 39/39 over VERIFIED rows, rerun stability
  x2, probe budget stability with producer-site identity, 2349 ->
  2416 delta)
- docs/fleet/D2CMP_MODULE_DIFFTEST.md (owned, new; exactly 70 lines)
- docs/fleet/status/glm2-d2cmp-difftest.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2cmp-difftest/: sandbox reflink
  D2CMP.dll (sha256 `08535bef41b2…` == priv, 159,798 B),
  d2cmp_census.json, select_d2cmp.py + d2m1_*.txt strata +
  all_entries.txt + selection.json, provenance.json (incl. the 1.14d
  patch.lst scan + tool state), d2m1_pcode.json (filtered export,
  persistent project d2cmp114b-b44), prepared d2cmp/,
  d2m1-run{1,2,3}/ (runs), probe-seeds8/ (80-pair doubled-budget
  probe), d2m1_tables.md (scale.py report roll-up), run{1,2,3}.log,
  census/pcode/meta export logs, patch_lst_scan.json
- NOTE (restart gap): the corpus ran in ONE continuous session (Oct 8
  22:47-23:01; every artifact timestamp-consistent). The server restart
  killed the lane mid-finalization; root committed the on-disk module
  doc + suite as PARTIALS (e49fc4c) and queued the relaunch — this
  continued thread is that relaunch: doc finished (70 lines),
  status/outbox written, suite re-proven 19/19 + all gates green
  post-commit (the test file is byte-identical to the committed one).
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only this lane (harness regression stays
  green); one tool state across all runs (run.py `20180a04…`,
  compare.py `bc4146d6…`, scale.py `3096995e…`, pcodelift.py
  `fc227259…`, lifter/runtime `a1eff3f044d9` — the frozen wave-44
  state, same as the canonical corpus families)

VERIFY:
- python3 tests/glm_wave2/d2cmp_difftest_test.py
  -> Ran 19 tests in ~0.3s — OK
- corpus (d2m1-run1, seeds 0-3, jobs 3, cache off, prefix 20001):
  VERIFIED-IDENTICAL 57 (85.1%) / UNTRIAGED-LIVENESS 6 (named) /
  RECORD-ARTIFACT 4 (named) / DIVERGED 0 / UNSUPPORTED-OPS 0
- run.py exit 1 on all three runs + the probe is BY DESIGN (run.py
  counts record-artifact/untriaged-liveness as non-pass; run.py:1396)
- rerun stability x2: d2m1-run2 + d2m1-run3 (fresh workdirs) == run1
  on all 67 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- the ten non-pass rows, all classified (per-seed outcome pins in the
  suite; producer pins in test_record_artifact_producer_pins):
  RECORD-ARTIFACT (FLAG_POLICY.md class — lifted flag record UNSAT for
  its own operand images, zero pc/register/write/call differences):
  `0x6fe1f650` ord_call seed 1 — sub @ self, claims CF/OF/PF/SF;
  `0x6fe208f0` ord_call seeds 1+2 — sub @ self (PF; CF/OF/SF);
  `0x6fe20adb` medium seeds 0+1 — sub @ `0x6fe20ade` (CF/SF/ZF; OF);
  `0x6fe1ea00` nonleaf seed 1 — xor @ `0x6fe1ea50` (PF/ZF).
  UNTRIAGED-LIVENESS (no trace divergence — LIFTER.md §11 dead-flag
  prefix): `0x6fe1b120` ord_leaf seed 0 (CF/OF/PF/SF/ZF);
  `0x6fe1b1a0` ord_leaf seed 0 + RA seed 3 (xor @ `0x6fe1b1a7`,
  CF/OF/PF); `0x6fe1fa70` ord_call seed 0 (CF/OF/PF/SF/ZF; 748 B /
  1,371 ops); `0x6fe16d50` medium seeds 2+3 + RA seed 1 (sub @ self,
  OF/PF/ZF); `0x6fe194c0` medium seeds 0/1/3 (CF/PF/SF/ZF); `_strncpy
  0x6fe27580` medium seed 2 (OF/PF/SF/ZF — the recurring static-CRT
  row, d2common/d2win precedent). ZERO DIVERGED anywhere.
- probe (80 seed-pairs at --seeds 8 --prefix 40001 over all 10 rows):
  no seed exits {pass, untriaged-liveness, record-artifact}; every RA
  seed names its run1 producer site (0x6fe1f650 sub@self s1+s6;
  0x6fe1ea00 xor@0x6fe1ea50 s1/s4/s5/s6; 0x6fe208f0 sub@self
  s1/s2/s6; 0x6fe20adb sub@0x6fe20ade s0/s1/s7; 0x6fe194c0 sub@self
  s3; 0x6fe1fa70 sub@self s5); 3 seeds drift between the two adjacent
  classified buckets (0x6fe16d50 s1 RA->UL; 0x6fe194c0 s3 UL->RA;
  0x6fe1b1a0 s3 RA->UL) — budget-edge placement, not semantics
- per-stratum: small 12/12, ord_leaf 18/20, nonleaf 7/8, ord_call
  12/15, medium 8/12; mean pass coverage 63.9%; 18 rows at 100%
  coverage; 39/67 run a seed to function end; op coverage 39/39
  distinct ops over VERIFIED rows
- delta vs the canonical combined corpus: 2349 (refreshed 21-family
  canonical table) + 67 = **2416 rows** (2314 V / 22 VD / 57 UL / 20
  RA / 2 classified DIVERGED / 1 INC / 0 UO); D2CMP module corpus
  0 -> 67; the module graph is now Game.exe + DSETUP + Storm + D2Game
  + D2Common + D2Win + D2Client + D2CMP = 8 PEs
- 1.14d provenance: priv/game/1.14d MANIFEST has no D2CMP.dll;
  patch.lst scan (tools/intake.py parser): D2Patch_114d.exe 1153 lines
  + LODPatch_114d.exe 215 lines, 0 bad, 0 d2cmp targets — the
  sandbox's 1.14b D2CMP.dll IS the D2CMP.dll a 1.14d install runs
  (base-install reuse, now proven for six DLLs; sha256
  `08535bef41b29b1f2951dd66d670008a5e3ab727c99f676020bde4a937ac8765`
  pinned in provenance.json + asserted by the suite)
- export-table facts, documented: 107 slots ALL code-bearing, 105
  unique VAs; the ONE alias is a 3-way (ords 10103/10104/10106 ->
  `0x6fe1ef50`, a 1-insn thunk-like body; picked once, lowest
  ordinal); ordinals 10015/10057/10066/10068/10075 point at VAs
  without a Ghidra function entry (storm ord-561 class — excluded by
  the census-backed filter); 1 over-400 ordinal (`0x6fe1b7a0`, 483
  insns) and 1 float-hinted ordinal (`0x6fe19640`, 368 insns, 87
  float insns, non-leaf, 19 calls) excluded by the frozen no-float
  rule; zero computed-jump ordinals
- make poc test -> exit 0; make runtime -> exit 0 (no C touched)
- python3 tools/repo_guard.py tree -> clean (sandbox bytes gitignored)

STATUS: done. Evidence bar met with honest numbers: 67 new D2CMP rows
(>= 40 required), 5 frozen strata, verdict table above, delta table vs
the 2349-row canonical corpus, rerun stable x2, ZERO unexplained
DIVERGED (zero DIVERGED at all; all 10 non-pass rows named with
seed-level pins + producer-site pins + a doubled-budget probe). The
mission's "which D2CMP.dll bytes a 1.14d install loads" question is
answered by evidence: no MANIFEST row, zero patch.lst targets —
base-install 1.14b bytes, sha256-pinned. State-heavy honesty: D2CMP
functions did NOT resist the harness (zero fail/flags/lift-trap); the
85.1% pass rate vs d2win's 94.3% is entirely the two classified
budget-edge classes catching more rows (10 vs 4) in bigger ordinal
strata — not module-state divergence. This lane does NOT answer
cof-firing-path-re; it gives that RE lane a verified D2CMP body map
and pins `0x6fe19640` as the natural first D2CMP fp80-widening target.

PROPOSALS:
1. d2cmp-widen2: the untouched surface is wide — 63 further non-leaf
   ordinals ≤400 insns (78-eligible pool minus the banded 15, minus 1
   float) and ~344 census non-leaves ≤200; select_d2cmp.py + frozen
   census reuse needs no new tooling (the gameexe-widen recipe applies
   for banding).
2. fp80 float stratum: `0x6fe19640` (368 insns, 87 float insns, 19
   calls) is the module's only float-hinted ordinal and the natural
   first D2CMP fp80 row (the d2common-widen2 float-exact precedent);
   needs --stub pins on its 19 callees or the callee-contract flag.
3. canonical roll-up succession: landing this family = add one
   (label, report-path) row to the canonical suite's FAMILIES + the
   two total constants (2349 -> 2416); the suite then re-proves the
   reconciliation. Owner-style edit, not made by this lane. (The
   d2win lane's PROPOSAL 4 chain and this lane's delta test both
   already carry the arithmetic.)
4. budget-edge class naming: `_strncpy` has now hit the UL class in
   d2common, d2win AND d2cmp — a one-line note in LIFTER.md §11 or
   the next canonical doc naming the static-CRT _strncpy row as a
   recurring artifact would save future lanes a triage round.
5. the 5 census-missing ordinals (10015/10057/10066/10068/10075)
   point at VAs Ghidra did not claim as function starts; if a future
   lane re-creates them (the d2common-w3 Ghidra re-creation
   precedent), the w1 recipe covers them automatically.

NEXT: `d2cmp-widen2` (PROPOSAL 1) is the highest-value low-cost
follow-up (rows are cheap: 67 rows cost ~15 s of emu wall; export+
prepare is the only fixed cost); after that, the remaining 1.14b DLLs
(D2Net, Fog, D2Gdi, D2Lang, D2Launch, D2sound, D2gfx, D2Direct3D,
D2DDraw, D2Glide, Bnclient, D2MCPClient, D2Multi) complete the module
graph on the same zero-new-machinery path.

FLEET_COORDINATION: ran concurrently with the wave-44 render/RE lanes;
my persistent Ghidra project is d2cmp114b-b44 (separate lock file,
never touched other projects); build dir glm2-d2cmp-difftest only. No
shared runtime/src or tools/recomp/difftest files modified.
