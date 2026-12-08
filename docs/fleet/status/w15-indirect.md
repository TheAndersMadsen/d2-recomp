# w15-indirect — wave 15

State: DONE, bounded recovery/current-coverage task. Stopped after handoff.

Recovered facts-only seed metadata, preserved the historical known46 proof and
added a fixed-set coverage check. Frozen canonical dispatch covers 0/46; archive
has 0/46 defined target symbols. Historical private integration covers 46/46 and
matches seed/decode provenance hashes. No completeness or execution inference.
Historical targets.toml/reviewed.toml are unchanged, including complete=false.

Evidence snapshot: `build/w15-indirect/audit-9lwzc4p7/`. Inputs copied with
source-before/copy/source-after SHA256 equality; full hashes in inputs.json,
known46.toml, current_coverage.toml and outbox. Final input drift=0; source drift=0.
Only Python/facts/docs changed. No C, compiler, installs, Ghidra, new census,
relift or boot. Broad make poc/test/runtime was not repeated: this task is bounded
and world/build owners control canonical work and aggregate gates respectively.
No claim that their current concurrently edited sources pass aggregate gates.

## READY TO COMMIT

New/modified files (eight):
- tools/recomp/indirect_targets.py
- tools/recomp/test_indirect_targets.py
- metadata/indirect/seeds.jsonl
- metadata/indirect/known46.toml
- metadata/indirect/current_coverage.toml
- docs/reversing/INDIRECT.md
- docs/fleet/status/w15-indirect.md
- docs/fleet/outbox/w15-indirect.md

Preserved inherited dependency files (unchanged; currently untracked, include
with the package if not already integrated):
- metadata/indirect/reviewed.toml
- metadata/indirect/targets.toml

Root alone stages/commits. Private decoded.jsonl and snapshot contents must stay
ignored. The historical proof does not depend on publishing proprietary code.

Verify commands and actual output:

```sh
nice -n 10 python3 tools/recomp/test_indirect_targets.py
# Ran 32 tests in 0.079s
# OK
nice -n 10 python3 build/w15-indirect/audit-9lwzc4p7/tools/recomp/test_indirect_targets.py
# Ran 32 tests in 0.079s
# OK
nice -n 10 nm -g --defined-only build/w15-indirect/audit-9lwzc4p7/build/game/libgame114b.a > build/w15-indirect/audit-9lwzc4p7/archive-symbols.txt
nice -n 10 python3 build/w15-indirect/audit-9lwzc4p7/verify.py
# known46 private dispatch=46/46; seed/decode provenance hashes match
# canonical dispatch=0/46; missing=46; complete=false
# canonical archive defined known-target symbols=0/46
# input drift=0; frozen source drift=0
nice -n 10 python3 tools/recomp/indirect_targets.py --check-known metadata/indirect/known46.toml --dispatch build/w15-indirect/audit-9lwzc4p7/build/game/src/targets.c --report build/w15-indirect/audit-9lwzc4p7/build/game/build_report.json --out build/w15-indirect/audit-9lwzc4p7/cli-recheck
# known=46 covered=0 missing=46 complete=false
python3 tools/repo_guard.py tree
# repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

PROPOSALS: World owner alone decides supplement integration if an executed path
requires it. Outbox includes all grouped missing-target diagnostics and hashes.
NEXT: Address the concrete world-entry blocker; no waiting on peers or automatic
supplement promotion. No gameplay, Apple or determinism claim.
