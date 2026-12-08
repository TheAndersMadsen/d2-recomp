# USER32 import adapters

`runtime/src/user32_adapters.c` (`d2r/user32_adapters.h`) connects guest
`USER32.dll` imports, as resolved by the dispatcher's IAT-thunk resolver, to
the `d2r_*` bodies in `runtime/src/user32shim.c`. It also provides the strong
`d2r_call_guest_wndproc()`, which runs lifted guest WndProcs and TIMERPROCs.

## What gets registered

`d2r_register_user32()` registers 62 rows with
`d2r_register_shim("USER32.dll", name, fn, nargs, conv)`. That is every
`user32.dll` contract in `metadata/win32-import-contracts.json`, which is
the full set of USER32 imports observed in 1.14b Game.exe:

| group | imports |
|---|---|
| windows/classes | RegisterClassA UnregisterClassA CreateWindowExA DestroyWindow ShowWindow UpdateWindow SetWindowPos MoveWindow GetClientRect GetWindowRect AdjustWindowRectEx DefWindowProcA FindWindowA GetDesktopWindow IsWindow IsWindowVisible IsIconic GetWindowPlacement MonitorFromWindow GetMonitorInfoA SetForegroundWindow SetFocus |
| message queue | PeekMessageA GetMessageA TranslateMessage DispatchMessageA SendMessageA PostQuitMessage RegisterWindowMessageA LoadAcceleratorsA TranslateAcceleratorA |
| input/cursor/metrics | GetCursorPos SetCursorPos ShowCursor LoadCursorA GetKeyState GetAsyncKeyState GetKeyboardLayout TrackMouseEvent GetSystemMetrics SystemParametersInfoA ChangeDisplaySettingsA |
| rectangles | SetRect CopyRect IntersectRect PtInRect |
| text/resources | MessageBoxA DrawTextA LoadStringA LoadImageA CharNextA CharLowerBuffA wsprintfA wvsprintfA |
| DC/clipboard | GetDC ReleaseDC OpenClipboard CloseClipboard EmptyClipboard SetClipboardData GetClipboardData IsClipboardFormatAvailable |

For each stdcall row, `nargs` is the contract's `stack_bytes / 4`. Two rows
have irregular shapes:

* **PtInRect** takes 3 dwords (12 bytes): a `RECT*` followed by a by-value
  `POINT` passed as two dwords, x then y.
* **wsprintfA** is cdecl variadic, registered with 2 fixed dwords. The
  callee pops nothing, so the dispatcher never adds a fixed extra pop. The
  variadic list begins at `[ESP+12]` (ESP pointing at the return address),
  and that guest address is what `d2r_wsprintfA` receives.

`d2r_register_user32_extras()` registers 15 rows that the catalogue does not
contain: RegisterClassExA, AdjustWindowRect, Set/GetWindowLongA,
CallWindowProcA, PostMessageA, SetTimer, KillTimer, ScreenToClient,
ClientToScreen, SetCursor, ClipCursor, GetFocus, GetActiveWindow and
LoadIconA. Each uses its SDK WINAPI shape. 1.14b Game.exe imports none of
them. While a contract catalogue is installed, binding one of them traps
with "has no ABI contract", so registering them cannot silently introduce a
guessed ABI. Before any of these rows can be used in production, its
contract has to be added to the catalogue. The test checks this trap.

## Ordering

Call registration once, during frozen process setup:
`d2r_dispatch_init` → `d2r_dispatch_add_image` → `d2r_dispatch_set_contracts`
→ `d2r_user32_set_memory`/backend → `d2r_register_user32()`. All of this has
to finish before any guest thread starts. Registration is not serialized
against guest execution.

## Guest callback hook

`user32shim.c` declares `d2r_call_guest_wndproc(guest_fn, hwnd, msg, wparam,
lparam)` weak. This module defines it with the same signature:

* It runs on `d2r_current_cpu()`, the context of the import currently
  executing on this thread, through `d2r_call_guest()`. `d2r_call_guest`
  pushes the four dwords and a sentinel return address below the active
  import frame. Nested callbacks (for example SendMessageA inside
  WM_CREATE) therefore stack downward and leave the outer frame's arguments
  intact. ESP is restored afterwards, and a callee that does not come back
  through the sentinel traps.
* It does not independently check the callee's `ret 16` pop count, because
  `d2r_call_guest` normalizes ESP. The test checks the pop count from the
  guest side instead.
* Outside guest context (no current cpu) it traps and returns 0.
* TIMERPROCs arrive through the same hook as `(hwnd, WM_TIMER, id, tick)`,
  which `DispatchMessageA` forwards when a WM_TIMER message has a nonzero
  lParam.
* user32shim makes callbacks while holding its recursive lock. Re-entrant
  USER32 calls from the same guest thread work; other threads' USER32 calls
  block for the duration of the callback.

## Verification

`tests/claude_wave4/user32_adapter_test.c` builds a synthetic PE in memory
that imports 20 USER32 names. It runs hand-written functions in pcodelift
shape through the real dispatcher, with the generated contract catalogue
installed:

* **Table/catalogue cross-check:** 62 adapters match the 62 USER32
  contracts in convention and stack bytes, and the extras are absent from
  the catalogue.
* **Window lifecycle:** RegisterClassA → CreateWindowExA (WM_CREATE carries
  lpParam, and a nested SendMessageA runs at depth 2 on a lower stack) →
  ShowWindow → GetMessageA/TranslateMessage/DispatchMessageA pump driven by
  a scripted backend. In WM_USER+2 the test calls SetRect, PtInRect inside
  and outside the rectangle, `wsprintfA("%d:%s:%x")`, GetSystemMetrics and
  Set/GetCursorPos. WM_CLOSE → DestroyWindow → WM_DESTROY → PostQuitMessage
  (42) → GetMessageA returns 0 → the guest returns 42.
* **Stack balance:** ESP is checked after every import. The outer frame's
  arguments must be intact after the nested callback, and EBX/ESI/EDI/EBP
  must be preserved. The current cpu must be the main context inside every
  callback.
* **Refusals and traps:** calling the hook from the host traps and is
  counted as refused. Calling SetTimer with the catalogue installed traps.
* **TIMERPROC:** SetTimer → PeekMessageA → DispatchMessageA(WM_TIMER) →
  TIMERPROC with the correct id → KillTimer. This runs without the
  catalogue.

The doc does not record the build and run commands; the test file header
has them.

## Not covered

* None of the shim bodies' semantics changed. The deviations listed in
  `docs/reversing/USER32.md` still apply: no WM_NCCREATE or CREATESTRUCT,
  headless defaults, and incomplete semantics in many bodies. Registering an
  import is ABI wiring and does not make its body correct.
* No real Game.exe code has run through these adapters, and no real CRT
  through menu boot has been attempted.
* GDI32 and IMM32 imports are not handled by this module.
* The marshaling test exercises only 17 of the 62 catalogued rows. The
  remaining 45 are covered by the table cross-check alone, which verifies
  shape but not runtime behavior.

## Adapter-integrator review (2026-10-07)

The 62 catalogued registrations still match their ABI contracts, including
PtInRect's 12-byte by-value POINT and wsprintfA's cdecl fixed arguments. The
15 uncatalogued extras remain a separate explicit registrar; they are not
counted by the primary lane audit. A wsprintfA stack address that would wrap
before the variadic argument list now traps before entering the formatter.
The focused test includes that regression and releases the backend, arena,
image, TEB and dispatcher references on teardown. All 2288 checks pass in
plain, O2 and ASan+UBSan builds with Clang. Forwarded user32shim semantic
limitations remain unchanged; this is not native UI or Apple verification.
