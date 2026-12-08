# outbox — glm2-deadflag-comparator (wave 44, bench #29 r2)

FILES:
- tools/recomp/difftest/compare.py (succession edit: `pass-deadflag`,
  `DEADFLAG_POLICIES`, `dead_flag_data`, `first_index` seed guard, RANK
  2.25 placement + corrected fold comment)
- tools/recomp/difftest/scale.py (VERIFIED-DEADFLAG category + column +
  notes)
- tests/glm_wave2/deadflag_comparator_test.py (owned, 23 fast tests)
- docs/fleet/DEADFLAG_COMPARATOR.md (owned, 69 lines)
- docs/fleet/status/glm2-deadflag-comparator.md (owned)
- this outbox
- untracked scratch under build/glm2-deadflag-comparator-rule/: sandbox/
  (reflink Game.exe `631066c1649c…` == priv's, frozen widen5/widen6
  pcode+meta copies, fp80 wrapper `3006113ef605…` == rounds 4-6),
  verify_deadflag.py (policy driver — wraps compare.prefix_check at
  runtime, run.py itself unmodified), run-r{5,6}-def-1/ (default-policy
  controls), run-r{5,6}-verified-{1,2}/ (verified policy, stability x2,
  witness_data.jsonl each)

RELAUNCH provenance: r1 was cancelled in the T3 server restart before
reporting; no build/ scratch survived. Its UNCOMMITTED working-tree edits
(compare.py/scale.py/test) were found intact, audited line-by-line, and
completed. One material correction: r1 placed RANK["pass-deadflag"]=1.75
(below pass 2), which makes every mixed {pass, pass-deadflag} row fold to
plain pass under run.py's max-RANK fold — VERIFIED-DEADFLAG would never
appear at row level, and r1's comment misstated the fold ("a row with both
folds to pass-prefix" is wrong: 1.75 > 1.5 folds to pass-deadflag).
Corrected to 2.25 per FLAG_POLICY.md's visibility principle (classified
outcomes rank above pass, never folded away by passing seeds); comment and
test pins fixed; flag_policy_test's record-artifact 2.5 pins unaffected.

VERIFY:
- python3 tests/glm_wave2/deadflag_comparator_test.py
  -> Ran 23 tests in 0.0s — OK (0 skips; authored-fixture property tests
  + real-run evidence checks live)
- SAFETY (the mission): property tests prove the verified policy never
  masks real divergence — genuine ALU-result (EAX + its DEFINED ZF),
  register-only, control, mid-interval image rewrite, write/call, unequal
  log lengths, seed-image (index-0), and last-index interval-opening
  differences are ALL plain `fail`/`inconclusive` under BOTH policies;
  only the witnessed liveness-elided class upgrades, only to
  pass-deadflag.
- 11 cumulative budget-edge rows, live-state equality shown explicitly
  (frozen why-strings re-derived fresh, then upgraded):
  default-policy controls reproduce BOTH frozen rounds per-seed 96/96
  (r5 def: 89 pass + 7 untriaged-liveness; r6 def: 92 + 4; coverage means
  59.8%/61.7% == round docs); verified policy -> r5: 89 pass + 7
  pass-deadflag, r6: 92 pass + 4 pass-deadflag; all other 179 rows'
  per-seed outcomes byte-identical to frozen.
  Per-row witness (dead_flag_data; first idx > 0 proves no seed-image
  difference; pc/GPR pre-states/writes/calls identical over the whole
  prefix; images constant until re-convergence) — full table in
  docs/fleet/DEADFLAG_COMPARATOR.md. Highlights: r5 0x0042be10 2 seeds
  (20001 insns, first idx 3, writes 5091/5134, CF/OF/PF/SF/ZF); r6
  0x004be0b0 1 seed (1871 insns — matches its frozen why; first idx 2,
  writes 1021); r6 0x006b1dc0 2 seeds (20001, first idx 12/22, writes
  4004). 15 witness records total (9 r5 + 6 r6), frozen as JSONL data
  (flag, image_offset 0x200/0x202/0x206/0x207/0x20b, bit, interval
  indices, constant oracle/lifted images).
- rerun stable x2: verified-1 vs verified-2 — verdicts + per-seed
  outcomes identical 96/96 per module; canonical witness sets identical.
- regression table (full modules, not just a sample): the 92 + 89
  previously-VERIFIED rows keep verdict pass and identical per-seed
  outcomes under BOTH policies; the 7 + 4 budget-edge rows are the ONLY
  changes (untriaged-liveness -> pass-deadflag); no row moves to or from
  any DIVERGED/RECORD-ARTIFACT class.
- FLAG_POLICY cross-ref: DEADFLAG_COMPARATOR.md cites the record-artifact
  precedent (RANK 2.5, visibility principle, index-0 seed guard); the
  class boundaries are disjoint — record-artifact = proven-UNSAT stale
  record for its own operands (never verified); pass-deadflag = witnessed
  dead elision (verified). flag_policy_test.py stays green (19 tests).
- run.py untouched (flag-policy lane owns it): the policy is exercised
  through compare.prefix_check's own `deadflag` parameter; a CLI flag is
  PROPOSAL 1 below.
- lifter-hash note: fresh snapshots hash f2afd8c9eddf vs the rounds'
  c5632f10a423 — the only source delta is post-round-6
  runtime/include/d2r/pl2_shade.h (shade-blit-promotion landing,
  unrelated to the difftest harness); the 96/96 per-seed reproduction
  proves behavior identical on these corpora.
- make poc test -> exit 0 (24 tests OK)
- make runtime -> exit 0 (all module PASSes)
- python3 tools/repo_guard.py tree -> repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations); the sandbox Game.exe lives
  only under gitignored build/glm2-deadflag-comparator-rule/sandbox/
  (reflink copy, hash-pinned).

STATUS: done. The rule is landed, frozen as data, safety-proven on
authored divergent fixtures, and evidenced on all 11 cumulative
budget-edge rows with explicit live-state equality (fresh re-runs,
stable x2). No row was forced: the upgrade fires ONLY on the witnessed
class; everything else keeps its frozen verdict byte-for-byte under the
default policy.

PROPOSALS:
1. run.py (flag-policy lane owns): add `--deadflag {untriaged,verified}`
   threading into the prefix_check call site so corpus rounds can opt in
   officially; default keeps today's behavior exactly.
2. difftest-round-doc owners (round5/round6 terminal): when convenient,
   note in each round doc that the 7+4 budget-edge rows are upgradable to
   VERIFIED-DEADFLAG under DEADFLAG_COMPARATOR.md; frozen verdict sets
   stay frozen (this lane does not rewrite history).
3. scale.py report consumers: cumulative roll-ups gain a
   VERIFIED-DEADFLAG column (already ordered in cmd_report); round tables
   that hardcode the old column set should pick it up on their next
   regeneration.

NEXT: rerun the full 626-row corpus under the verified policy (all nine
modules, ~30 s wall) to publish the upgraded cumulative table
(571 + 11 = 582 verified, 30 untriaged-liveness), then point future
growth rounds at `--deadflag verified` once PROPOSAL 1 lands.
