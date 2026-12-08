# status — glm2-animdata-consumer-difftest (wave 44, bench #37)

Lane: add the NTH_SEMANTICS_RE consumer chain to the 1.14d Game.exe
differential corpus, plus a data-driven tier that drives REAL AnimData
table bytes through the oracle.

## Deliverables

- tests/glm_wave2/animdata_consumer_difftest_test.py — 23 tests, 3 tiers
  (selection/semantics mirrors never skip; artifacts SKIP-not-fail; real
  tier SKIPs without the staged AnimData.d2). Embedded C harness links
  runtime/src/animdata.c READ-ONLY (gcc AND clang -std=c11 -O2 -Wall
  -Wextra -Werror). `--emit-fixtures` regenerates the data-driven cases
  (single implementation, drift-checked by the artifacts tier).
- docs/fleet/ANIMDATA_CONSUMER_DIFFTEST.md — exactly 70 lines: selection,
  verdict table, data-driven tier, delta, limitations.
- build/glm2-animdata-consumer-difftest/ (gitignored): sandbox reflink
  (sha256 631066c1649c… verified), frozen selection.json + strata files,
  filtered Ghidra export (project gameexe114d-b37, throwaway), prepared
  inputs, corpus runs ad-run1/2/3, datadriven/ fixtures, five dd-* runs
  each with an identical rerun, tables, gate logs.

## Result

- Corpus `animdata-w1`: 22 rows (10 pinned-chain + 12 smallest adjacent),
  22/22 VERIFIED-IDENTICAL, seeds 0-3, --prefix 20001, no cache; reruns
  x2 identical; mean oracle coverage 74.0%; 37/37 distinct ops covered;
  zero non-pass rows (default flag policy sufficed). Combined corpus
  784 -> 806.
- Data-driven: real 2,563-record table image (loader-shaped, sha-pinned)
  overlaid via --cases; getter/strlen/lookup stubs pinned; dd-66a8f0
  (4 names: duplicate first-match, unique hit, lowercase in-place
  uppercased, miss), dd-66aa80-hit/-miss (real record values / 0x800-
  0x100 defaults), dd-62a710 (45-on-miss + type assert), dd-66a9b0-miss
  (default-record fallback) — all seeds pass, reruns identical; 18 seed
  runs per round x2.

## Gates (2026-10-08)

- python3 tests/glm_wave2/animdata_consumer_difftest_test.py: OK (23)
- make poc test runtime: exit 0 (102 PASS lines)
- python3 tools/repo_guard.py tree: clean (0 violations)

## Honesty

- Isolated bodies under the harness stub policy; not boot/gameplay
  evidence. The wrapper/query see the lookup only as a pinned stub; the
  gate's division tail is control-flow-dead in isolation (body-zeroed
  frames local a stub can never write) — the formula is pinned at the
  mirrors + NTH_SEMANTICS_RE level. A null-unit gate case would spin
  forever under the stub policy (documented in the test); it was replaced
  by a terminating case.
- Denominator: 22 of 13,048 census functions — a pinned-chain lane.
