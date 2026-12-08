# w28-inventory-refresh status

Current task: wave-28 read-only refresh of the W25 commit inventory plus the
two new groups (initial save inspector, public checker fail-closed fix).
**No staging, no commits, no git writes, no suites/compilers re-run** (root
already verified the 81921 suite and multi-compiler runs per brief).

## Deliverable

- `docs/fleet/COMMIT_INVENTORY_W28.md` — six minimal independent
  committable groups with exact paths + current sha256: the four W25
  priority groups (identity validator, C++ headers, IOCP docs, save bundle)
  refreshed, plus w24-initial-save (inspector) and w25-cpp-fail-closed
  (checker fix). Evidence labelled ROOT-VERIFIED / AGGREGATE (root
  dashboard) / OWNER (terminal) / THIS-REFRESH (hash-only checks run here).
  Active-owner exclusion map (boot registry, build rules, input fix, CMake,
  memory, Bink lineages) and per-group prerequisite untracked references.

## Last verified results (base 80c922e556af, 2026-10-07T19:14Z)

- **Zero drift**: all 10 W25-group content files byte-identical to
  `COMMIT_INVENTORY_W25.md` hashes; all 11 doc-recorded dependency hashes
  (IOCP pins, bundle tables/d2s core, checker frozen pins) match the live
  tree.
- video_driver.h diff still exactly the 48-line scoped D2R_RESTRICT change;
  KERNEL32_FILES.md still the same 4 hunks (3 inherited + 1 scoped).
- `python3 tools/repo_guard.py tree` → clean, 0 violations.
- `git diff --check` on group docs → clean.
- Registration: `test_apple_game_identity.py` → REGISTERED
  [test-apple-identity] ci=yes, 0 gaps (W25 pending note resolved; lane in
  dirty Makefile owned by w26-build-finish lineage).
  `d2s_initial_test.c` → UNREGISTERED ci=no, 1 gap (expected; root asked
  build owner to register it in root-initial-save-acceptance.md).
- Key new finding: checker fail-closed semantics make group 6 red at any
  revision lacking the required impl sources (d2s_itemdb.c, d2s.c,
  seh_activation.c, apple_session 15-file closure — none in any READY
  group); only apple_resources is optional/SKIP. Group 6 also OWNER-claim
  only (no root re-run record found).

## READY TO COMMIT

- docs/fleet/COMMIT_INVENTORY_W28.md
- docs/fleet/status/w28-inventory-refresh.md
- docs/fleet/outbox/w28-inventory-refresh.md

Verify commands for the orchestrator:

- `python3 tools/repo_guard.py tree` (expect: clean, 0 violations)
- `test -f docs/fleet/COMMIT_INVENTORY_W28.md && echo present`
- Spot-check any hash in the inventory with `sha256sum <path>` (expect exact
  match; re-hash before staging if the owner reported new edits after
  2026-10-07T19:14Z)

## Limitations

- Read-only snapshot: no suites, compilers, checker runs, or game-binary
  diffs; readiness claims are owner/root records + hash freshness, **not
  acceptance** — root decides staging and order.
- Tree under active concurrent edit (351 dirty paths at snapshot, moving);
  re-hash immediately before `git add`.
