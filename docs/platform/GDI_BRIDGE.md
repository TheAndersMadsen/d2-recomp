# GDI present bridge (`platform/host/gdi_host_bridge.{h,c}`)

Build checks: `make test-gdi-host-bridge` runs the authored backend fixture,
`make test-gdi-host-bridge-sdl` checks SDL offscreen software pixels, and
`make test-host-bridge-sanitize` runs the GDI and input sanitizer fixtures.
The ordinary bridge fixture also runs as part of `make host`.

Connects the **accepted** `d2r_gdi_present_info` that the USER32/GDI shim
publishes (the lifted GDI backend `StretchBlt`s its 8-bit DIB to a window DC)
to a `d2r_video_backend` (the SDL3 host backend in `platform/host/sdl_video.c`,
or any other vtable such as the Apple shell's). It is a *consumer* of shim
state; it registers no import and implements no Win32 ABI (that stays in
`d2r_register_shim` adapters owned by other lanes).

## What the shim publishes

`d2r_StretchBlt` publishes a present (copies the colour table, bumps
`present_seq`/`present_count`) only when **all** of these hold:

* the source DC holds a DIB section with **8 bpp** and a colour table;
* the destination DC is **not** a memory DC (`GetDC(hwnd)`, `GetDC(0)`,
  `CreateDCA`: a screen or window DC — BOOT.md §3/B10's slot-8 shape);
* an arena is registered (`d2r_user32_set_memory`).

A blit into a memory DC is an off-screen copy and a 16/24/32 bpp source has
no palette the host could apply; neither changes the present record. The
record carries `bpp` (always 8 when published) and the bridge rejects any
other value, so a custom source cannot slip a 32bpp buffer through either.

## Pipeline (one `d2r_gdi_bridge_pump`)

1. Snapshot the info through the configured source (default:
   `d2r_gdi_present_snapshot`, which copies the record **and** the 256
   RGBQUADs under the shim's present lock) and copy the palette into the
   bridge immediately, before anything else runs.
2. Validate: `bpp == 8`, `0 < w,h <= 16384`, `w*h <= 2^26`, `stride >= w`,
   palette present, and the span `(h-1)*stride + w` bytes via
   `d2r_mem_host_ptr` (mapped + readable, no 32-bit wrap). The guest address
   is never turned into a host pointer unchecked. The last row only needs `w`
   bytes — stride padding past the end of the mapping is not read.
3. Allocate a new stage only if the size changed, then make sure the backend
   surface has that size (`create_surface`; the old surface is destroyed only
   after the new one exists). If either step fails, the old stage, the old
   surface and its pixels are all untouched.
4. Gather into the bridge-owned, tightly packed **top-down** index stage:
   `top_down == 0` (positive `biHeight`) is flipped, padding skipped.
   Optional `out_w/out_h` = nearest-neighbour **index-space** resize
   (`src = floor(dst*src_dim/dst_dim)`), so no colour is ever blended.
5. Convert the RGBQUADs to `d2r_palette` (`0xAABBGGRR`, alpha forced `0xFF`;
   the reserved byte is ignored). `D2R_GDI_PAL_BGRX` is the Win32 layout
   (default), `D2R_GDI_PAL_RGBX` swaps R/B. LUT → `set_palette` →
   `upload_indices` (full frame) → `present`.

Policy: only a new `present_seq` draws. `SetDIBColorTable` alone does not
repaint; the next `StretchBlt` carries the then-current palette. `dib == 0`
(DIB deleted) is idle and the last frame stays. A palette-only update of
another DIB cannot revive that deleted record under its old sequence.
Before the first screen blit, palette introspection may populate a record
with sequence zero; it is not eligible for presentation. A rejected frame returns a
negative status, bumps `failed`, **consumes** that `present_seq` (no retry
storm), never calls `set_palette`/`upload_indices`/`present`, and leaves the
previously presented frame (on screen and in the stage) untouched.

## Backend replacement policy

The stage always holds the **last successfully presented** frame (converted
pixels + palette). `d2r_gdi_bridge_install_backend(b, vb)`:

* destroys the surface the bridge made on the *previous* backend (through
  that backend, so it must still be alive), rejecting a vtable with a NULL
  hook and then changing nothing;
* does **not** consume a pending `present_seq`: if a new present is waiting,
  the next pump draws it on `vb`;
* otherwise, if a frame was ever presented, the next pump **replays** the
  staged frame on `vb` (`CPUR`, `stats.replayed++`, counted in `presented`).
  The replay never re-reads guest memory, so it shows exactly the frame the
  guest last presented, not a half-drawn next frame. It also happens after
  the DIB was deleted, and after rejected frames (it shows the last good one);
* a replay whose `create_surface` fails returns `ERR_BACKEND` once and is
  not retried (no storm); the next real present draws normally;
* `NULL` uninstalls (pumps idle); a later install replays as above.

## Threading / lifetime contract

* The bridge is single-threaded and not internally locked. Call `pump` and
  `install_backend` on the thread that owns the backend's renderer: today
  `host_main.c`'s game thread (the SDL renderer is thread-affine); a
  Cocoa/Metal host would pump from its main thread.
* The present **record** is consistent from any thread: the default source
  uses `d2r_gdi_present_snapshot`, whose leaf lock is separate from the main
  shim lock and never held while waiting on it or on a backend. Message
  boxes no longer hold the shim lock either (see USER32_INPUT.md), so a pump
  that snapshots while the guest waits in `MessageBoxA` cannot deadlock.
* The guest **pixels** are not synchronized. A pump on another thread can
  read a frame the guest is still drawing (tearing). The supported default
  remains pumping on the guest (GDI) thread or while it is quiesced; this is
  not a blanket thread-safety claim. `d2r_gdi_last_present()` (the live,
  unlocked record) is for the GDI thread only.
* A custom `cfg.source` must return persistent palette storage valid and
  unchanged until the next source/backend callback or until `pump()` returns.
  The bridge copies it immediately after source return. Callback-local stack
  storage cannot satisfy this contract. If that palette can change on another thread,
  copy it under your own lock inside the source.
  `d2r_gdi_bridge_user32_source(user, out)` needs `user` to point at
  `D2R_GDI_PALETTE_BYTES` writable bytes.
* **Teardown order:** `d2r_gdi_bridge_destroy` (or install `NULL`) *before*
  `d2r_sdl_video_shutdown_renderer`/`_destroy`, because the bridge releases
  its surface through the backend.

## Build closure

Portable (mock backend, no SDL); also build with `-fsanitize=thread` for the
threaded present case:

```
mkdir -p build/claude-wave4/gdi_bridge
cc -std=c11 -O1 -g -Wall -Wextra -Werror \
   -fsanitize=address,undefined -fno-sanitize-recover=all \
   -Iruntime/include -Iplatform/host \
   -o build/claude-wave4/gdi_bridge/test_mock \
   tests/claude_wave4/gdi_host_bridge_test.c platform/host/gdi_host_bridge.c \
   runtime/src/user32shim.c runtime/src/address_space.c runtime/src/palette.c \
   -pthread
./build/claude-wave4/gdi_bridge/test_mock
```

SDL3 offscreen oracle (software renderer; PPM captures land in
`build/claude-wave4/gdi_bridge/`, override with `D2R_GDI_BRIDGE_OUT`):

```
cc -std=c11 -O1 -g -Wall -Wextra -Werror \
   -fsanitize=address,undefined -fno-sanitize-recover=all \
   -DD2R_GDI_BRIDGE_TEST_SDL $(pkg-config --cflags sdl3) \
   -Iruntime/include -Iplatform/host \
   -o build/claude-wave4/gdi_bridge/test_sdl \
   tests/claude_wave4/gdi_host_bridge_test.c platform/host/gdi_host_bridge.c \
   platform/host/sdl_video.c platform/host/sdl_input.c \
   runtime/src/user32shim.c runtime/src/address_space.c runtime/src/palette.c \
   -pthread $(pkg-config --libs sdl3)
./build/claude-wave4/gdi_bridge/test_sdl
```

Production closure for a host binary: `gdi_host_bridge.c` + `user32shim.c` +
`address_space.c` + `palette.c` (+ `-pthread`), plus the backend's own files.
`user32shim.c` is needed even with a custom source because the default source
references `d2r_gdi_present_snapshot`.

## What the tests prove (and do not)

Portable: raw `d2r_CreateDIBSection` / `SetDIBColorTable` / `StretchBlt` →
bridge → recording mock, for {top-down, bottom-up} × {BGRX, RGBX} × six
dimensions (including padded strides and 1-pixel extremes) with every one of
256 palette entries; hand-written orientation and nearest-resize expectations;
call order (`CPUR`, `PUR`, `CDPUR` on resize); palette-only change does not
repaint; 18 scripted bad-geometry/format/guest-memory cases (including
`bpp` 32 and 0) leave the backend and the previous pixels untouched and
consume the seq; the exact-boundary last-row case presents; backend create
failure (first surface and resize) keeps the old surface.

Regressions for the reviewed defects:

* **Publish policy:** a 32bpp DIB blitted to the screen and an 8bpp DIB
  copied into a memory DC leave `present_seq` at 0 and the bridge idle; the
  screen blit presents; a later off-screen copy does not redraw.
* **Palette lifetime:** the mock's `create_surface` overwrites the source's
  palette buffer; the presented palette is still the one the source returned.
* **Backend replacement:** replay after a swap shows the last presented
  pixels although the guest bits were overwritten meanwhile; a pending
  present wins over the replay; a replay whose surface creation fails is
  counted once and not retried; a resize failure plus an uninstall/reinstall
  still replays the last good frame; a deleted DIB still replays.
* **Threads:** a GDI thread rewrites all 256 palette entries and presents
  300 times while the test thread pumps with the default source; every
  presented frame uses exactly one palette generation and the final seq is
  300. TSan-clean.

Mutation check (private copies, `build/opus-wave5/host_bridge_fixes/mut/`):
dropping the memory-DC or the 8bpp condition in the shim, removing the present
lock, removing the palette copy, disabling replay, and removing the `bpp`
check each make a suite fail (the lock removal via TSan). The earlier round's
flip/stride/channel/over-read/reserved-byte mutants still apply.

SDL oracle: the same raw GDI path drives the real `d2r_sdl_video` backend
(offscreen driver, software renderer) in three window sizes (30×20 = 1×,
90×60 = 3×, 100×40 = 2× letterboxed with black bars). Per size: bottom-up
padded stride (30→32), palette rewrite, top-down, injected unmapped-guest
failure (window readback is byte-identical to the previous frame), recovery,
a second bridge with `out 20×10` index-space resize, and a **replay** onto a
second SDL window after the guest bits were scribbled. Each
`RenderReadPixels` PPM is compared pixel-for-pixel with an expectation
computed in the test from the authored indices/palette and
`d2r_host_fit_view`.

Not covered: a real GPU/Metal/OpenGL renderer, vsync pacing, fullscreen,
pixel tearing when pumping off the GDI thread (by design unsynchronized),
DIBs other than 8bpp as presents, real game video modes (the lifted GDI
backend has not run), and any Apple SDK path.

## Proposals outside this lane

1. **`platform/host/host.mk` / Makefile (root):** add a `build/gdi_host_bridge_test`
   rule (portable closure above) to `make host`, and add
   `platform/host/gdi_host_bridge.c` + `runtime/src/user32shim.c` to the
   `d2r_host` sources once `host_main.c` drives it. The SDL oracle depends on
   `pkg-config sdl3` and the offscreen driver.
2. **`docs/reversing/USER32.md` (StretchBlt row):** "Screen DC paths publish
   present facts" should read "8bpp DIB → screen/window DC publishes present
   facts; memory-DC copies and non-8bpp sources do not"; and the lock note
   should mention that `message_box` now runs unlocked.
3. **`host_main.c`:** replace the demo's direct `d2r_surface` upload with
   `install_backend` + `pump` in the game-thread loop once a lifted guest
   produces frames.
