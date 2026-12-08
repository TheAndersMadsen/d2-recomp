# status — glm2-gameexe-widen4 (wave 44)

Lane: widen round 4 — +96 stratified Game.exe bodies (32 float-stratum /
24 small / 32 medium / 8 non-leaf [6 plain + 2 nonleaf-float]), chained
--exclude over all 316 prior entries. First round under ALL landed
policies (fixed comparator + astra --prefix 20001 + flag-policy
record-artifact): **0 DIVERGED**.

State: run complete, verified, documented.

- docs/reversing/GAMEEXE_WIDEN4.md — 110 lines: stratification, verdict×
  stratum + cumulative tables (434 rows / 390 verified / 0 new DIVERGED),
  all 10 non-pass rows classified, reproduction, honesty.
- tests/glm_wave2/gameexe_widen4_test.py — 12 fast tests, OK (artifact
  checks live, no skips).
- docs/fleet/outbox/glm2-gameexe-widen4.md — full report.
- Artifacts: build/glm2-gameexe-widen4/ (selection, 4 pcode exports,
  prepared jsonl 43bba39d1f939445…, run1 + merged fallback, 2 probes,
  roll-up tables). One throwaway Ghidra project
  /tmp/opencode/ghidra-proj/widen4 (113 s analysis once), removed at
  lane close.

No boot, no git writes, priv/ read-only, Python stdlib only.
