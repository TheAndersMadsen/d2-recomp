# status — glm2-deadflag-comparator (wave 44, bench #29 r2)

Lane: the difftest closure lever from difftest-round6 — a comparator rule
treating liveness-elided DEAD-FLAG image differences as identical
(compare.py/scale.py succession edit, difftest-recover precedent; run.py
untouched). RELAUNCH note: the r1 instance was cancelled in a T3 server
restart before reporting; its uncommitted compare.py/scale.py/test scratch
was found, audited, corrected (RANK placement — see below) and completed
by this instance.

State: run complete, verified, documented.

Landed:

- tools/recomp/difftest/compare.py — `pass-deadflag` outcome +
  `DEADFLAG_POLICIES` ("untriaged" default = byte-for-byte historical
  behavior; opt-in "verified") + `dead_flag_data()` (the witness frozen
  as data: flag image offsets/bits per state.py FLAGS, interval indices,
  constant images, prefix/write/call counts) + the `first_index != 0`
  seed-image guard. RANK fix over the r1 scratch: pass-deadflag = 2.25
  (between pass 2 and record-artifact 2.5), NOT 1.75 — the r1 placement
  was below pass, so every mixed row folded to plain pass, making
  VERIFIED-DEADFLAG invisible at the row level (and the r1 comment
  misstated the max-RANK fold). FLAG_POLICY.md's visibility principle
  ("never folded away by passing seeds") applied.
- tools/recomp/difftest/scale.py — `VERIFIED-DEADFLAG` category (own
  column, own notes line), report column order extended.
- tests/glm_wave2/deadflag_comparator_test.py — 23 fast tests: policy
  data pins; SAFETY property (genuine ALU-result/register/control/
  rewrite/write/call/last-index differences stay `fail` under BOTH
  policies); witness-data schema; scale rendering; real-run evidence
  pins (SKIP-not-fail when build/ is pruned).
- docs/fleet/DEADFLAG_COMPARATOR.md — 69 lines: the rule, the witness,
  the 11-row live-state table.

Evidence (build/glm2-deadflag-comparator-rule/, hashes-pinned sandbox):
round-identical recipe, both modules. Default-policy controls reproduce
the FROZEN round-5/6 verdicts per-seed 96/96 each (89+7 / 92+4, coverage
59.8%/61.7% == round docs). Verified policy: the 11 cumulative
budget-edge rows (7 round-5 + 4 round-6) upgrade to pass-deadflag with a
frozen live-state witness each (`first_index` > 0, pc/GPR/write/call
equality over the whole prefix, constant images); every other row's
per-seed outcomes identical; verified reruns stable x2 (verdicts AND
canonical witness data; 15 witness records).

Verify: python3 tests/glm_wave2/deadflag_comparator_test.py (23 tests OK);
make poc test; make runtime; python3 tools/repo_guard.py tree — all run
at lane close, exit 0.
