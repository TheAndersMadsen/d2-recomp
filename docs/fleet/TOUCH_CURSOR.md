# Touch → cursor mapping (`runtime/{include/d2r,src}/touch_cursor.{h,c}`)

Pure C11 module turning raw single-finger contacts into the stable
game-cursor stream the synthesized-mouse pipeline expects (movement clicks,
hover, attack holds — docs/fleet/outbox/w41-targeted-gameplay.md). No SDL,
no Apple APIs, no float, no globals: the SDL3 host shell calls in, the rest
stays host-agnostic and unit-testable on Linux.

## API

- Config (per call, validated every time): `d2r_touch_cursor_config` —
  surface w/h, viewport w/h, fit (`CONTAIN`/`COVER` + pan), `lift_radius_px`,
  `drag_threshold_px`, hysteresis fraction (`num/den`), `tap_max_ms`,
  `hold_ms`, acceleration (gain `accel_num/den` ≥ 1/1 above
  `accel_threshold_px`), `invert_x/y`, optional `event_cb` sink;
  `d2r_touch_cursor_default_config()` = sane defaults over a geometry.
- State `d2r_touch_cursor`: `init` (factory, DIRECT), `reset` (clears
  contact, keeps mode), `set_mode` (runtime-switchable, defined
  mid-contact), `place` (park virtual cursor; idle only), `position`,
  `phase` (IDLE/ACTIVE/DRAG); cursor x/y and `dropped_events` are public.
- Feed: `d2r_touch_begin/move/end(st, cfg, x, y, ms)`, `d2r_touch_cancel`
  (SDL FINGER_CANCELED), `d2r_touch_cursor_tick` (frame pump so a still
  finger HOLDs). Phase-mismatched calls are accepted no-ops; only NULL or
  invalid configs reject; coordinates are surface px, inverted/clamped.
- Output: 8-slot event ring (`d2r_touch_cursor_poll`) and/or the `event_cb`
  sink (use one); events carry absolute cursor x/y, drag dx/dy, ms; types:
  CURSOR, TAP, DRAG_BEGIN, DRAGGING, DRAG_END, LIFT, HOLD, CANCEL, RELEASE;
  overflow drops newest and counts `dropped_events`, never blocks.

## The two modes (runtime-switchable)

- **DIRECT**: cursor = touch point through the fit transform; letterbox-bar
  touches clamp to the nearest game edge; begin jumps the cursor.
- **VIRTUAL**: persistent cursor (place at boot); contacts move it
  relatively (no jump to the finger). Per-move displacement d gains
  `accel_num/den` above `accel_threshold_px` (piecewise linear, monotone),
  then edge-clamps. TAP/LIFT report the cursor position, not the finger.
- `set_mode` mid-drag emits DRAG_END (old-mode displacement), re-anchors the
  contact at the current touch point, keeps `hold_fired` sticky.

## Gesture rules (distances measured from the transformed begin point)

DRAG at ≥ threshold (inclusive; crossing move = drag move zero); TAP =
non-drag end within `tap_max_ms`; LIFT = non-drag end within
`lift_radius_px`; RELEASE otherwise (needs lift < threshold); HOLD after
`hold_ms` at rest — moves within `hysteresis × threshold` restart the timer
(at-rest jitter), moves in the band beyond it neither restart nor cancel, a
threshold crossing becomes a drag and kills the pending hold; fires once
per contact.

## Determinism guarantees

int32/int64 only, C99 truncation, binary integer sqrt; ms timestamps are
injected (wrap-safe `uint32` subtraction), never read from a clock; no
globals/allocation/IO; config+state per call → reentrant. Same (config,
input sequence) → same event stream, cursor trace, counters, on any
compiler/platform; caps (dims ≤ 2^20 px, accel ≤ 4096) keep int64 safe.

## SDL3 integration sketch (host-shell owner's call site)

`FINGER_DOWN` → surface px → `begin`; `FINGER_MOTION` → `move` plus per-frame
`tick`; `FINGER_UP` → `end`; `FINGER_CANCELED`/focus loss/background →
`cancel` (+ `reset` if the view goes away). Resize: rebuild the config and
keep feeding — the per-call config makes mid-contact geometry changes legal;
the transform clamps into the new viewport. Drain after each event:
CURSOR/DRAGGING → pointer snapshot (x,y) with MK_LBUTTON while dragging;
TAP → down+up at (x,y); HOLD → down without up (attack hold, released by
DRAG_END/CANCEL); other end events → release.

## Verification (2026-10-08, this host)

`make runtime` exit 0: `touch_cursor_test: 34779 checks, 0 failures` /
`PASS runtime/touch_cursor`, all other modules still pass; identical under
gcc and clang `-Wall -Wextra -Werror`, plus an ASan/UBSan/leak lane; `make
poc test` exit 0; `tools/repo_guard.py tree` clean. Coverage: fit math at
odd aspect ratios, threshold/tap/lift/hold edges, acceleration exactness +
monotonicity + clamping, mid-drag mode switches, ring overflow, cancel/
reset, determinism (4000-op xorshift scripts × both modes × callback vs
polling), and a w41-shaped drag-pan → hover → tap landing on (548,352).

## PROPOSALS (input lanes own these files; nothing wired by this lane)

1. `platform/apple/apple_input_sdl.c` + `apple_user32_input.c`: run one
   `d2r_touch_cursor` (VIRTUAL) beside the controls sink and forward the
   translated snapshots through the wave11 `d2r_u32_host_virtual_pointer`
   path, so touches and boot runs share one cursor pipeline.
2. `platform/apple/app_main.c` (PUSHED host): `d2r_touch_cursor_tick` from
   `SDL_AppIterate`; `d2r_touch_cancel` on lifecycle/focus events.
3. `docs/platform/apple.md`: note the touch-cursor seam once wired (it
   composes with `apple_controls` ownership, does not replace it).
