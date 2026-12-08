# status — glm2-difftest-round5 (wave 44)

Lane: difftest round 5 — corpus growth round onto widen4's 434 rows:
+96 stratified Game.exe 1.14d bodies (32 float-stratum slots that spill
to controls at the TRUE-zero leaf float pool / 24 small / 32 medium /
8 non-leaf [6 plain + 2 nonleaf-float]), chained `--exclude` over all
412 prior entries. Same recipe and policies as round 4 (fixed
comparator + astra `--prefix 20001` + flag-policy record-artifact):
**89/96 VERIFIED (92.7%), 7 untriaged-liveness, 0 DIVERGED** — the
invariant holds fresh. Cumulative corpus: **530 rows / 479 verified
(90.4%) / 9 frozen DIVERGED, all classified** (7 record-artifact class,
1 fixed upstream, 1 named root cause).

State: run complete, verified, documented.

- docs/fleet/DIFFTEST_ROUND5.md — 70 lines: stratification, verdict ×
  stratum, cumulative table (530 rows), frozen-DIVERGED classification,
  rerun stability, honesty.
- tests/glm_wave2/difftest_round5_test.py — 14 fast tests, OK (artifact
  checks live, no skips; the zero-unexplained-DIVERGED invariant is an
  executable check over the 530-row roll-up).
- docs/fleet/outbox/glm2-difftest-round5.md — full report.
- Artifacts: build/glm2-difftest-round5/ (reflink sandbox Game.exe
  631066c1649c…, prior_all_entries.txt 412, 4 strata + all_entries.txt
  96, 4 pcode exports, prepared gameexe114d-widen5 pcode sha
  cabff082eafb…, widen5-run1 + widen5-run2-fallback (merged) +
  widen5-run3-rerun, widen4-r5-run1 fresh control, widen5_tables.md
  roll-up). One throwaway Ghidra project /tmp/opencode/ghidra-proj/
  round5, removed at lane close.

No boot, no git writes, priv/ read-only (bytes only reflink-copied into
gitignored build/), Python stdlib only.
