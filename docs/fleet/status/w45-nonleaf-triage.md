# w45-nonleaf-triage — READY TO COMMIT

STATUS: done for bounded independent review; production fixes unimplemented.
Seed-0 causal trace disproves stale-prologue-flags explanation. Missing x87
callee returns expose empty-stack physical-slot behavior; missing four-byte
cleanup causes stack descent and downstream memtrap. Keep FAIL and separate
untriaged-liveness rows. No full-game or valid-ABI equivalence claim.

READY TO COMMIT exact owned files:
- docs/fleet/W45_NONLEAF_TRIAGE.md
- docs/fleet/status/w45-nonleaf-triage.md
- docs/fleet/outbox/w45-nonleaf-triage.md

Private evidence: build/w45-nonleaf-triage/run-wXtbjevl/.
Three additional seeded engine executions, serial nice 10 (two oracle, one
lifted). No production edits, git writes, installs, nested agents, aggregate
builds, or boots. First failed setup consumed no seeded execution. Prior
53-test result is inherited, not rerun or independently claimed here.

VERIFY (safe read-only commands for orchestrator):
```sh
nice -n 10 python3 -B build/w45-nonleaf-triage/run-wXtbjevl/verify.py
# PASS: frozen hashes; first write/GPR/PC divergence; x87 empty-tag reuse; loop/call counts; all three retained regimes
# Seeded executions by this lane: 3 (2 oracle + 1 lifted), serial nice 10; no new verdict promotion
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
git diff --check -- docs/fleet/W45_NONLEAF_TRIAGE.md docs/fleet/status/w45-nonleaf-triage.md docs/fleet/outbox/w45-nonleaf-triage.md
# exit 0, no output
```

NEXT: difftest/fp80 owner implements authored synthetic x87 return + four-byte
cleanup regression and explicit initial x87 state; then validates this body
with a proper object/callee contract. Details and uncertainty in full report.
