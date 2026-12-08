# win-ui status — wave 11 terminal handoff

STATUS: partial mission; bounded virtual-input package complete. No child agents,
commits/staging, Apple edits, boot_probe edits or boot runs. Predecessor outbox
was absent. Inherited uncommitted work was inspected and preserved.

Implemented reusable guest-coordinate virtual pointer/key snapshots with atomic
queue admission, cancellation/release retry, modifier-consistent mouse wParam,
and optional async-state backend callback. Existing peek/cursor callbacks and
NULL async fallback retained. Source/ABI consumers must recompile; positional
backend initializers need trailing NULL (owned shim test updated).

Verification (frozen build/win-ui-wave11/input-1):
`sh build/win-ui-wave11/input-1/verify.sh`
GCC: user32_host_input_test: 4625 checks passed
GCC: user32shim_test: all checks passed
Clang: user32_host_input_test: 4625 checks passed
Clang: user32shim_test: all checks passed
Both compiled serially with nice -n 10, C11 -O0 -g -Wall -Wextra -Werror;
input suite additionally -pedantic. Full output: verify.log in same directory.
`python3 tools/repo_guard.py tree`
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
Owned diff whitespace check: clean.

Frozen dependency drift before publication: runtime/include/d2r/cpu.h changed
by its owner. No owned source drift. source-sha256.json records original inputs;
published-sha256.json records six published C/header/test hashes. Results prove
the frozen snapshot, not a fleet-wide live-tree gate. Root must run final frozen
integration checks against accepted dependencies. No broad tests during peers'
edits; make poc test runtime deferred to root. No Apple SDK/device, gameplay,
menu injection or determinism claims from these synthetic tests.

Limitations: virtual and physical sources must not independently hold the same
key/button. Virtual scan code is zero; no typematic repeat or async low-bit
pressed latch. Cancel retries require continued service and guest draining.
No reusable game-session API or synchronized main-thread frame transfer was
inherited or implemented. host_main remains the worker-rendered demo; GDI bridge
metadata snapshot does not protect guest pixels. Apple real-game launch remains
blocked; the proposed checkpoint must run outside runtime locks, with all guest
threads participating. Exact ready input hooks and source list are in outbox.

Next concrete step: add a bounded synchronized CPU-frame handoff captured on the
guest thread after GDI present, drained into SDL on main; test frame ownership
and shutdown, then coordinate a boot-owned reusable game initializer/session and
outside-lock checkpoint hook with apple-shell. Do not park from a USER32 backend
callback or claim the current demo is an iOS host.

Preserved predecessor findings (not newly verified this wave): WndProc 0x4F70E0
returns 0 while 0x7CD664 is zero; set at 0x4F65AC before CreateWindowExA;
optional override 0x7CD660; WM_CLOSE sets 0x7CD67C; Storm dispatcher 0x41C240
uses SMSG handlers. USER32 import set lacks PostMessageA/SetCursor/ClipCursor/
BeginPaint/ValidateRect; GDI presents via StretchBlt(SRCCOPY) of 8bpp DIB.
Predecessor per-thread queue/cross-thread SendMessage/lifecycle rework remained
unpublished; none is claimed complete here.

## READY TO COMMIT

Exact files:
- runtime/include/d2r/user32shim.h
- runtime/src/user32shim.c
- runtime/src/user32shim_test.c
- platform/host/user32_host_input.h
- platform/host/user32_host_input.c
- tests/claude_wave4/user32_host_input_test.c
- docs/platform/USER32_INPUT.md
- docs/fleet/status/win-ui.md
- docs/fleet/outbox/win-ui.md

Commands (from repository root; frozen reproduction):
```sh
sh build/win-ui-wave11/input-1/verify.sh
python3 tools/repo_guard.py tree
git diff --check -- runtime/include/d2r/user32shim.h runtime/src/user32shim.c runtime/src/user32shim_test.c platform/host/user32_host_input.h platform/host/user32_host_input.c tests/claude_wave4/user32_host_input_test.c docs/platform/USER32_INPUT.md
```
