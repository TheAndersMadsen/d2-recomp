# w40-user32-exit — done, READY TO COMMIT

Implemented bounded opt-in USER32 callback stop propagation and terminal
partial-destruction quarantine. Production import registration stays gated;
no live activation or whole-session/gameplay completion claim.

READY TO COMMIT (root only; retain inherited edits in user32shim.c):
- runtime/src/user32_adapters.c
- runtime/src/user32shim.c
- tests/astra_wave40/user32_cooperative_exit_test.c
- docs/fleet/USER32_COOPERATIVE_EXIT.md
- docs/fleet/status/w40-user32-exit.md
- docs/fleet/outbox/w40-user32-exit.md

VERIFY: `python3 build/w40-user32-exit/verify.py` exited 0; frozen-d9d363bw.
Sequential nice-10 GCC and Clang: both new fixture PASS (11 normal, 11 stop,
11 legacy, nested ShowWindow/DestroyWindow, mutex/depth recovery); both shim
legacy tests all checks passed; both adapter legacy tests all 2288 checks passed.
`DRIFT: []`. Exact compiler commands/output and SHA-256 manifest are retained
in that run. Portable fresh focused command is in USER32_COOPERATIVE_EXIT.md.
`python3 tools/repo_guard.py tree`: clean, 0 violations.
`git diff --check -- runtime/src/user32_adapters.c runtime/src/user32shim.c`:
exit 0, no output. No aggregates, git writes, canonical rebuild or private input.

NEXT: root review and focused registration, then separately review production
capability declaration/session ownership. No core/header edits by this owner.

Final handoff recheck: `SNAPSHOT INTEGRITY: PASS`; live source drift is
`runtime/include/d2r/crt_native.h` only (concurrent CRT owner edit after the
accepted run). This header is in the broad header snapshot but is not included
by the USER32 test closure. Acceptance remains bound to frozen-d9d363bw.
