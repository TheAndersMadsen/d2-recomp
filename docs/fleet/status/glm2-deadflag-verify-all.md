# status — glm2-deadflag-verify-all (wave 44, bench #36)

Lane: sweep every known budget-edge row across ALL modules under the
landed opt-in "verified" DEADFLAG policy (docs/fleet/DEADFLAG_COMPARATOR.md)
and convert every row that earns it. Comparator/harness read-only (the
opt-in is a runtime argument); run.py, compare.py, scale.py, pcodelift.py
untouched. LANDED.

State: run complete, verified, documented.

Landed:

- tests/glm_wave2/deadflag_verify_all_test.py — 11 fast tests (stdlib
  only, deterministic, read-only over build/ with SKIP-not-fail): the
  opt-in data pins, the 24-row target list (13 new + 11 re-asserted),
  the RANK-fold derivation of the honest record-artifact re-fold,
  sandbox provenance vs priv bytes, and the real-run evidence: default
  controls reproduce all six frozen round reports per-seed (435 rows),
  the verified policy upgrades exactly the witnessed targets, witness
  records valid + per-row pinned + stable x2, r5/r6 witnesses byte-equal
  the comparator lane's frozen records, probe class boundaries hold.
- docs/fleet/DEADFLAG_VERIFY_ALL.md (68 lines) — per-row table,
  regression + delta tables, fold note.
- untracked scratch under build/glm2-deadflag-verify-all/: sandbox
  reflinks (Storm.dll/D2Game.dll/1.14d Game.exe + fp80 wrapper, all
  hash-pinned == priv), prepared pcode/meta copies (hash-pinned to the
  lanes' prepare.json pins), verify_deadflag.py (the documented opt-in
  driver: wraps compare.prefix_check at runtime, records witnesses;
  run.py unmodified), 19 run dirs (6 corpora x 3 + probe).

Evidence (18 runs, lifter fc227259df26… == frozen rounds):

- 13 NEW conversions to VERIFIED-DEADFLAG: storm-widen1 4 of 5
  (0x6ffb1330/82c0/ccb0/dfbc0), storm-widen2 all 4 targets (ords
  537/540/529/643), d2game-w1 0x6fce5940, d2game-widen2 both
  (0x6fc69ef0, 0x6fd252f0). 11 round-5/6 rows re-asserted (fresh
  witnesses byte-equal the frozen 15). 22 rows now VERIFIED-DEADFLAG;
  35 witness records per verified run (+13 in the 8-seed probe).
- 2 rows honestly NOT converted (no forcing): storm-widen1 0x6ffcbe20
  and d2game-w1 0x6fcbaaa0 — each holds a FLAG_POLICY-proven UNSAT
  record seed (never verifiable); their budget-edge seeds verified with
  witnesses, the row folds max-RANK to RECORD-ARTIFACT.
- Regression: default controls == frozen rounds per-seed 435/435 rows;
  non-target rows byte-identical under BOTH policies; DIVERGED (ord
  492)/RA/INC rows untouched; stable x2 everywhere.
- Delta vs the 784-row combined corpus: 718 V / 47 UL / 4 RA / 1 INC /
  10 D / 4 UO -> 718 V / 14 VD / 31 UL / 6 RA / 1 INC / 10 D / 4 UO
  (no new rows; category migration only). Full landed universe 959
  rows: 22 VD / 31 UL. Remaining 31 budget-edge rows are the gameexe
  widen1-4/float/dsetup class (outside this brief's target list).

Verify: python3 tests/glm_wave2/deadflag_verify_all_test.py (11 tests
OK, 0 skips with evidence live); make poc test; make runtime;
python3 tools/repo_guard.py tree — all green at lane close.
