# SDL3 input → USER32 backend (`platform/host/user32_host_input.{h,c}`)

Status: **implemented and synthetically tested; not wired into any executable.**
Nothing in this module has driven the real game, a real window or a real
display; no gameplay claim is made. The tests feed hand-built `SDL_Event`
structs and run the real `runtime/src/user32shim.c` with a fake guest WndProc.

The module is the missing seam between SDL3 and the shim's
`d2r_user32_backend` table (`runtime/include/d2r/user32shim.h`). It translates
SDL events into the Win32-shaped `d2r_host_msg` (identical layout to
`d2r_user32_msg`, checked by `_Static_assert`), owns the guest-visible message
ring, and implements every backend callback that does not need SDL on the guest
thread.

## 1. Thread roles and event ownership

| Role | Owns | Calls into this module |
|---|---|---|
| **Event/main thread** | SDL: window, event queue, cursor, clipboard, message boxes | `d2r_u32_host_pump`, `_service`, `_handle_sdl_event`, `_set_view` |
| **Guest thread** | The lifted Win32 message loop | only the installed backend callbacks (via `PeekMessageA`, `GetMessageA`, `SetCursorPos`, …) |

The guest thread **never calls SDL**. Backend callbacks either read/modify the
mutex-guarded ring and a few cached values, or queue a *request* (title, size,
cursor visibility, pointer warp, message box). The main thread applies those
requests in `d2r_u32_host_service()` through the optional
`d2r_u32_host_services` callbacks (`set_title`, `set_game_size`, `show_cursor`,
`warp_pointer`, `message_box`, `text_input`, `toggle_fullscreen`), so each SDL
call still happens on the thread SDL requires.

**Locks.** Two internal mutexes:

| Lock | Guards | Taken by |
|---|---|---|
| `ev_lock` | event-side state: held keys, held-back key-down, buttons, focus flag | `handle_sdl_event()`/`pump()` translation, and the flushes at the top of `service()` |
| `lock` | ring, cursor, view, stats, guest→main request slots | everything, briefly |

Order: shim lock → `lock` (guest thread) and `ev_lock` → `lock` (event side);
the event side never takes the shim lock. **No services callback, guest
callback or SDL call (other than the condition waits) runs with either lock
held.** Translation queues `toggle_fullscreen` requests under `ev_lock`;
`service()` drains them and invokes callbacks after releasing the lock.
The owner runs `service()`/`pump()`/`destroy()` on the SDL main thread, so
worker-delivered events never invoke the fullscreen callback directly.
Cursor-based focus and pending button releases build both lParam and pt
from one snapshot under `lock`, including during guest cursor writes.

In PUSHED mode SDL documents that `SDL_AppEvent` may run concurrently with
`SDL_AppIterate` for events pushed from other threads (SDL3 `SDL_main.h`);
`ev_lock` makes that safe for this module. That is the only concurrency
claim: `service()` itself must still run on one thread at a time (the SDL
main thread), and the services you supply must be safe on the thread that
calls them.

### Who polls SDL — exactly one party

Set `d2r_u32_host_config.events` once at create time:

| Mode | Use when | Loop shape |
|---|---|---|
| `D2R_U32_HOST_EVENTS_POLLED` | `main()`-style host (`host_main.c`, `asset_view.c`) | `d2r_u32_host_set_view(); d2r_u32_host_pump();` per iteration — `pump()` runs `service()` then drains `SDL_PollEvent` |
| `D2R_U32_HOST_EVENTS_PUSHED` | `SDL_MAIN_USE_CALLBACKS` (Apple shell, `platform/apple/app_main.c`) | `SDL_AppEvent` → `d2r_u32_host_handle_sdl_event(h, event)`; `SDL_AppIterate` → `d2r_u32_host_service(h)` and `set_view` |

SDL delivers events to `SDL_AppEvent` itself; calling `SDL_PollEvent` as well
would steal or reorder them. The module enforces this rather than trusting
convention:

- `pump()` in PUSHED mode never polls; it still services requests and bumps
  `stats.refused_polls`.
- `handle_sdl_event()` in POLLED mode returns `-1` and bumps
  `stats.refused_events`, so an event cannot be translated twice.

(Tested against the real SDL queue: a pushed `KEY_DOWN` stays in SDL's queue
after a PUSHED `pump()`, and is consumed by a POLLED `pump()`.)

`d2r_u32_host` **replaces** `sdl_input.c`'s `d2r_host_input_pump()` on the
guest-facing path; do not run both against the same SDL queue. It still links
`sdl_input.c` for the pure helpers (`d2r_host_vk_from_keycode`, scan/lParam
packing, `d2r_host_fit_view`, `d2r_host_map_pointer`, UTF-8) so encodings stay
identical to `host_input_test.c`'s 5304 checks. `host_main`'s WM_QUIT-after-
close behaviour is reproduced by `post_quit_after_close` (default 1); extra host
messages go in with `d2r_u32_host_post()`.

## 2. Install order

```c
d2r_u32_host *h = d2r_u32_host_create(&cfg, &services);
d2r_u32_host_set_view(h, &view);      /* before guest code asks for geometry */
d2r_u32_host_install(h);              /* d2r_user32_set_backend(table bound to h) */
/* ...then start guest threads / the main-window message loop */
d2r_u32_host_uninstall(h);            /* only after the guest loop is idle */
d2r_u32_host_destroy(h);
```

`d2r_user32_set_backend` copies the table, so `h` must outlive the install, and
installation belongs to the frozen process setup (header: "install/reset only
while the message pump is idle"). This module does not register any guest
import or ABI — it is the host side of the existing `d2r_user32_backend`
surface only; coverage of the guest import registry is a separate task.
`d2r_user32_set_mode` (game resolution) is still the video layer's call.

## 3. Translation rules

All keyboard state is tracked **per physical scancode** from the event stream
(not polled from SDL), which is what makes held keys reproducible.

**Keys.** VK from `d2r_host_vk_from_keycode` (unmapped keys are dropped and
counted); lParam from `d2r_host_key_lparam` with the previous-down bit taken
from the tracked state (not SDL's `repeat`). Alt context bit 29 is set while
either Alt is held. `WM_SYSKEYDOWN/UP` is used while Alt is held, for the Alt
key itself, and for F10 (the Win32 rules). Each key-up reuses the scan/extended
bits recorded at its key-down. A key-up with no tracked key-down is dropped
(`orphan_key_ups`). Host-owned combos are swallowed with their key-up:
Alt+Enter (`toggle_fullscreen`, once per press — auto-repeat does not
re-toggle), Alt+F4 and Ctrl+Alt+Q (`WM_CLOSE`).

**Press ownership.** A physical press belongs wholly to the host or wholly to
the guest, decided at its first key-down:

- Enter/F4/Q pressed **before** Alt (their key-down already reached the guest)
  are never swallowed: their Alt-held repeats arrive as `WM_SYSKEYDOWN` and
  their up as `WM_SYSKEYUP`, so the guest never sees a stuck key and no
  fullscreen/close fires.
- A swallowed combo key stays swallowed until its own up, even if Alt is
  released first and the key keeps auto-repeating: none of its messages
  reach the guest.
- Focus loss releases guest-owned keys (posting their ups) and silently
  forgets swallowed ones (the guest never saw them).

**Held-key sequencing.** Order is exactly SDL's. Overlapping holds produce
down(A) down(B) up(A) up(B) with each message carrying its own scan. Losing
the window (`WINDOW_FOCUS_LOST`, `WILL_ENTER_BACKGROUND`) releases everything
still held *before* announcing deactivation: non-Alt keys first (so their
context bit is still right), then Alt, then mouse buttons, then
`WM_ACTIVATE(WA_INACTIVE)` and `WM_KILLFOCUS`. The shim's `GetKeyState` table
therefore cannot stick down. Regain posts `WM_ACTIVATE(WA_ACTIVE)` +
`WM_SETFOCUS`. The window is assumed active at creation (the shim announces
activation itself on `ShowWindow`), so an initial duplicate "gained" is a no-op.
SDL's own key-ups after a focus loss arrive as orphans and are dropped.
If the 512-slot ring is full, releases are never lost: the key/button stays
logically held and the up is retried by the next event or `service()`
(tested).

**Pointer.** Window coordinates map through the published letterbox view to
game pixels (`d2r_host_map_pointer`, clamped to the game rect like a Win32
client edge); `lParam` = LOWORD x/HIWORD y, `pt_x/pt_y` = game pixels.
`MK_*` wParam flags come from tracked buttons and tracked Shift/Ctrl; a button
message's own bit is set on down and clear on up. A button-down on the
letterbox bars is host chrome: it and its up are not forwarded
(`outside_clicks`). Consecutive `WM_MOUSEMOVE` coalesce into the queued one
(`coalesced`). Wheel: 120 per notch (`integer_y`), positive away from the user,
**client (game) coordinates in lParam, not screen** (same deviation as
`HOST.md`). X1/X2 buttons, touch and gamepad are not forwarded.

**Text.** `D2R_U32_HOST_TEXT_SYNTH` (default) ignores SDL text events: the
shim's `TranslateMessage` synthesizes `WM_CHAR` with its documented US-layout
approximation. `D2R_U32_HOST_TEXT_HOST` turns SDL text into ANSI `WM_CHAR`
(`WM_SYSCHAR` while Alt without Ctrl is held) converted to Windows-1252;
codepoints not representable are dropped (`dropped_chars`) rather than sent as
a wrong byte, and C0/DEL come from key messages, not text. `lParam` repeats the
last key-down's. To avoid the shim also synthesizing a second character, a
text-capable key-down (letters, digits, space, numpad, OEM keys, no Ctrl) is
held back until the next event and posted **atomically with its WM_CHARs**;
any other event, or `service()`/end of a polled drain, releases it alone. One
text event yields at most 48 messages (the held-back key-down counts as one);
characters beyond that are **dropped and counted** in `dropped_chars`, never
silently cut. The
shim's own dedupe (a `WM_CHAR` immediately behind the key-down) then sees them
adjacent; the end-to-end test proves exactly one character per key in both
modes. HOST mode asks the platform to enable SDL text input via
`services.text_input` on the first `service()`.

## 4. Backend callbacks

| Callback | Behavior |
|---|---|
| `peek_message` / `wait_message` | ring peek/pop; wait uses a condition variable (wakes on post, not a 1 ms poll) |
| `set_window_title`, `set_window_size`, `show_cursor` | cached; latest value applied by `service()` through services |
| `get_client_size` | the size the guest last requested (`CreateWindowEx`/`SetWindowPos` client size), else the view's game size, else 0 so the shim falls back to its own frame math |
| `set_cursor_pos` / `get_cursor_pos` | game coordinates; `SetCursorPos` becomes a window-pixel `warp_pointer` (pixel centre, via `d2r_u32_host_game_to_window`) on the main thread; `GetCursorPos` reports the last mapped game position |
| `message_box` | handed to the main thread and waited on; installed only if `services.message_box` is set (else the shim answers IDOK). `message_box_timeout_ms`: 0 waits until serviced; a timeout before the box starts cancels it and returns 0 |
| `clipboard_set/get` | intentionally **not** provided — the shim keeps its internal CF_TEXT buffer |

`user32shim` calls `message_box` (like `wait_message`) **without** its lock,
so while the guest thread waits for the main thread to show a box, other
threads' shim calls (`GetDC`, …) and the GDI bridge's present snapshot
proceed; the main thread must still keep calling `service()` for the box to
appear. Earlier the box held the shim lock, which could deadlock a pump that
needed shim state on the servicing thread.
The coordinate space of the pointer is the one the video backend used when it
computed the view; this module does not query SDL window size or DPI.

## 5. Known limits

- Never connected to `host_main.c`, `asset_view.c`, the Apple shell or a real
  guest import registry; no manual run with a real window or keyboard exists.
- `WM_SIZE`, `WM_ACTIVATEAPP`, `WM_SETCURSOR`, `WM_MOUSELEAVE`, `WM_CAPTURECHANGED`
  and IME messages are not generated (no evidence the boot path needs them;
  ordering of the ACTIVATEAPP family against ACTIVATE/KILLFOCUS was not verified).
- Caps/Num/Scroll Lock use plain key down/up; the shim toggles on down. Platforms
  that report lock keys as one down on engage / one up on release (macOS caps)
  are not special-cased.
- Two physical keys with one VK (left/right Shift) each post their own up; the
  shim's VK table clears on the first.
- Keyboard layout is SDL's; scancode→scan-code and VK tables are the existing
  US-oriented ones from `sdl_input.c`.
- Lifecycle events (`WILL_ENTER_BACKGROUND`, `DID_ENTER_FOREGROUND`) are mapped
  to focus lost/gained and are only synthetically exercised.
- Text commits longer than 48 characters (or 47 with a held-back key-down)
  are truncated, with the rest counted in `dropped_chars`.

## 6. Verification

Run `make test-user32-host-input` for the authored bridge/input checks; this
also runs as part of `make host`. `make test-host-bridge-sanitize` covers
the input and GDI bridges with ASan/UBSan and leak detection.

```sh
SRCS="tests/claude_wave4/user32_host_input_test.c platform/host/user32_host_input.c \
      platform/host/sdl_input.c runtime/src/user32shim.c runtime/src/address_space.c"
mkdir -p build/claude-wave4/user32_host_input
gcc -std=c11 -Wall -Wextra -Werror -g -O0 $(pkg-config --cflags sdl3) \
    -Iruntime/include -Iplatform/host \
    -o build/claude-wave4/user32_host_input/test $SRCS \
    $(pkg-config --libs sdl3) -pthread
build/claude-wave4/user32_host_input/test      # needs no display; SDL_INIT_EVENTS only
```

Also run with `-O1 -fsanitize=address,undefined -fno-sanitize-recover=all` and
with `-O1 -fsanitize=thread`; the PUSHED concurrency case is only a real race
check under TSan. The test covers helpers, key/lParam/Alt/F10 sequencing,
host combos and quit, press ownership (Enter/F4 delivered before Alt,
swallowed repeats after Alt release, focus loss mid-combo), pointer/MK/wheel/
coalescing/letterbox clicks, focus release ordering, SYNTH/HOST text, long
text accounting, ring overflow, a three-thread PUSHED run (event thread
feeding keys/text/buttons/Alt+Enter/focus, `service()` loop, guest draining:
all 400 presses and clicks balanced, 400 `WM_CHAR`, 58 toggles), a probe that
another thread's event translation completes while `toggle_fullscreen` runs,
POLLED/PUSHED ownership against the real SDL queue, and an end-to-end shim run
(install, window title/size services, `GetClientRect`, cursor warp,
`GetKeyState`, `DispatchMessageA` arguments, blocking `GetMessageA` wakeup,
WM_CLOSE/WM_QUIT, message-box servicing and timeout, and `GetDC` +
`d2r_gdi_present_snapshot` on another thread completing while a box waits).

Mutation check (private copies under `build/opus-wave5/host_bridge_fixes/mut/`):
re-swallowing a delivered key, letting a swallowed repeat through, not
counting long text, dropping `ev_lock` from `service()` (TSan), calling
`toggle_fullscreen` under `ev_lock`, and calling `message_box` under the shim
lock each make the suite fail.

## 7. Integration (not done here — files not owned)

- `platform/host/host.mk`: add `user32_host_input.c` to `HOST_SRCS`/`VIEW_SRCS`
  where wired; the test link line in §6 can become a Makefile rule
  (`runtime/src/user32shim.c` needs `-pthread`).
- `host_main.c`: swap `d2r_host_input_*` for `d2r_u32_host_*` (POLLED) and call
  `d2r_u32_host_install` before the game thread starts.
- `platform/apple/app_main.c`: forward `SDL_AppEvent` to
  `d2r_u32_host_handle_sdl_event` (PUSHED), `SDL_AppIterate` to
  `d2r_u32_host_service`; keep its Escape/lifecycle handling above the call.

Round4 regressions cover dropped repeats in SYNTH and HOST mode (staged
flush and text-bundle rejection), with explicit and focus-loss releases.
A dropped repeat preserves an already guest-owned down; a rejected first
down creates no guest release obligation. Concurrent cursor writes exercise
focus and pending releases, and fullscreen delivery is checked against the
service thread. These are synthetic Linux checks, not window/GPU validation.

## Wave 11 virtual input hook

`d2r_u32_host_virtual_pointer(h, x, y, buttons)` accepts guest-coordinate
snapshots. Coordinates must fit signed 16-bit mouse lParam fields; buttons
are MK_LBUTTON/RBUTTON/MBUTTON. Movement and button transitions form one atomic
batch. Failed admission changes neither cursor nor held buttons; return 0 means
retry. Each transition's wParam describes the buttons after that transition,
plus currently accepted Shift/Control. An unchanged snapshot returns 1 without
adding messages. Both POLLED and PUSHED modes support virtual input.

`d2r_u32_host_virtual_key(h, vk, down)` accepts VK held-state snapshots,
excluding mouse VKs. Duplicate states are idempotent. Virtual keys use scan zero
and do not invoke host Alt+Enter/Alt+F4 actions. They follow the normal guest
TranslateMessage path, including synthesized text. Aggregate multiple virtual
sources in the caller (Apple controls already does this). Do not independently
hold the same key/button through both physical and virtual sources: message
state does not provide per-source reference counting. The pointer snapshot is
authoritative for the shared mouse buttons.

`d2r_u32_host_cancel_input(h)` releases all physical and virtual input. On a full
queue it retains pending releases for `d2r_u32_host_service(h)` to retry. Continue
main-thread service and guest draining before teardown; cancellation does not
wait or call a guest callback. Virtual calls serialize with pushed SDL events.

The appended optional USER32 backend `async_key_state(user, vk)` callback reports
accepted held state independently of dequeue. GetAsyncKeyState returns its high
bit; no low-bit pressed-since-query latch is implemented. GetKeyState remains
message-dequeue-based. Backends leaving the callback NULL retain the original
message-driven fallback. Staged SDL text key-downs are not accepted until
flushed; a dropped first down does not become held. Callback lock order is
shim -> event lock; event-side input never calls the shim. Backend installation
and teardown still require idle guest threads. Positional backend initializers
need an appended NULL; designated initializers remain source-compatible.

The isolated wave11 GCC and Clang C11/Wall/Wextra/Werror suite passes 4,625 checks
per compiler, plus the full USER32 shim test. It covers both event modes,
idempotent snapshots, signed coordinates, mouse modifier bits, async state
before dequeue, atomic queue saturation failure, release retries, cancellation
and Alt release ordering. Frozen sources and repeatable commands are under
`build/win-ui-wave11/input-1/`; this is synthetic input evidence, not game or
Apple device execution.
