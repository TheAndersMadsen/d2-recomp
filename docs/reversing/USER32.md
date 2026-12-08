# USER32.md — USER32 + GDI32 + IMM32 shim layer (window/message surface)

Status: **implemented + tested** (agent `user32-shim`, 2026-10-08). Contract:
`runtime/include/d2r/user32shim.h`. Implementation: `runtime/src/user32shim.c`
(~2.3k lines). Tests: `runtime/src/user32shim_test.c` (auto-built by
`make runtime` as `build/user32shim_test`; clean under
`-fsanitize=address,undefined`). Coverage: **96/96 static imports of
USER32 (62) + GDI32 (23) + IMM32 (11)**, plus 21 brief-mandated extras that
1.14b binds dynamically or calls indirectly (RegisterClassExA,
AdjustWindowRect, CallWindowProcA, Set/GetWindowLongA, PostMessageA,
SetTimer/KillTimer, SetCursor, ClipCursor, Client/ScreenToScreen, GetFocus,
GetActiveWindow, LoadIconA, SetDIBColorTable, …).

## 1. Architecture

* **Memory model**: identical to SHIMS.md — every guest pointer is a 32-bit
  linear address in the `d2r_memory` arena, passed as `uint32_t` and touched
  only through `d2r_load8/16/32`, `d2r_store8/16/32`, `d2r_copy` with the
  marker PC `0xFFFFFFFC`. Unlike winshim, the dispatcher passes plain guest
  addresses (no string marshaling at the thunk). Functions that touch guest
  memory take `d2r_memory *` first (the import thunk inserts it).
* **No SDL**. The host is reached only through the `d2r_user32_backend`
  function-pointer table (installed by platform/host with
  `d2r_user32_set_backend`): peek/wait message, window title/size,
  client size, cursor show/pos, message box, optional clipboard. A built-in
  all-zero headless backend answers when nothing is installed, so tests and
  early bring-up work with no platform. Backend callbacks run **with the
  shim lock held** and must not re-enter `d2r_*` shims (host input goes
  through its own thread-safe ring). `message_box` snapshots the hook
  lock-free because a real box waits on the host main loop.
* **`d2r_user32_set_memory(mem)`** registers the current arena for the few
  entry points that have no guest-pointer parameter but touch guest memory
  (`StretchBlt` bit blits); single-space model (LOADER.md) makes this safe.
* **Guest WndProcs** run through the hook
  `d2r_call_guest_wndproc(guest_fn, hwnd, msg, wparam, lparam)` — declared
  in the header, **implemented by the dispatcher** (weak default in the shim
  logs once and returns 0; tests provide a native fake via a strong symbol;
  the dispatcher's strong definition wins in production). TIMERPROCs share
  the (hwnd, UINT, UINT_PTR, DWORD) argument layout and go through the same
  hook.
* **Lock**: one recursive process-global shim lock (same pattern as
  winshim). All state is process-global: 32 classes, 256 windows, 32 timers,
  a 512-deep posted queue, 32 DCs, 128 GDI objects. **Guest code never runs
  under it** (since 2026-12-07): every WndProc and TIMERPROC call goes through
  `guest_wndproc`, which drops all of the calling thread's holds and takes
  them back afterwards. The game takes its own locks inside a WndProc while
  another of its threads holds one of them across a USER32 call (`IsIconic`);
  with the lock held across callbacks the two threads waited on each other at
  "Exit Diablo II". A shim function that sends a message must therefore not
  assume that window state it read before the call is unchanged after it, as
  on Windows. `user32shim_test.c` (`test_wndproc_unlocked`) covers every call
  path.
* **Handle spaces**: windows `0x00010000 + 4n` (`0x00010000` = desktop),
  DCs `0x00020000 + 4n`, GDI objects `0x00030000 + 4n`, cursor/icon image
  handles `0x00040000 | id`, stock GDI objects `0x80000000 | idx`, class
  atoms / registered window messages `0xC000 | hash`.
* **Shim-owned guest memory**: a bump allocator in the free arena at
  `0x7C000000–0x7D000000` (16 MiB), pages committed on demand
  (`d2r_mem_map`); used for clipboard copies and DIB section bits. The
  bring-up video buffer bits live there (`0x7C11DC`, BOOT.md §3/B10). Not
  in the LOADER.md map yet — see PROPOSALS.
* **Frame metrics** (classic Win32 constants, internally consistent):
  SM_CYCAPTION 18, thick frame 4, fixed frame 3, edge 2, menu 19. A
  WS_OVERLAPPEDWINDOW 648x526 window has a 640x504 client; AdjustWindowRectEx
  inflates by (-4, -22, +4, +4). Child windows (WS_CHILD) have no frame.

## 2. Message pump semantics

`GetMessageA`/`PeekMessageA` scan, in Win32 priority order:

1. **posted queue** (PostMessageA; also WM_CHAR synthesized by
   TranslateMessage; full queue → drop, PostMessageA returns 0 like Win32);
2. **backend input** (host ring; `hwnd == 0` messages are routed to the
   main window so `DispatchMessage` reaches the game's WndProc);
3. **timers** (see below);
4. **WM_QUIT** — generated only when everything else is empty;
   `PostQuitMessage` sets a flag consumed once (Win32-style: one WM_QUIT,
   then normal messages flow again).

`GetMessageA` blocks (backend `wait_message`, else a 1 ms poll — documented
deviation: no OS wait object) and returns 0 on WM_QUIT, 1 otherwise, -1 on
a null message pointer. `PeekMessageA` honors PM_REMOVE/PM_NOREMOVE and
hwnd + min/max filters; WM_QUIT ignores hwnd filters. Non-matching backend
messages pulled with PM_REMOVE are requeued as posted so no input is lost.

**Key state** is tracked from the message stream (both backend input and
posted messages, a deliberate simplification): WM_KEYDOWN/UP (+SYS) set
`down[vk]`; Caps/Num/Scroll toggle on a fresh press (lParam bit 30 clear);
mouse buttons from WM_*BUTTONDOWN/UP; cursor position from WM_MOUSEMOVE
lParam. `GetKeyState` returns SHORT semantics (0x8000 down, 0x0001 toggle
— reads negative as int16_t, exactly like Win32). `GetAsyncKeyState`
returns the down bit only (no per-call "was pressed" sticky bit — modern
Win32 behavior, documented).

**TranslateMessage** synthesizes WM_CHAR/WM_SYSCHAR into the posted queue
for the keydown most recently returned, **unless the backend already
delivered a WM_CHAR right behind it** (look-ahead peek, no double
characters — the SDL pump posts WM_CHAR itself, HOST.md §4). Character
mapping is a US-layout approximation: digits/letters (shift + Caps Lock),
space/return/back/tab/esc, and the OEM punctuation keys; other VKs produce
no text, like Win32.

**Timers**: `SetTimer(hwnd, id, ms, proc)` — 1 ms minimum (Win32's 10 ms
USER_TIMER_MINIMUM is not enforced; the game's UI timers are slow).
Queued timers post WM_TIMER {hwnd, WM_TIMER, wParam=id, lParam=0} when due
(`PeekMessage(PM_NOREMOVE)` reports availability without consuming).
**Callback timers are never queued**: during message retrieval the
TIMERPROC is invoked directly through the guest hook with
lParam = tick count (Win32 TIMERPROC layout); PM_NOREMOVE does not fire
them. `KillTimer` removes. Timers die with their window.

**Window lifecycle**: `CreateWindowExA` accepts class by name or atom,
sends WM_CREATE (lParam = 0 — **deviation**: no CREATESTRUCT block; a
wndproc returning -1 fails the creation without WM_DESTROY, like Win32),
records WS_VISIBLE, and the first top-level window becomes the *main*
window (backend gets title + client size). `ShowWindow` on first show
sends WM_ACTIVATE then WM_SIZE (SIZE_RESTORED, lParam = client size) and
activates/focuses. `SetWindowPos`/`MoveWindow` send
WM_WINDOWPOSCHANGED + WM_SIZE on change and push the new client size to
the backend. `DestroyWindow` sends WM_DESTROY then WM_NCDESTROY and kills
its timers. `DefWindowProcA`: WM_NCCREATE/WM_NCDESTROY/WM_ERASEBKGND → 1,
WM_NCHITTEST → HTCLIENT, WM_SETCURSOR → 1 (ShowCursor governs
visibility), WM_SYSCOMMAND/SC_CLOSE → posts WM_CLOSE to the window proc,
WM_CLOSE → DestroyWindow, everything else → 0.

`SetWindowLongA/GetWindowLongA` support GWL_WNDPROC (subclassing — the
previous proc is returned and `CallWindowProcA` routes to it through the
guest hook; `DispatchMessage`/`SendMessage` always call the *current*
proc), GWL_STYLE/EXSTYLE/USERDATA/ID/HINSTANCE, and wnd-extra byte offsets
0..60 (4-aligned).

**Guest ABI notes** (confirmed by boot-architect, contract for the
dispatcher): `PtInRect` takes a 4-byte rect pointer **plus an 8-byte
by-value POINT** — 12 stack bytes although the C signature has 2 args;
`wsprintfA` is **cdecl variadic** (caller cleans; thunk passes guest ESP
at the first variadic arg), `wvsprintfA` is **stdcall with 12 bytes**
(out, fmt, args-pointer).

## 3. GDI: the DIB present path (BOOT.md §3/B10)

The lifted GDI backend renders into an **8-bit top-down DIB** created with
`CreateDIBSection` (bits pointer in shim scratch — bring-up observed
`0x7C11DC`), sets the game palette with `SetDIBColorTable`, and presents
with `StretchBlt`. The shim preserves that chain:

* `CreateDIBSection` (BI_RGB, 8/16/24/32 bpp) commits the pixel buffer in
  shim scratch and stores its linear address into the guest `*ppvBits`;
  8-bit DIBs get a 256-entry RGBQUAD color table (zero-initialized).
* `SetDIBColorTable(hdc, start, count, entries)` copies guest RGBQUADs
  (B/G/R/rsv) into the table of the DIB selected in the DC and refreshes
  the published present palette (version bump). Range violations and
  non-DIB DCs return 0.
* `StretchBlt` publishes present facts — source DIB handle, bits address,
  normalized width/height, stride, palette pointer, `palette_version`,
  `present_count`, `present_seq` — queryable via
  `d2r_gdi_last_present()` for the platform video backend (54-slot backend
  table at guest `0x747E00` consumes this stream). When the destination DC
  has a 32 bpp DIB selected, StretchBlt additionally performs a real
  nearest-neighbour blit, mapping 8-bit indices through the preserved
  palette into `0x00RRGGBB` pixels (32-bit sources copy through). Without
  a 32 bpp destination (window DC — the normal present) it draws nothing
  and logs once. Deleting the tracked DIB (only possible after its DC is
  gone, like Win32) clears `dib`.

Everything else GDI is a stub with tracked state: per-DC selected
font/bitmap/palette + text/bg color (defaults black/white) + bk mode
(default OPAQUE); bitmaps select only into memory DCs; deleting an object
selected into a DC fails; `GetCharWidthA` fills 8 px monospace advances;
`GetPixel` → 0; `GdiFlush` → 1; `GdiSetBatchLimit` → previous (default 10);
`GetStockObject` → `0x80000000 | idx`; `RealizePalette` → 0. D2 renders
all text with its own fonts, so `CreateFontA` stores only the height and
`DrawTextA` draws nothing — it counts `'\n'` lines and returns
`lines * 16` (rect must be a readable guest RECT; `count == -1` means
NUL-terminated).

## 4. Per-function decisions (USER32)

Groups; each line = function(s): behavior.

* **Classes/windows**: `RegisterClassA/ExA` → atom `0xC000|idx`; styles,
  proc, cursor/icon/background, instance recorded; re-registration
  replaces (Win32 fails — friendlier for the dev loop). Class name required
  and non-empty. `UnregisterClassA` refuses while windows of the class
  exist (Win32). `CreateWindowExA` per §2. `DestroyWindow` per §2.
  `ShowWindow` maps HIDE/MINIMIZE/RESTORE/SHOW...; returns previous
  visibility. `UpdateWindow` → 1 (no invalid-region model; D2 paints via
  DDRAW). `IsWindow/IsWindowVisible/IsIconic` table lookups.
  `FindWindowA` case-insensitive by class and/or title (atom classes
  match by class name), 0 when no match. `GetDesktopWindow` → 0x00010000.
  `SetWindowPos/MoveWindow` per §2 (no z-order: single main window +
  children). `GetClientRect` prefers the backend client size for the main
  window, else frame math; `GetWindowRect` returns the stored rect.
  `AdjustWindowRect/Ex` frame math (menu adds 19 px).
  `GetWindowPlacement` fills the 44-byte WINDOWPLACEMENT
  (showCmd by iconic state, rcNormalPosition = window rect).
  `MonitorFromWindow` → `0x00010001`; `GetMonitorInfoA` fills MONITORINFO
  (rcMonitor = rcWork = current mode, MONITORINFOF_PRIMARY; MONITORINFOEX
  device name zeroed).
* **Focus/activation**: `SetFocus` sends WM_KILLFOCUS/WM_SETFOCUS and
  returns the previous focus; `GetFocus/GetActiveWindow` return tracked
  values (set on first ShowWindow of a top-level window);
  `SetForegroundWindow` sets active and returns 1.
* **Messages**: per §2. `SendMessageA` is same-thread synchronous through
  the guest hook (the only send path we need; cross-thread sends do not
  exist in our process shape). `PostMessageA` queues (full → 0).
* **Input/cursor**: `ShowCursor` classic display counter (starts 0;
  > 0 visible) driving backend `show_cursor` on flips.
  `SetCursorPos`/`GetCursorPos` track the guest-side cursor (backend
  overrides when it reports); screen space == window space (single
  window; `ClientToScreen`/`ScreenToClient` translate by the main
  window's frame origin). `SetCursor`/`LoadCursorA` opaque handles
  (`0x00040000|resid`), `ClipCursor` records and returns 1 (backend may
  enforce later). `TrackMouseEvent` accepts and never generates
  WM_MOUSELEAVE (D2 does not rely on it).
* **System/resources**: `GetSystemMetrics` per §1 + mode
  (`d2r_user32_set_mode`, default 640x480; SM_CYFULLSCREEN = mode_h − 22,
  unknown indices → 0, SM_MOUSEPRESENT 1, SM_SWAPBUTTON 0).
  `MessageBoxA` stderr-logs and calls backend `message_box` (default
  IDOK). `LoadStringA` → 0 (no resource parsing; strings come from MPQ
  data — revisit only if a static-resource string is ever needed).
  `LoadIconA/LoadImageA/LoadAcceleratorsA` → opaque handles;
  `TranslateAcceleratorA` → 0. `RegisterWindowMessageA` → stable
  `0xC000|FNV-1a%0x3FFF`. `CharNextA` → ptr+1 (CP1252 SBCS);
  `CharLowerBuffA` lowercases in place. `GetKeyboardLayout` → 0x04090409
  (en-US). `ChangeDisplaySettingsA` → 0 (DISP_CHANGE_SUCCESSFUL; the host
  owns real modes). `SystemParametersInfoA` answers SPI_GETWORKAREA with
  the full mode rect (no taskbar) and returns 1 otherwise (GETs leave
  zeros, SETs ignored).
* **wsprintfA/wvsprintfA**: full mini-printf over guest-stack varargs —
  flags `- 0 + #`, width/precision (numeric or `*`), `l`/`h` accepted
  (32-bit slots), `d i u x X c s p %`; 1024-char cap and NUL termination
  (Win32 wsprintfA limit). `args` = linear address of the first variadic
  argument (see ABI note in §2).
* **Clipboard (CF_TEXT)**: shim-internal store; `OpenClipboard/Close/
  EmptyClipboard` bookkeeping; `SetClipboardData(format, guest addr)`
  copies the bytes (returns the handle — GMEM_FIXED identity);
  `GetClipboardData` returns a scratch-space guest copy, 0 when empty;
  `IsClipboardFormatAvailable` reflects the store; backend clipboard
  hooks take precedence when installed. CF_UNICODETEXT → 0/unsupported.

## 5. IMM32 — "no IME"

`ImmGetContext` → 0 so every guest IME path disables itself.
`ImmReleaseContext` → 1; `ImmGetOpenStatus/ImmSetOpenStatus/
ImmGetConversionStatus/ImmSetConversionStatus/ImmSimulateHotKey` → 0;
`ImmGetCompositionStringA` → -1 (no data, Win32 error convention);
`ImmIsIME` → 0; candidate-list queries → 0.

## 6. Deliberate deviations (summary)

* GetMessage polls (1 ms) instead of blocking on an OS primitive; backend
  `wait_message` replaces it when provided.
* No CREATESTRUCT on WM_CREATE (lParam = 0).
* One WM_QUIT per PostQuitMessage (consumed once); PeekMessage(PM_NOREMOVE)
  does not fire callback timers; timer minimum 1 ms (not 10 ms).
* GetAsyncKeyState has no per-call sticky bit; key state updates from the
  whole message stream (posted included), not just hardware input.
* US-layout WM_CHAR synthesis only when the host did not already deliver
  the character.
* No z-order/activation model beyond active/focus handles; no
  invalid-region painting (WM_PAINT is never generated; UpdateWindow
  no-ops).
* Resources are not parsed: LoadStringA → 0; icons/cursors/accelerators
  are opaque handles.
* Class re-registration replaces instead of failing (dev-loop
  convenience, documented).
* SHIM scratch region `0x7C000000–0x7D000000` is shim-owned guest memory
  (not in the LOADER.md map — proposal below).

## 7. Verify

```sh
make runtime          # build/user32shim_test: all checks passed
cc -std=c11 -O0 -g -Wall -Wextra -fsanitize=address,undefined -Iruntime/include \
  -o /tmp/u32_test runtime/src/user32shim_test.c runtime/src/user32shim.c \
  runtime/src/address_space.c && /tmp/u32_test
python3 tools/recomp/shim_coverage.py priv/game/1.14b/PC/Game.exe
```

Test coverage (user32shim_test.c): message round-trip (backend WM_KEYDOWN →
GetMessageA → TranslateMessage → WM_CHAR 'a' → DispatchMessage with exact
args), shift→uppercase, host-WM_CHAR dedupe, PeekMessage filters and
PM_NOREMOVE, PostMessageA ordering + hwnd filter, WM_QUIT + exit code,
queued and callback timers incl. KillTimer, GWL_WNDPROC subclassing +
CallWindowProcA + GWL_USERDATA/style/extra slots, window lifecycle
(WM_CREATE/WM_DESTROY/WM_NCDESTROY, failed creation via -1), frame math
(648x526 → 640x504 client, AdjustWindowRectEx −4/−22/+4/+4), FindWindowA,
DefWindowProc SC_CLOSE→WM_CLOSE→destroy, Caps Lock toggle semantics,
GetAsyncKeyState, wsprintfA formats (`%d %s %x %u %c %%`, width/precision,
`%04X`, `%8.2x`, star width, `%-5d`, `%05d`, `%.3s`, `%c` padding, `%li`),
rect helpers, cursor tracking + ShowCursor counter + Client/ScreenToClient,
clipboard round trip, GDI stubs, the 8-bit top-down DIB palette present
path (SetDIBColorTable preserved RGBQUADs, palette_version, present_seq,
8→32 palette-mapped blit, tracked-DIB invalidation), DrawTextA stub, and
the IMM32 surface.
