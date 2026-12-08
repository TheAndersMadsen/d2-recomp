# outbox — glm2-gameexe-widen3 (wave 44)

FILES:
- tests/glm_wave2/gameexe_widen3_test.py (new, owned; 11 fast tests:
  raised-bound hint sweep + true-zero pool exhaustion, chained-exclude
  strata disjointness, nonleaf+nonleaf-float composition, determinism,
  4×24 batch partition, wrapper mode routing, + SKIP-not-fail artifact
  checks — disjointness from all FOUR priors, stratum shapes incl. the
  2 nonleaf-float slots, jsonl↔selection with real-float rows exactly
  {0x473470, 0x604df0}, merged verdict counts + the `--prefix 20001`
  policy pin, reduction-probe checks)
- docs/reversing/GAMEEXE_WIDEN3.md (new, owned, 110 lines: stratified
  method, verdict×stratum + cumulative tables, all 3 DIVERGED rows
  reduced + classified, reproduction, honesty)
- docs/fleet/status/glm2-gameexe-widen3.md, this outbox (owned)
- (no production edits; scale.py used read-only — all knobs landed)

VERIFY:
- python3 tests/glm_wave2/gameexe_widen3_test.py
  -> Ran 11 tests in 0.187s — OK
- gate suites (tails):
  test_difftest.py        -> Ran 23 tests in 1.986s — OK
  difftest_scale_test.py  -> Ran 6 tests — OK
  difftest_recover_test.py-> Ran 12 tests — OK
  gameexe_corpus_test.py  -> Ran 12 tests — OK
  compare_fixes_test.py   -> Ran 18 tests in 0.001s — OK
  gameexe_widen_test.py   -> Ran 12 tests — OK
  gameexe_widen2_test.py  -> Ran 10 tests in 0.144s — OK (skipped=1, pre-existing)
  callee_stubs_test.py    -> Ran 12 tests in 3.561s — OK
- round-3 headline (seeds 0–3, jobs 3, cache off, --prefix 20001):
  run1 fp80 wrapper: [96/96] fail=3 pass=88 untriaged-liveness=5
  (wall 9.3 s, lifter 5fa09b369c29; coverage mean 51.4%, 10 fns at 100%)
  merged fallback: 5fa09b369c29 (passes) + 760a5363fb8f (3 re-tested) —
  no recovery; verdict × stratum: float 28/2/2, small 24/0/0,
  medium 29/2/1, nonleaf 7/1/0 → 88 VERIFIED-IDENTICAL (91.7%) / 5
  UNTRIAGED-LIVENESS / 3 DIVERGED / 0 UNSUPPORTED-OPS
- reductions (evidence): seed sweeps 0–7 — 0x4f7850 s2+s6, 0x607480 s1,
  0x47f8c0 s0 fail at 20001; at --prefix 40001: 0x47f8c0 row flips to
  UNTRIAGED-LIVENESS wholesale (astra boundary class), the other two
  move which seeds fail (s6 / s5). All three classified
  comparator-suspect record artifacts — internally UNSAT or mutually
  exclusive lifted-side flag records on pure-function insns
  (xor esi,esi / sub esp,0x14 / shl eax,cl). Extended seeds 4–7 on the
  5 untriaged rows: 2 all-pass, _strncpy 2+2, 0x6c8c80 shows a seed-5
  same-class artifact, 0x604df0 s7 inconclusive (budget cut in-window).
- nonleaf-float first evidence: 0x00473470 pass seeded stubs + pass 8/8
  under pin=0 (6 callees pinned, 2 hit: 0x45ae90, 0x4f5210);
  0x00604df0 (fp80, 100 float ops) untriaged at a 16,873-snapshot
  prefix with zero arithmetic divergence
- cumulative roll-up (scale.py report, 5 modules):
  | gameexe114d (fixed comparator) | 21 | 3 | 0 | 0 | 24 |
  | gameexe114dfloat  | 22 | 3 | 1 | 0 | 26 |
  | gameexe114d-widen | 84 | 6 | 2 | 4 | 96 |
  | gameexe114d-widen2| 89 | 4 | 3 | 0 | 96 |
  | gameexe114d-widen3| 88 | 5 | 3 | 0 | 96 |
  | **total** | **304** | **21** | **9** | **4** | **338** |
  338 rows / 304 verified (89.9%); tables:
  build/glm2-gameexe-widen3/widen3_tables.md
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

STATUS: done. +96 stratified bodies (32 float-stratum [3 hinted, pool
exhausted to TRUE zero — bound raised 200→600, last hints __ld12cvt/
__ld12tod×2 carry no float p-code] / 24 small / 32 medium / 8 non-leaf
[6 plain + 2 nonleaf-float via the landed --nonleaf-float knob]),
disjoint from all 220 prior entries (chained --exclude), 96/96 exported
in 4 entry-filtered batches (56,918 ops, 48 distinct ops, 10 BRANCHIND
all resolved), prepared, lifted per-function-x87, differentially
verified, classified. ONE throwaway Ghidra project
(/tmp/opencode/ghidra-proj/widen3) paid the analysis once (110 s;
batches 1–3 in 3–5 s), removed at lane close. All wall-clock runs well
inside the 45-min envelope. No boot, no git writes, priv/ read-only,
Python stdlib only, unique dirs under build/glm2-gameexe-widen3/.

PROPOSALS:
1. compare.py / run.py owners (difftest-recover): the round-3 DIVERGED
   rows sharpen the carried widen1 proposal — all three failures are
   lifted-side flag records that are internally UNSATISFIABLE (xor
   esi,esi claiming ZF=0; sub claiming CF1/ZF1/OF1) or mutually
   exclusive with the oracle record on agreed operands, and WHICH seed
   fails moves with the prefix budget. A record-time self-consistency
   check (flags vs the record's own operand images) at prefix-snapshot
   write time would kill the whole class at the source; NO comparator
   weakening proposed until then.
2. run.py owners: seed 7 of 0x00604df0 reports `inconclusive — unequal
   write/call log lengths at the prefix boundary` (budget cut inside
   the prefix window); worth recording the budget-exhaustion point in
   the prefix check so the verdict names it (evidence-only nicety).
3. (carried, not mine) priv/manifest.json Game.exe stale sha256 —
   still open (see glm2-gameexe-corpus outbox PROPOSALS 3).
4. (carried, cosmetic) scale.py prepare's IJL11.DLL name-vs-ordinal
   meta note reproduces (slot VAs agree 371/371).

NEXT: (a) round 4 could take the ~1,809 remaining ≤200-insn leaves via
the same chain (--count is the only knob needed) — the marginal cost is
one Ghidra analysis + ~2 min of runs; (b) the record-artifact class is
now 8+ rows across 3 rounds with a crisp signature — a small
record-time flag self-consistency assert in the harness would likely
flip most of the 9 cumulative DIVERGED rows; (c) non-leaf-float pool
has 137 unpicked candidates if callee-stub coverage expands.
