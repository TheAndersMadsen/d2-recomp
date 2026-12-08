# outbox — glm2-gameexe-widen4 (wave 44)

FILES:
- tests/glm_wave2/gameexe_widen4_test.py (new, owned; 12 fast tests:
  true-zero float-pool spilling to controls, chained-exclude strata
  disjointness, nonleaf+nonleaf-float composition, determinism,
  five-corpus chain union=316, 4×24 batch partition, wrapper mode
  routing, + SKIP-not-fail artifact checks — disjointness from all FIVE
  priors, stratum shapes incl. the zero-hint float stratum and the 2
  nonleaf-float slots, jsonl↔selection with real-float rows exactly
  {0x50a9a0}, merged verdict counts 86/9/1/0 + the `--prefix 20001`
  policy pin, reduction-probe reruns)
- docs/reversing/GAMEEXE_WIDEN4.md (new, owned, 110 lines: stratified
  method, verdict×stratum + cumulative tables, all 10 non-pass rows
  classified, reproduction, honesty)
- docs/fleet/status/glm2-gameexe-widen4.md, this outbox (owned)
- (no production edits; scale.py used read-only — selection knobs only;
  run.py/compare.py used read-only with the landed policies)

VERIFY:
- python3 tests/glm_wave2/gameexe_widen4_test.py
  -> Ran 12 tests in 0.120s — OK (no skips; artifact checks live)
- gate suites (tails):
  test_difftest.py         -> Ran 23 tests — OK
  difftest_scale_test.py   -> Ran 6 tests — OK
  difftest_recover_test.py -> Ran 12 tests — OK
  gameexe_corpus_test.py   -> Ran 12 tests — OK
  compare_fixes_test.py    -> Ran 18 tests — OK
  gameexe_widen_test.py    -> Ran 12 tests — OK
  gameexe_widen2_test.py   -> Ran 10 tests — OK (skipped=1, pre-existing)
  gameexe_widen3_test.py   -> Ran 11 tests — OK
  flag_policy_test.py      -> Ran 19 tests — OK
  (full tails pasted in the transcript)
- round-4 headline (seeds 0–3, jobs 3, cache off, --prefix 20001):
  run1 fp80 wrapper: [96/96] fail=0 pass=86 record-artifact=1
  untriaged-liveness=9 (wall 8.7 s, lifter c5632f10a423; coverage mean
  55.6%, 8 fns at 100%) — the first DIVERGED-free gameexe round
  merged fallback: c5632f10a423 (passes) + c72faea927e2 (10 re-tested,
  artifact+untriaged verdicts included explicitly) — no recovery;
  verdict × stratum: float 28/3/1rec, small 21/3/0, medium 30/2/0,
  nonleaf 7/1/0 → 86 VERIFIED-IDENTICAL (89.6%) / 9 UNTRIAGED-LIVENESS /
  1 RECORD-ARTIFACT / 0 DIVERGED
- nonleaf-float evidence: 0x0050a9a0 (55 real float ops) lifted
  fp80-standalone, pass 4/4 seeds (cov 31.5%); 0x006af315 ___mtold12
  untriaged-liveness (its seed-2 UNSAT record folded under)
- classification: the one function-level record-artifact, 0x00666e00
  (float control), seed 1 only — lifted record after `sub` @ 0x666e03
  UNSAT for its own operand images (CF/PF/SF required 0, record claims
  1); seeds 0–7: 7 pass; at --prefix 40001 the row crosses to
  untriaged-liveness (astra boundary class verbatim). The 9 untriaged
  rows are the standard liveness-elided dead-flag class; three carry one
  proven-artifact seed folded underneath (artifact-log.jsonl:
  0x6af315 s2, 0x607f60 s0, 0x605280 s1 — entry-prologue `sub` records)
- cumulative roll-up (scale.py report, 6 modules; frozen verdict sets):
  | gameexe114d (fixed cmp)  | 21 | 3 | 0 | 0 | 24 |
  | gameexe114dfloat         | 22 | 3 | 1 | 0 | 26 |
  | gameexe114d-widen        | 84 | 6 | 2 | 4 | 96 |
  | gameexe114d-widen2       | 89 | 4 | 3 | 0 | 96 |
  | gameexe114d-widen3       | 88 | 5 | 3 | 0 | 96 |
  | gameexe114d-widen4       | 86 | 9 | 0 | 0 | 96 |
  | **total**                | **390** | **30** | **9** | **4** | **434** |
  (+1 round-4 RECORD-ARTIFACT — the scale.py summary header drops the
  new category, see PROPOSALS 1; detail table carries it). 434 rows /
  390 verified (89.9%). Tables: build/glm2-gameexe-widen4/widen4_tables.md
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

STATUS: done. +96 stratified bodies (32 float-stratum [pool TRUE zero at
both bounds — round 3 exhausted every hinted leaf; 32 controls] / 24
small / 32 medium / 8 non-leaf [6 plain + 2 nonleaf-float of the
139-candidate pool]), disjoint from all 316 prior entries (chained
--exclude), 96/96 exported in 4 entry-filtered batches (35,468 ops, 42
distinct ops, 7 BRANCHIND all resolved), prepared, lifted per-function-
x87, differentially verified, classified — ZERO DIVERGED, nothing
reduced beyond the policy's own proofs. ONE throwaway Ghidra project
(/tmp/opencode/ghidra-proj/widen4) paid the analysis once (113 s;
batches 1–3 in ~10 s each), removed at lane close. All wall-clock runs
well inside the 45-min envelope. No boot, no git writes, priv/ read-only,
Python stdlib only, unique dirs under build/glm2-gameexe-widen4/.

PROPOSALS:
1. scale.py owners (difftest-scale/recover): the flag-policy PROPOSALS 1
   is now load-bearing — `scale.py report`'s summary `order` list drops
   the RECORD-ARTIFACT column, so round-4's classification is invisible
   in the summary table (I counted it out-of-band instead). Exact fix
   stands: insert "RECORD-ARTIFACT" after "UNTRIAGED-LIVENESS" (~line
   517). (My scale.py edit rights are selection-widening only, so I did
   not touch it.)
2. run.py owners: with the landed policy the round-4 fallback needed
   `--verdicts fail,flags,lift-trap,lift-error,compile-error,driver-
   error,record-artifact,untriaged-liveness` to re-test artifact rows
   binary64; consider a named shorthand (e.g. `--verdicts all-failing-
   plus-artifacts`) — cosmetic.
3. (carried, not mine) priv/manifest.json Game.exe stale sha256 — still
   open (see glm2-gameexe-corpus outbox PROPOSALS 3).
4. (carried, cosmetic) scale.py prepare's IJL11.DLL name-vs-ordinal meta
   note reproduces (slot VAs agree 371/371).

NEXT: (a) round 5 could take ~1,731 remaining ≤200-insn leaves via the
same chain (1,827 minus round 4's 96 leaf slots) — marginal cost one
Ghidra analysis + ~15 s of runs; (b) the leaf float frontier is CLOSED —
future float evidence is the 137-candidate nonleaf-float pool (2 picked
here, 1 passed fp80 outright); (c) cumulative: the only real DIVERGED
left in the whole 434-row corpus is float 0x69d0be (fistp STORE
divergence, fist-recognizer lane owns the fix); a round-5 run would
likely also be DIVERGED-free.
