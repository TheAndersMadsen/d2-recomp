# platform/host — the SDL3 desktop shell (`d2r_host`)

Status: **implemented + verified on Linux** (SDL 3.4.x, `pkg-config sdl3`).
macOS/iOS come later; everything here is written for that port (§6). This is
the desktop host executable the recompiled game runs inside: SDL3 window +
present path behind the native video-driver backend
(`runtime/include/d2r/video_driver.h`), Win32-style input pump, frame pacing.

```
platform/host/
├── host_input.h        Win32 message model: D2R_WM_*/VK_*/MK_*, d2r_host_msg,
│                       letterbox view math, packing helpers, queue API
│                       (SDL-free — unit-testable without a window)
├── host_video.h        SDL3 video backend API (window half / renderer half)
├── sdl_input.c         SDL event pump -> translated message ring;
│                       the pure translation helpers live here too
├── sdl_video.c         d2r_video_backend vtable on SDL textures/renderer
├── host_main.c         main(): argv, threads, demo pattern, screenshot
├── host_input_test.c   pure-function tests (5304 checks, no window opened)
└── host.mk             `make host` — build d2r_host + run the input test
```

## 1. Division of labor

| Layer | Owner | Notes |
|---|---|---|
| Window, OS events, fullscreen, close | SDL3, **main thread** | SDL event queues are main-thread on every platform we target |
| `d2r_video_backend` vtable calls | **game thread** | renderer + GL context are created there and never leave (§3) |
| Palette LUT / dirty rects | `runtime/src/palette.c` | untouched Mode A hot path; the host only drives it |
| Win32 message queue | `sdl_input.c` ring | future `PeekMessageA`/`GetMessageA` shims wrap `d2r_host_peek_message` |

## 2. Video path (Mode A, per frame)

```
game writes 8-bit indices -> d2r_palette_apply_rect(pal, surf, shadow32)
   -> d2r_dirty_flush -> upload_indices per rect (SDL_UpdateTexture)
   -> present: clear black -> SDL_RenderTexture into letterbox view -> present
```

- Texture format is **`SDL_PIXELFORMAT_ABGR8888`**: SDL3 names 8888 formats
  by packed VALUE (`ABGR8888` = `0xAABBGGRR`), which is exactly the
  `d2r_palette`/shadow layout — `SDL_UpdateTexture` copies our uint32s with
  no conversion. (Trap for the next person: the `SDL_PIXELFORMAT_*32`
  aliases are MEMORY-order; `ABGR32` resolves to `RGBA8888` on LE and is
  the *wrong* format here — it demos as an alpha-blended ghost.)
- **Letterbox/integer scale** (`d2r_host_fit_view`, pure, unit-tested):
  scale = min(win_w/game_w, win_h/game_h); floored to an integer at >= 1x
  for crisp pixels, fractional only below 1x; centered with black bars.
- **Palette changes invalidate the whole frame.** Indexed pixels are cached
  in the 32-bit texture between uploads, so any palette mutation makes the
  full frame dirty (this is exactly a D2 palette-fade frame). Per-draw
  dirty rects still matter for ordinary frames where only the palette
  entries used by changed pixels move; the batch's absorb path
  (`d2r_dirty_add` full-frame union) is what the demo exercises.
- **vsync** via `SDL_SetRenderVSync` (graceful no-op where unsupported —
  e.g. the offscreen driver); frame pacing falls back to a `SDL_Delay`
  loop at `--fps` (default 60) in `game_pace`.

## 3. Threading plan — the inversion

The recompiled game keeps its original shape: **it owns a Win32 message
loop** (`PeekMessageA`/`GetMessageA`/`DispatchMessage`) on its own thread,
and it *calls* into the video driver whenever it feels like it. macOS/iOS
(and SDL) reality is the opposite: UI, the window, and OS event pumping
must live on the **main** thread. We invert like this:

```
MAIN THREAD                          GAME THREAD
--------------                       -----------
SDL_PollEvent (pump)                 while (running):
  |                                    while (PeekMessage(&msg, remove)):
  +- translate -> post into ring <==     handle WM_* (quit, keys, mouse)
  |   (mutex-protected, 512 deep)      render frame -> video backend
  +- window services:                  present (renderer lives HERE)
     Alt+Enter fullscreen toggle     pace to --fps
     close button -> WM_CLOSE
after game thread joins: destroy window, SDL_Quit
```

Rules that make this sound:

1. The renderer is created on the game thread
   (`d2r_sdl_video_init_renderer`) and destroyed there
   (`d2r_sdl_video_shutdown_renderer`). OpenGL contexts are thread-affine —
   creating the renderer on main and drawing elsewhere draws **silently
   nothing** (found the hard way: SDL picked its OpenGL backend even under
   `SDL_VIDEO_DRIVER=offscreen`). Window stays on main; that split is
   precisely the macOS arrangement too (SDL_Metal view on main, render
   encoder on game thread).
2. The only cross-thread state is the message ring (mutex) and the
   letterbox view copy the pump reads (same mutex), plus the game-thread
   "done" atomic. No game state is shared.
3. Host-owned input never reaches the game: Alt+Enter (fullscreen toggle,
   callback into `d2r_sdl_video_toggle_fullscreen` on main), Alt+F4 and
   window close (WM_CLOSE + host quit flag; host_main posts WM_QUIT after,
   `PostQuitMessage`-style, and the game decides to exit).

## 4. Input translation (SDL -> Win32)

Everything lives in `host_input.h` (real Win32 values, `D2R_` prefixes):

- **Messages**: `WM_KEYDOWN/UP`, `WM_SYSKEYDOWN/UP` (Alt held), `WM_CHAR`,
  `WM_MOUSEMOVE`, `WM_LBUTTONDOWN/UP`, `WM_RBUTTON*`, `WM_MBUTTON*`,
  `WM_MOUSEWHEEL`, plus `WM_CLOSE`/`WM_QUIT` lifecycle.
- **wParam**: VK code for keys (`d2r_host_vk_from_keycode`: SDL keycode ->
  VK, letters/digits are ASCII, both shifts/ctrls/alts collapse to
  `VK_SHIFT`/`VK_CONTROL`/`VK_MENU`), codepoint for `WM_CHAR`, MK_ flags for
  mouse, `HIWORD`=signed wheel delta (`±120`/notch) `| LOWORD` MK_ flags for
  the wheel.
- **lParam**: keys packed Win32-style — bits 0-15 repeat, 16-23 IBM PC
  set-1 scan code (`d2r_host_scan1_from_scancode`), 24 extended
  (`d2r_host_scancode_is_extended`), 29 context (Alt), 30 previous state,
  31 transition; mouse = `LOWORD` x, `HIWORD` y.
- **Coordinates**: mouse events arrive in window pixels and are mapped
  through the current letterbox view into GAME pixels before posting
  (`d2r_host_map_pointer`, clamps to the framebuffer like the Win32 cursor
  sticking at window edges). The pump reads a view snapshot published by
  main each pump (`d2r_host_input_set_view`).
- **Text**: `SDL_StartTextInput` at init; `SDL_EVENT_TEXT_INPUT` UTF-8 is
  decoded (`d2r_host_utf8_next`, rejection -> U+FFFD) and posted as one
  `WM_CHAR` per codepoint.

Documented deviations from Win32: `WM_MOUSEWHEEL` lParam carries CLIENT
(game) coordinates, not screen coordinates — there is no screen; `WM_CHAR`
wParam is Unicode, the guest shim truncates to CP1252 when the game reads
it.

## 5. Running / verifying

```sh
make host                      # builds d2r_host + host_input_test, runs test

# headless full-stack check (offscreen video, software-fallback renderer):
SDL_VIDEO_DRIVER=offscreen ./build/d2r_host --demo --frames 60 \
    --window 1400x1100 --screenshot build/host_shot.ppm
python3 build/check_host_shot.py build/host_shot.ppm 1400x1100 60 640x480
```

The demo is deterministic (rules in `host_main.c` top comment; mirrored by
`build/check_host_shot.py`, which recomputes the whole surface + palette
and compares EVERY pixel): letterbox bars must be black, the scaled game
area must match index->palette at frame N-1. This verifies LUT, dirty-rect
upload, texture, present, and readback end-to-end without a GPU.

Flags: `--demo` (default content) `--frames N` (exit after N)
`--screenshot FILE.ppm` (dump after frame N-1) `--mode WxH` (640x480 |
800x600) `--window WxH` `--fps N` (0 = unbound) `--novsync`.

## 6. macOS / iOS port notes

- Same two-thread shape: SDL main-thread pump + game thread. Metal wants
  `SDL_Metal_CreateView` on main; per-drawable render on the game thread is
  legal and this is the arrangement §3 already enforces.
- `sdl_video.c` is the SDL3 *fallback* backend (Mode A). The Metal backend
  (R8Uint index texture + 256x1 BGRA palette, `d2r_palette.metal`) replaces
  the five vtable hooks one-for-one; `upload_indices`/`present` signatures
  are already Metal-shaped (`docs/reversing/VIDEO_ABI.md` §3).
- `--screenshot` uses `SDL_RenderReadPixels`, which is software-renderer
  territory; on Metal the readback goes through a blit to a shared buffer
  (later problem, debug-only path).

## 7. Verified (this box, Linux x86-64, SDL 3.4.16)

- `make host`: `host_input_test: 5304 checks, 0 failures` (fit/letterbox,
  pointer mapping incl. clamp + half-pixel boundary, VK table, set-1 scan
  codes, extended flags, lParam/wParam packing, UTF-8, ring FIFO,
  PM_NOREMOVE, overflow, wrap).
- `SDL_VIDEO_DRIVER=offscreen` runs: 60 frames @ 640x480 (default 2x
  window), 60 frames in a 1400x1100 window (2x + letterbox), 30 frames @
  800x600 — screenshot pixels match the demo rules **exactly, all rows**.
- Warning-free at `-Wall -Wextra -Wshadow -Wstrict-prototypes`; clean under
  `-fsanitize=address,undefined` (test + full demo run).
- Not verifiable headless (honest gaps): interactive Alt+Enter toggle,
  real window-close click — the code paths are the queue paths covered by
  the unit test; they get exercised on first windowed run.

## Wave12 frame session (bounded host API)

`platform/host/game_session.h` provides a CPU-only `d2r_video_backend` and a
synchronized latest-frame handoff. It does not initialize a translated game.
Existing input, GDI and SDL APIs remain supported. New hosts use this order:

1. On the SDL main thread, create the window and initialize the SDL renderer;
   pass `d2r_sdl_video_backend(video)` to `d2r_game_session_create`, with an
   explicit maximum pixel count (for example `800 * 600`). The session copies
   the destination vtable; the renderer context must remain alive.
2. Start the optional worker using `d2r_game_session_start(session, run, user)`.
   The callback owns runtime initialization/teardown. Install
   `d2r_game_session_capture_backend(session)` into the guest-thread GDI bridge
   or native D2Gfx driver. GDI pumping/LUT conversion must run while guest pixels
   and palette are stable. All guest writers must obey that producer boundary;
   the session cannot synchronize arbitrary writes to guest memory.
3. Call `d2r_game_session_pump` from main-thread iteration. It swaps owned frame
   buffers under a mutex, then invokes the destination backend without holding
   the mutex. No guest pointer or palette pointer crosses this boundary. Frame
   publication copies both pixels and palette. Unconsumed frames are coalesced;
   the latest complete frame wins. Partial uploads retain unchanged pixels.
   A malformed upload suppresses that surface's presentations until a full valid
   upload. Surface creation failure during main-thread drain retains the frame
   for retry; void backend hooks cannot propagate SDL upload/present failure.
4. Request stop, wake any caller-owned lifecycle pause gate, and keep servicing
   main-thread input/events while `d2r_game_session_try_join` returns zero. Stop
   briefly synchronizes with publication, never waits for worker exit, and does
   not forcibly cancel it. The worker must poll `d2r_game_session_stopping` at
   safe boundaries and join all of its guest children before returning. Its final
   pending frame can still be drained. Destroy upstream bridges/detach capture
   pointers before `d2r_game_session_destroy`, then destroy the renderer/window.

Two CPU capture surfaces support create-before-destroy resolution changes; each
is capped at `max_pixels`, as are the pending and displayed frame. At most four
such CPU pixel allocations coexist (plus palettes and destination storage).
Creation and pump belong to the same thread, which the caller must make the SDL
main thread. Worker capture is single-producer; external producers must also be
quiescent before destruction. The API rejects destruction with an unjoined
worker. It does not implement restart, forced shutdown, save, guest-wide pause,
PE loading, or input ownership. Main-thread input service remains the shell's
responsibility, including during pause/stop. The old demo still renders from its
worker; it has not been migrated by this package.

Synthetic verification (run against a private frozen source copy, output in a
private directory; run compilers serially):

```sh
# From frozen source root; set SESSION_OUT to an existing private output directory.
for cc in gcc clang; do
  nice -n 10 "$cc" -std=c11 -O0 -g -Wall -Wextra -Werror -pedantic \
    -DD2R_SESSION_TEST_GDI -DD2R_SESSION_TEST_SDL \
    -Iruntime/include -Iplatform/host $(pkg-config --cflags sdl3) \
    platform/host/game_session.c platform/host/game_session_test.c \
    platform/host/gdi_host_bridge.c platform/host/sdl_video.c \
    platform/host/sdl_input.c runtime/src/palette.c runtime/src/user32shim.c \
    runtime/src/address_space.c -pthread $(pkg-config --libs sdl3) \
    -o "$SESSION_OUT/session-$cc"
  SDL_VIDEO_DRIVER=dummy SDL_RENDER_DRIVER=software \
    "$SESSION_OUT/session-$cc" "$SESSION_OUT/readback-$cc.ppm"
done
```

Tests cover ownership/copying, coalescing, failed-create retry, padded partial
uploads, invalid rectangles, resize/delete, stop/join, 2,000 concurrent frame
publications, guest-thread bottom-up padded GDI capture surviving guest-memory
teardown, and 256 SDL software-rendered red pixel readbacks. These are synthetic
Linux tests, not Apple SDK/device or actual-game execution evidence. Boot-owned
runtime startup, safe present call sites and coordinated guest-thread lifecycle
remain required before real Apple game launch.
