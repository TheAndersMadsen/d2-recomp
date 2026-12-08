# w25-save-boundaries

STATUS: done — authored boundary regression passes all four focused lanes.

READY TO COMMIT (exact paths):
- tests/astra_wave25/save_boundary_test.c
- docs/fleet/SAVE_BOUNDARY_RESULTS.md
- docs/fleet/status/w25-save-boundaries.md
- docs/fleet/outbox/w25-save-boundaries.md

VERIFY (executed):
```sh
python3 build/w25-save-boundaries/verify.py
python3 tools/repo_guard.py tree
```
GCC plain, GCC ASan/UBSan, Clang plain, Clang ASan/UBSan each:
```text
save_boundary: 1024 bytes, 259 body prefixes, 1728 parses, 1643 partial failures cleaned, 6126 checks, 0 failures
```
```text
frozen input drift: 0
live input drift: 0
VERIFY: PASS (GCC/Clang plain + ASan/UBSan)
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
Evidence: build/w25-save-boundaries/run-maofyiar/verify-cqivqhnm/verify.log.
Promotion byte equality PASS; four frozen runtime/header hashes and a standalone
clean-checkout reproduction command are in SAVE_BOUNDARY_RESULTS.md. Root should
rerun that focused recipe or the retained runner; no aggregate is needed here.

All container parents/children, body truncation, item/container tags, unknown
children, declared-count limits, checksum/length/trailer controls use public APIs.
Failures return error codes and remain freeable; existing partial-allocation
contract is preserved. Repeated cleanup clears all owned roots/counts. No runtime
defect demonstrated; no runtime correction proposed. Manual coverage until owner
registers it. No real-save compatibility, recursive socket topology, allocation
failure, maximum valid lists, giant buffer or initial-save claim. No bundle or
aggregate rerun. Runtime/canonical inputs read-only; inherited dirt preserved.

NEXT: build owner optionally registers this standalone authored test; separate
consented real-save validation remains future work. No git writes or installs.
