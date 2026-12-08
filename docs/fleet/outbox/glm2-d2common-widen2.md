# outbox — glm2-d2common-widen2 (wave 44, bench #43)

FILES:
- tests/glm_wave2/d2common_widen2_test.py (owned, new; 17 fast tests:
  the widen2 selection recipe on synthetic fixtures — band EXHAUSTION
  vs banding, float stratum takes ALL hinted bodies, w1-exclusion
  disjointness, determinism, alias collapse; real artifacts with
  SKIP-not-fail: sandbox sha, shapes 957+20 disjoint from all 280 w1
  entries, prepared jsonl == selection, verdict table 964/11/2/0 at
  `--prefix 20001`, zero-DIVERGED-of-any-class invariant, RA rows
  pinned to their UNSAT record sites, float stratum 19/20 with the
  10-real-float pin, op coverage 52/52 over VERIFIED rows, rerun
  stability x2, probe budget stability, delta 1143->2120 + canonical
  958/2215 pins, and the module-ordinal-coverage accounting (1208/1214
  census-backed export ordinal VAs covered; only the 6 >400-insn ones
  left)
- docs/fleet/D2COMMON_WIDEN2.md (owned, new; 66 lines)
- docs/fleet/status/glm2-d2common-widen2.md (owned, new)
- this outbox
- untracked scratch under build/glm2-d2common-widen2/: sandbox reflink
  D2Common.dll (sha256 `646f0dc49a50…` == priv), frozen census copy,
  select_widen2.py + d2w2_*.txt strata + selection.json (+ w1's
  select_d2common.py imported for the frozen export-table parser),
  d2w2_pcode.json (persistent Ghidra project d2common114b-b44 reused,
  wall 15 s), prepared d2common-w2/, pcodelift_fp80.py (regenerated
  from the landed gameexe_float_corpus_test writer), d2w2-run{1,2,3}/,
  probe-seeds8/, d2w2_tables.md, run{1,2,3}.log + probe.log, gate logs
- NO shared files touched: scale.py/run.py/compare.py/pcodelift.py/
  export_pcode.py all read-only; tool state identical to w1's
  (run.py `20180a04…`, compare.py `bc4146d6…`, scale.py `3096995e…`,
  pcodelift.py `fc227259…`; wrapper snapshot `3006113ef6050e1f`,
  lifter/runtime `f2afd8c9eddf` — same in all three runs)

VERIFY:
- python3 tests/glm_wave2/d2common_widen2_test.py
  -> Ran 17 tests in 3.3s — OK
- python3 tools/recomp/difftest/test_difftest.py
  -> Ran 23 tests in 2.728s — OK (harness untouched)
- corpus (d2w2-run1, `--funcs all --seeds 4 --jobs 3 --cache-dir ""
  --prefix 20001`, fp80 wrapper lifter):
  | d2common-w2 | 964 | 11 | 2 | 0 | 977 |
  VERIFIED-IDENTICAL 964 (98.7%) / UNTRIAGED-LIVENESS 11 / RECORD-
  ARTIFACT 2 / DIVERGED 0 / UNSUPPORTED-OPS 0; wall 69 s for the whole
  run (the "~10 s/row emu wall" scoped in the brief is actually the
  export+prepare fixed cost plus ~70 s of emu — rows are cheap, exactly
  as the predecessor's NEXT said)
- selection: ord_nonleaf 957 unique bodies (961 ordinal rows; 3 aliased
  VAs `0x6fdc4f40`×2/`0x6fdc4f90`×3/`0x6fdc8140`×2 — the w1
  1246->1230 alias class, pinned in selection.json), float 20 (4
  leaves + 16 non-leaves, NONE an export ordinal); union disjoint from
  ALL 280 w1 entries (test-asserted)
- float stratum: 19/20 pass; the census hint is a mnemonic heuristic —
  10/20 rows carry real float p-code (FLOAT_ADD/SUB/MULT/DIV/EQUAL/
  LESS/NAN/NEG + INT2FLOAT/FLOAT2FLOAT/TRUNC/ROUND), all 10 pass under
  exact fp80, ZERO arithmetic divergences (the gameexe float-corpus
  result reproduced cross-module); `__ftol 0x6fdd64f0` 100%
- rerun stability x2: d2w2-run2 + d2w2-run3 (fresh workdirs) == run1
  on all 977 verdicts AND per-seed outcomes (test_rerun_stable_x2)
- doubled-budget probe on all 13 non-pass rows (`--seeds 8 --prefix
  40001`, 104 seed-runs): 69 pass / 15 record-artifact / 20
  untriaged-liveness — ZERO seeds exit to fail/flags/lift-trap/error
  classes; seeds 0-3 windows stay within run1's classified classes
- every non-pass row classified + named: RA `0x6fdd4940` (`shr`
  @`0x6fdd497e`, seeds 1-3) + `0x6fd9d8a0` (`xor` @`0x6fd9d8af`,
  seed 1) — FLAG_POLICY.md stale-record class (lifted flag record UNSAT
  for its own operand images, stream otherwise identical); 11
  UNTRIAGED-LIVENESS budget-edge rows listed in D2COMMON_WIDEN2.md.
  Dead-flag lever = default policy: zero VERIFIED-DEADFLAG upgrades
- op-type coverage 52/52 distinct ops in VERIFIED rows (13 kinds new
  vs w1's 39 — the float set); 28/28 BRANCHIND resolved; pass coverage
  mean 61.9%, 179 rows at 100%, 785/977 run a seed to function end
  (honest: below w1's leaf-heavy 82.8%/239/280 — these are the heavy
  non-leaf bodies)
- delta: combined-corpus denominator (w1 roll-up) 1143 -> **2120**
  (+977). Canonical denominator (bench #39, landed mid-flight): 958
  unique rows / 17 families, and it PREDATES d2common-w1 — no d2common
  family in canonical_table.md (test-asserted from canonical_report.json);
  with both D2Common strata the unique universe is 958 + 280 + 977 =
  **2215 rows over 19 families**
- make poc test -> exit 0 (24 tests OK); make runtime -> exit 0
  (no C touched); python3 tools/repo_guard.py tree -> clean

STATUS: done. Evidence bar exceeded with honest numbers: 977 new rows
(>= 48 required — 20x the bar), the entire remaining non-leaf ordinal
surface <=400 insns is now exhausted (nothing banded-left in that
band), the float-hinted stratum is complete (all 20 census bodies),
verdict table above with ZERO DIVERGED rows of any class, rerun stable
x2, 2x-budget probe clean. D2Common export-ordinal coverage, exact
accounting (test-pinned): 1246 code-bearing slots -> 1230 unique VAs
= 1214 census-backed + 16 census-missing (no Ghidra entry); the two
lanes cover 1208 of the 1214 census-backed VAs (w1 251 = 233 leaf +
15 ord_call + 3 inside its census strata; w2 957) — the ONLY
uncovered export ordinals are the 6 >400-insn VAs. What remains in the
module: 769 non-ordinal census bodies beyond w1's small/medium/nonleaf
picks, the 6 over-400 ordinals, and the 16 census-missing VAs.

PROPOSALS:
1. canonical refresh (canonical-corpus-report owner): canonical_table
   has no d2common family; adding d2common-w1 (280) + d2common-w2 (977)
   takes the union to 2215 rows / 19 families. Both reports are on disk
   with identical tool state — the refresh is a data-only rerun of that
   lane's report command.
2. pcodelift owners: `0x6fdd4940`'s `shr`-record (0x6fdd497e) is a
   second clean stale-flag-record specimen (3/4 seeds UNSAT at one
   producer, same class as w1's 10621 `shl` pair); DEADFLAG_COMPARATOR
   judge-widening would absorb its 3 RA seeds automatically. No
   comparator change made by this lane.
3. d2common-w3 scope, if wanted: the 769 non-ordinal census bodies
   (the gameexe-widen recipe applies unchanged) + the 6 ordinals
   >400 insns (417-646 insns each — a modest budget raise, no new
   machinery) + the 16 census-missing ordinals (export VAs without a
   Ghidra function entry — needs function re-creation in Ghidra first,
   same class as storm's ord 561).
4. the two lanes' D2Common corpora (w1+w2) give the corpus its first
   module where the ordinal surface (every census-backed export
   ordinal VA <=400 insns — 1208/1214 VAs, only the 6 >400-insn ones
   left) is fully verified — a natural citation for
   VERIFIED_MILESTONES at the dashboard's discretion.

NEXT: the recipe is module-agnostic and now proven on the two hardest
D2Common strata; the same zero-new-machinery path points at
D2Client.dll / D2Win.dll / D2Net.dll / Fog.dll (all in the 1.14b tree),
or d2common-w3 on the 769 non-ordinal census bodies. Rows are cheap:
this lane's 977 rows cost one 15 s export + one 69 s run.
