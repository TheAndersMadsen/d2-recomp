# w25-commit-inventory status

Current task: wave-25 commit inventory — exact reviewable commit groups for
root, built from READY TO COMMIT reports + read-only git status/diff + active
wave24/25 ownership. **No staging, no commits, no git writes.**

## Deliverable

- `docs/fleet/COMMIT_INVENTORY_W25.md` — 4 priority groups (identity
  validator, C++ headers, IOCP docs, save bundle), each with paths, current
  sha256, re-run verify commands + actual output, and conflicts (inherited
  hunks / ride-alongs / cross-owner dependencies). Plus a table of other live
  wave23/24 READY TO COMMIT claims, the active-owner exclusion list, a
  suggested staging order, and inventory limitations.

## Last verified results (this session, base 80c922e556af)

- `PYTHONDONTWRITEBYTECODE=1 python3 tests/test_apple_game_identity.py`
  → `Ran 30 tests in 1.310s` — OK
- `python3 tools/check_apple_game_identity.py --executable priv/game/1.14b/PC/Game.exe
  --manifest build/w23-apple-identity/real-203727/game-114b-identity.json
  --identity-header build/w23-apple-identity/real-203727/game_identity_114b.h`
  → OK, exit 0
- Header smoke (build/w25-commit-inventory/hdr-smoke-final/): C11 gcc
  compile+link+run of video_driver.h + seh_activation.h + apple_session.h
  → exit 0; g++ C++17 inclusion of all three + link against gcc-compiled
  seh_activation.o + run → exit 0
- IOCP fixtures vs current tree: `async_source_test` 522 checks 0 failures;
  `async_preflight_test` 320 checks 0 failures
- `nice -n 10 python3 build/w23-save-bundle/verify.py` → VERIFY: PASS,
  4 lanes × 81921 checks 0 failures, drift 0
- `python3 tools/repo_guard.py tree` → clean (0 violations)
- `git diff --check` on group files → clean
- Hash drift checks: IOCP-recorded winshim.c / kernel32_files_adapters.c /
  async_source_test.c hashes all still match the current tree

## READY TO COMMIT

- docs/fleet/COMMIT_INVENTORY_W25.md
- docs/fleet/status/w25-commit-inventory.md
- docs/fleet/outbox/w25-commit-inventory.md

(build/w25-commit-inventory/ is gitignored evidence; do not stage.)

Verify commands for the orchestrator:

- `python3 tools/repo_guard.py tree` (expect: clean)
- `test -f docs/fleet/COMMIT_INVENTORY_W25.md && echo present`
- Spot-check any hash in the inventory with `sha256sum <path>`

## Limitations

- Readiness claims re-verified where stated are **not acceptance**; root
  decides staging. Groups in the "other live" table quote owner evidence
  without re-running. No aggregates (`make poc test runtime`) run. Snapshot
  valid at base 80c922e556af; active Bink/address-space/Makefile/CI owners
  may drift after snapshot.
