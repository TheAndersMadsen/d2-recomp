# w57-primary-terminal-repair

Status: implementation done; independent review pending; no primary activation.

READY TO COMMIT (root review/commit only):
- platform/host/game_primary.c
- platform/host/game_primary.h
- tests/astra_wave55/primary_adapter_test.c
- tests/astra_wave55/recipe.py
- docs/fleet/W57_PRIMARY_TERMINAL_REPAIR.md
- docs/fleet/status/w57-primary-terminal-repair.md
- docs/fleet/outbox/w57-primary-terminal-repair.md

Minimal production delta: exclusive arena authority transfer plus ownership bit;
release reuses checked arena destruction before discharging terminal ledger.
Failed destroy retains adapter/runtime/session/token. Borrowers cannot implicitly
destroy shared arenas. Actual joins and aggregate destruction authority remain
host obligations, never inferred from adapter completion or a caller boolean.
No address-space/runtime/runtime-session source changes; other work preserved.

Verify (all last exit 0):
```sh
nice -n 10 python3 tests/astra_wave55/recipe.py > build/w57-primary-terminal-repair/latest.log 2>&1
nice -n 10 python3 build/w57-primary-terminal-repair/verify_private.py > build/w57-primary-terminal-repair/private-latest.log 2>&1
nice -n 10 python3 tools/repo_guard.py tree
```
GCC/Clang/ASan+UBSan: 34 focused scenarios per lane, all 22 original retained.
Private original W56 witness: all three lanes clean, two failed destroys retained,
then successful cleanup with normal return and leak detection. Both LIVE_DRIFT=[].
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

Final evidence:
- build/w57-primary-terminal-repair/verify-phjerijt/
- build/w57-primary-terminal-repair/private-0wi2eq1a/

See W57_PRIMARY_TERMINAL_REPAIR.md for exact commands, hashes and boundaries.
No boots, aggregate builds, git writes, schedules, nested agents or integration.
