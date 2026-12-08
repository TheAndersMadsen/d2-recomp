# status — glm2-touch-cursor (wave 44)

Date: 2026-10-08. Lane: deterministic, unit-testable touch → cursor mapping
for iPhone/iPad hosts, shaped for the synthesized-mouse pipeline the boot
runs drive. Pure C11; no Apple APIs, no SDL, no boot, no wiring into
dispatch/winshim/user32 production sources.

## Done

- `runtime/include/d2r/touch_cursor.h` + `runtime/src/touch_cursor.c` —
  feed API (`d2r_touch_begin/move/end/cancel` + frame `tick`), contain/
  cover fit transform with pan offsets (rational integer math, half-open
  letterbox edges clamp like `d2r_host_map_pointer`), gesture classifier
  (TAP / DRAG_BEGIN / DRAGGING / DRAG_END / LIFT / HOLD / CANCEL / RELEASE)
  with inclusive drag threshold, tap window, lift radius, and a hysteresis
  fraction that controls hold-timer restart vs frozen drift; two modes —
  DIRECT (cursor = touch point) and VIRTUAL (persistent cursor, per-move
  acceleration gain, edge clamping) — runtime-switchable with defined
  mid-drag behavior; 8-slot event ring plus optional synchronous sink;
  int32/int64-only math, binary integer sqrt, injected ms timestamps,
  no globals, reentrant, host-testable.
- `runtime/src/touch_cursor_test.c` — 34,779 checks: fit math at odd
  aspect ratios (corners, bars, pan, degenerate cover==contain, overflow
  rejection), inversion/clamping, duplicate-begin and idle-call no-ops,
  threshold/tap/lift/release boundaries (exactly-at-threshold drags,
  inclusive lift radius, tap window edge), hold semantics (fires once,
  jitter restart inside hysteresis, band drift, drag kills pending hold),
  virtual acceleration exact 2x above threshold + monotonicity sweeps +
  corner clamping, mid-drag and mid-ACTIVE mode switches, cancel paths,
  ring overflow accounting, determinism (two 4000-op xorshift scripts ×
  both modes, callback vs polling capture, divergent seeds), and a
  w41-shaped drag-pan → hover → attack-tap landing exactly on game pixel
  (548,352) in both modes.
- `docs/fleet/TOUCH_CURSOR.md` — 90-line API/modes/determinism brief with
  the SDL3 integration sketch and three wiring PROPOSALS for input lanes.

## Verification

`make runtime` exit 0 (`PASS runtime/touch_cursor`, 34779 checks /
0 failures; all other runtime modules still pass); same test compiled and
passed under gcc and clang `-Wall -Wextra -Werror`, plus an ASan/UBSan/
leak-clean lane; `make poc test` exit 0; `python3 tools/repo_guard.py tree`
clean. The test entered the shared build only after both-compiler
 `-Werror` runs were green (drafted under `build/glm2-touch-cursor/`).

## Not done / honest limits

- No device, no SDL3 host wiring, no real-game run: this is the mapping
  layer only; `event_cb`/poll outputs still need a translator to
  `d2r_u32_host_virtual_pointer` snapshots (proposed, not implemented).
- Single-finger: multi-touch arbitration stays with `apple_controls`
  primary-finger ownership; this module classifies one contact at a time.
- Acceleration is a one-knee piecewise curve, not a tuned feel; gains and
  thresholds need device playtesting before any default is trusted.

## Next

If the input lanes adopt PROPOSAL 1, the highest-value follow-up is the
event→pointer translator (`apple_user32_input.c` side) plus a synthetic
end-to-end test: finger event sequence → touch_cursor → virtual-pointer
batch → shim queue, asserting the w41 hover/tap shape arrives as
WM_MOUSEMOVE/WM_LBUTTONDOWN messages the boot runs already consume.
