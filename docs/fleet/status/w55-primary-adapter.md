# w55-primary-adapter — READY TO COMMIT

Task complete for the ordinary-outcome production adapter and authored proof.
Terminal arena rollback recovery remains a precise cross-owner proposal; no boot
or arbitrary lifted-body certification is claimed. See W55_PRIMARY_ADAPTER.md.

Exact files (all new; no existing runtime/session/CPU/dispatch/Apple edits):
- platform/host/game_primary.c
- platform/host/game_primary.h
- tests/astra_wave55/primary_adapter_test.c
- tests/astra_wave55/recipe.py
- docs/fleet/W55_PRIMARY_ADAPTER.md
- docs/fleet/status/w55-primary-adapter.md
- docs/fleet/outbox/w55-primary-adapter.md

Verify:
`nice -n 10 python3 tests/astra_wave55/recipe.py`
GCC, Clang, Clang ASan/UBSan sequential focused lanes exit 0; 22 scenarios each.
Final frozen run: build/w55-primary-adapter/verify-vdpoafrv/
INPUTS_SHA256=b73a7913a401dc9829bbf2a6ab57f3d4ecfca970d8611d7d595e3c02b83748e3
LIVE_DRIFT=[]
`nice -n 10 python3 tools/repo_guard.py tree`
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
Scoped whitespace check passes. Root should review/commit only the exact list.
No git writes, boot, aggregate, schedules or agents. Private failed development
runs are retained; the final frozen run above is authoritative.
