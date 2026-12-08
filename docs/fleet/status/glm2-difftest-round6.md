# status — glm2-difftest-round6 (wave 44)

Lane: difftest round 6 — corpus growth round onto round 5's 530 rows:
+96 stratified Game.exe 1.14d bodies (32 float-stratum slots that spill
to controls at the TRUE-zero leaf float pool / 24 small / 32 medium /
8 non-leaf [6 plain + 2 nonleaf-float]), chained `--exclude` over all
508 prior entries. Identical recipe and policies (fixed comparator +
astra `--prefix 20001` + flag-policy record-artifact): **92/96 VERIFIED
(95.8%), 4 untriaged-liveness, 0 DIVERGED** — the invariant holds
fresh. Cumulative corpus: **626 rows / 571 verified (91.2%) / 9 frozen
DIVERGED, all classified**. Round-5 closure lever: the 7 carried
budget-edge rows probed with the widen4 recipe (`--seeds 8 --prefix
40001`) — **0 of 7 closed at the row level, honestly reported per row;
44/56 probe seeds pass outright and every remaining non-pass seed is a
classified non-divergence** (budget-bound agreement / one stale
record).

State: run complete, verified, documented.

- docs/fleet/DIFFTEST_ROUND6.md — 70 lines: recipe, stratification,
  verdict × stratum, carryover probe per-row outcomes, cumulative table
  (626 rows), rerun stability, honesty.
- tests/glm_wave2/difftest_round6_test.py — 15 fast tests, OK (artifact
  checks live, no skips; the zero-unexplained-DIVERGED invariant is an
  executable check over the 626-row roll-up).
- docs/fleet/outbox/glm2-difftest-round6.md — full report.
- Artifacts: build/glm2-difftest-round6/ (reflink sandbox Game.exe
  631066c1649c…, prior_all_entries.txt 508, 4 strata + all_entries.txt
  96, 4 pcode exports, prepared gameexe114d-widen6 pcode sha
  09c925346f1c…, widen6-run1 + widen6-run2-fallback (merged) +
  widen6-run3-rerun, widen5-r6-run1 fresh control, probe-carryover/,
  widen6_tables.md roll-up). Ghidra persistent project
  /tmp/opencode/ghidra-keep/difftest-round6 removed at lane close.

No boot, no git writes, priv/ read-only (bytes only reflink-copied into
gitignored build/), Python stdlib only.
