# status — glm2-callee-stubs (wave 44, second launch / closure)

Lane: difftest harness capability — callee stubbing so non-leaf corpus
functions can oracle-verify (glm2-gameexe-float-corpus NEXT: "callee-
stubbed widening could oracle-grade the 6 non-leaf census FISTP fns").
The first launch was killed by infrastructure; this second launch
assessed the in-tree WIP and closed the lane.

## Assessment of the inherited tree

The capability was already implemented and committed (`1a05cba`, folded
into checkpoint `8c0f30b`):

- `run.py --stub ADDR=RET[=NAME]` (repeatable) + `parse_stubs`; pins feed
  `emu.Oracle(stubs=)` AND the lifted harness via the stubs.bin "D2DP"
  trailer (image.py `dump(..., pins)`, harness.c `pin_val`) — one parse,
  both sides. Pins are in the cache/static key; report meta carries
  `stubs: [{addr, ret, name}]`, per-function rows carry `stub_hits`.
- emu.py: a pinned call returns EAX=RET, ECX=EDX=0, does not consume the
  seeded triple ring, is still logged; noreturn/cleanup policy keeps
  priority. Later waves added `--callee-contract` (cleanup + optional
  x87 push) on the same plumbing (W47_DIFFTEST_X87.md).
- scale.py `select --nonleaf-float N`: reserved slots for non-leaf
  float-hinted census candidates (disjoint, banded, deterministic,
  `--exclude` honoured).
- tests/glm_wave2/callee_stubs_test.py: 12 tests (grammar, selection,
  serialization, oracle ring semantics, lifted parity + mismatched-pin
  failure, CLI demo, cleanup/noreturn priority, malformed/legacy
  trailers, fp80 lift-trap classification).

No code changes were needed; the only tracked edit this launch is the
test suite's build-dir default moved from `build/w45-difftest_recovery/`
to `build/glm2-callee-stubs/` (this lane's namespace; env
`D2R_CALLEE_TEST_BUILD` still overrides).

## Demonstration (fresh, this launch)

The 6 non-leaf census FISTP functions (module `gameexe114dfistp`) re-run
from a fresh copy of the frozen wave-45 tree under
`build/glm2-callee-stubs/demo-r2/` — three regimes (default seeded
triples, all 14 callees pinned = 0, all pinned = 1), 4 seeds each,
budget 200k/20k, jobs 1. Every regime: **3 pass / 2 untriaged-liveness /
1 fail**, identical per-seed outcomes to the inherited run,
`inputs_stable=true`.

- VERIFIED-IDENTICAL (all regimes, all seeds): `0x605080`, `0x605f00`,
  `0x61bce0` — the oracle-graded non-leaf rows the lane promised; with
  pins the reports show real stub-hit counts (e.g. `0x605f00` hits
  0x605210 256x per seed set).
- UNTRIAGED-LIVENESS: `0x679190`, `0x679250` (`__chkstk`-family loops,
  prefix-identical except liveness-elided dead flag images).
- FAIL: `0x67a140` (seed 2 passes) — honest; W45_NONLEAF_TRIAGE.md
  pins the first divergence on missing x87 returns + callee cleanup.

Evidence: `build/glm2-callee-stubs/demo-r2/` (corpus-demo.py,
demo-summary.log, *-command.json, build/<regime>/{report.json,report.md},
per-regime run.log). rc=1 on every regime is correct: run.py exits 1
while the failed row stands — no comparator was relaxed.

## Status of the deliverables

- docs/fleet/CALLEE_STUBS.md: restructured to the brief's ≤90-line form
  (trust model, CLI, selection, demo evidence, limits, NEXT); the W45
  recovery and W47 x87-contract history is compressed to pointers — the
  full records stay in W45_NONLEAF_TRIAGE.md / W47_DIFFTEST_X87.md.
- All seven difftest-adjacent suites + this lane's suite: OK (see outbox
  VERIFY). `tools/repo_guard.py tree` clean. Python stdlib only; no boot;
  no Blizzard bytes in tracked files; no git writes.
