# outbox — glm2-touch-cursor (wave 44)

FILES:
- runtime/include/d2r/touch_cursor.h — pure C11 touch→cursor mapping API:
  config (surface/viewport, contain/cover fit + pan, lift radius, drag
  threshold, hysteresis fraction, tap/hold windows, acceleration gain,
  invert flags, optional event sink), state struct, feed API
  (begin/move/end/cancel/tick), fit query, mode/position/place lifecycle.
- runtime/src/touch_cursor.c — implementation: integer-only (int32/int64,
  binary isqrt, no float, no clock reads), contain/cover letterbox math
  with half-open edge clamping, gesture state machine (TAP/DRAG_BEGIN/
  DRAGGING/DRAG_END/LIFT/HOLD/CANCEL/RELEASE), DIRECT vs VIRTUAL modes
  (persistent cursor + monotone piecewise acceleration + edge clamp),
  runtime mode switch with defined mid-drag behavior, 8-event ring +
  optional synchronous sink, dropped-event accounting. No globals,
  reentrant, no Apple/SDL includes, no dispatch/winshim/user32 edits.
- runtime/src/touch_cursor_test.c — 34,779 checks (auto-built by the
  Makefile wildcard): fit transforms at odd aspect ratios, gesture edge
  cases (threshold exactly hit, tap/lift/release boundaries, hold fires
  once, hysteresis restart vs band, drag kills hold), virtual-cursor
  acceleration exactness/monotonicity/clamping, mid-drag mode switches,
  cancel/reset, ring overflow, determinism (xorshift 4000-op scripts,
  both modes, callback vs polling), w41-shaped drag-pan → hover → tap to
  game pixel (548,352).
- docs/fleet/TOUCH_CURSOR.md — 90-line brief: API, both modes,
  determinism guarantees, SDL3 integration sketch (FINGER_* mapping,
  touchesCancel), PROPOSALS for input-lane wiring.
- docs/fleet/status/glm2-touch-cursor.md — this lane's status.
- artifacts: build/glm2-touch-cursor/ (draft iterations, both-compiler and
  sanitizer logs, make logs; gitignored).

VERIFY:
- make runtime → exit 0; tail shows
  "touch_cursor_test: 34779 checks, 0 failures" + "PASS runtime/touch_cursor";
  every other runtime module still passes (aggregate exit 0).
- Both compilers, direct runs (draft dir, before promotion):
  gcc/clang -std=c11 -O0 -g -Wall -Wextra -Werror → both print
  "touch_cursor_test: 34779 checks, 0 failures", exit 0 each.
- ASan/UBSan lane: -fsanitize=address,undefined -fno-sanitize-recover=all
  + ASAN_OPTIONS=detect_leaks=1 → "34779 checks, 0 failures", exit 0.
- make poc test → exit 0 ("Ran 24 tests ... OK" tail).
- python3 tools/repo_guard.py tree → "repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)".

STATUS: done (mapping layer + tests + docs). Not claimed: no device run,
no SDL3/production wiring, single-finger scope, untested acceleration feel.

PROPOSALS:
1. platform/apple/apple_input_sdl.c + apple_user32_input.c (input lanes):
   instantiate one d2r_touch_cursor (VIRTUAL mode) and translate its
   events into wave11 `d2r_u32_host_virtual_pointer` snapshots —
   CURSOR/DRAGGING → pointer move (+MK_LBUTTON while dragging), TAP →
   down+up, HOLD → down without up (attack hold), DRAG_END/CANCEL →
   release — so touches and boot runs share one cursor pipeline.
2. platform/apple/app_main.c (PUSHED host): d2r_touch_cursor_tick from
   SDL_AppIterate with a monotonic ms; d2r_touch_cancel on focus loss /
   WILL_ENTER_BACKGROUND before input cancellation.
3. docs/platform/apple.md (owner): document the touch-cursor seam once
   adopted; it composes with apple_controls primary-finger ownership.

NEXT: on adoption of PROPOSAL 1, build the event→pointer translator plus a
synthetic end-to-end fixture (finger sequence → touch_cursor → virtual
pointer batch → shim queue) asserting the w41 hover/tap shape arrives as
the WM_MOUSEMOVE/WM_LBUTTONDOWN stream the boot runs already consume.

Blocking: no.
