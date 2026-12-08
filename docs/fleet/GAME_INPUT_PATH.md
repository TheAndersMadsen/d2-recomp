# Gameplay input path: wave28 edge fix and bounded wave26 evidence

Wave28 fixes the reproduced scaled top/left edge defect in
`d2r_host_map_pointer`. The full expanded integration regression passes 2,091
checks with GCC, Clang, and Clang ASan/UBSan. The original unchanged 1,858-check
regression went from four failures to zero in all three lanes. See the wave28
verification below; the wave26 findings and commands are retained as history.

This SDL composition is **not the input backend used by world-play**. Synthetic
checks do not validate real mouse capture, a display, movement, NPC interaction,
translated guest execution, or a whole-game build. No boot/canonical run was made.

## Actual wiring

Source observations were retained privately under
`build/w26-input-path/run-73z3qt1f/trace/` on 2026-10-07.

* [boot_probe.c](../../platform/host/boot_probe.c), `input_load`, `input_peek`,
  `input_cursor`, and `g_input_backend`: the `--input` script supplies messages
  already in **guest client pixels**. `click` expands to move/down/up separated
  by present waits. Installing `g_input_backend` supplies only `peek_message`
  and `get_cursor_pos`; it does not use SDL, letterbox conversion, or the
  bridge's asynchronous held-state callback. Its async-key query therefore
  uses the shim's message-driven fallback.
* The [world-play status](status/w24-world-play.md) reports observed player
  movement and Warriv dialogue from its private scripted run. Those are that
  owner's observations, not new results here; they do not establish physical
  mouse delivery, capture, or scaling. Its evolving save/reload evidence is
  outside this test's scope.
* [user32_host_input.c](../../platform/host/user32_host_input.c) offers the
  real SDL path: `handle_sdl_event` → `handle_button`/`handle_motion` →
  `map_point` → `d2r_host_map_pointer` → mutex-protected host ring → installed
  backend `peek_message`. [user32shim.c](../../runtime/src/user32shim.c)
  maps zero HWND to the main window, imports messages into its own queue,
  writes the 28-byte guest MSG, and ingests held state on removal.
  `GetKeyState` reflects removal; `GetAsyncKeyState` with this bridge reflects
  accepted host state. `GetCursorPos` calls the bridge's mapped cursor cache.
  `DispatchMessageA` calls the window's registered guest procedure.
* [user32_adapters.c](../../runtime/src/user32_adapters.c) exposes these shim
  calls through import adapters and supplies the translated guest callback.
  This fixture calls the actual shim entry points, **not** the import dispatcher;
  its sole callback replacement records terminal WndProc arguments. Import
  stack marshalling and execution of the game WndProc were source-read only.
* [host_main.c](../../platform/host/host_main.c) still creates and pumps the
  older `d2r_host_input` queue. It does not install `d2r_u32_host` into USER32.
  Swapping queue creation alone is insufficient: install the backend before
  starting guest execution, publish the video view, pump/service the same host,
  and uninstall only after the guest is idle. Keep a single SDL event consumer.
* [app_main.c](../../platform/apple/app_main.c) creates 800×600 video and
  initializes `guest_input` with a NULL host. It explicitly leaves the session
  unstarted. Its controls route through `apple_input_sdl` → `apple_controls` →
  `apple_user32_input` → virtual pointer/key snapshots **if** a host is attached.
  `d2r_apple_session_start` attaches a borrowed host but does not install it into
  USER32. A runtime startup owner must supply/install that host and the guest
  run callback. Focus loss currently cancels controls and bridge-held input;
  that virtual cancellation alone does not generate WM_ACTIVATE/KILLFOCUS.
  Do not feed physical events to both virtual controls and the direct bridge.

## Wave26 regression and capture boundary (historical diagnosis)

[game_input_path_test.c](../../tests/astra_wave26/game_input_path_test.c) uses
hand-authored SDL events, the existing SDL bridge and coordinate helpers, the
actual USER32 implementation, and the actual guest memory arena. There is no
mock queue or copied implementation of scaling/state transitions. It creates
an 800×600 popup client and asserts independent coordinate expectations for
800×600 native, 1800×1400 letterboxed 2×, and 400×300 fractional views.

Core checks cover button-message lParam and MSG.pt, HWND assignment, terminal
WndProc arguments, cursor position, async versus removed-message button state,
PM_NOREMOVE, left/right overlapping presses, a delivered drag release outside
the view, ownership of bar-originated clicks, ordinary focus-loss release order,
late physical ups after focus loss, focus regain, and saturated cancellation
with release retry through both real queues. No sleeps or timing races are used.

**Default invocation intentionally fails the unfixed contract.** In the 2× view,
content occupies `[100,1700) × [100,1300)`. A left press at `(99,700)` or
`(900,99)` is outside. Each currently creates a guest down/up pair rather than
being rejected, and `outside_clicks` stays zero. The helper computes the scaled
coordinate before testing bounds; C signed division truncates `-800 / 1600` to
zero. The bridge mistakes that clamped edge for inside content. Native-scale
and comfortably-outside tests alone miss this case.

Proposed fix for the input/runtime owner: determine `inside` from the original
window point against the half-open destination rectangle **before** division,
using widened arithmetic where appropriate; retain clamped game coordinates
for motion and release delivery. Do not reject a release merely because it is
outside if its down was admitted. Run this fixture without `--core` afterward.
No production fix or speculative private runtime patch was made here.

Capture is a separate gap: the inspected host/runtime sources have no
SetCapture/ReleaseCapture/GetCapture implementation, SDL_CaptureMouse call, or
WM_CAPTURECHANGED generation. The bridge ignores window mouse-leave events and
relies on receiving the eventual up or focus-loss/cancellation event. A delivered
out-of-view up is tested; OS delivery outside a real window is **not**. SDL
platform auto-capture may affect that delivery and was not exercised. Do not
claim that crossing the window edge necessarily loses a release. Focus-loss
notifications under a completely full queue are also not established by the
passing cancellation test; it establishes deferred button release only.

## Wave26 verification (historical, before fix)

Frozen inputs: `build/w26-input-path/run-73z3qt1f/frozen/`; SHA256 manifest:
`build/w26-input-path/run-73z3qt1f/manifest.json` (51 files, no live input drift at
completion). SDL3 from existing pkg-config: 3.4.16. One compiler at a time,
`nice -n 10`, C11/O1/Wall/Wextra/Werror. No installation or canonical build.
Test SHA256: `2485c24241740b4166af1a9d1925985e15630dea0141226b237afa9730dcfdc4`.

Executed builds used this exact source/link set, with `gcc`, `clang`, then
`clang -fsanitize=address,undefined -fno-sanitize-recover=all`. To reproduce in a
fresh private output directory from current sources (review any drift first):

```bash
input_run=$(mktemp -d build/w26-input-path/recheck-XXXXXX)
mkdir -p "$input_run/frozen/runtime" "$input_run/frozen/platform/host" "$input_run/frozen/tests/astra_wave26"
cp -R runtime/include "$input_run/frozen/runtime/"
mkdir -p "$input_run/frozen/runtime/src"
cp runtime/src/user32shim.c runtime/src/address_space.c "$input_run/frozen/runtime/src/"
cp platform/host/user32_host_input.c platform/host/user32_host_input.h platform/host/sdl_input.c platform/host/host_input.h "$input_run/frozen/platform/host/"
cp tests/astra_wave26/game_input_path_test.c "$input_run/frozen/tests/astra_wave26/"
for compiler in gcc clang; do
  nice -n 10 "$compiler" -std=c11 -O1 -g -Wall -Wextra -Werror \
    $(pkg-config --cflags sdl3) \
    -I"$input_run/frozen/runtime/include" -I"$input_run/frozen/platform/host" \
    "$input_run/frozen/tests/astra_wave26/game_input_path_test.c" \
    "$input_run/frozen/platform/host/user32_host_input.c" \
    "$input_run/frozen/platform/host/sdl_input.c" \
    "$input_run/frozen/runtime/src/user32shim.c" \
    "$input_run/frozen/runtime/src/address_space.c" \
    $(pkg-config --libs sdl3) -pthread -o "$input_run/test-$compiler"
  "$input_run/test-$compiler" --core
  "$input_run/test-$compiler"
done
```

The default test exits 1 on this snapshot; do not hide that status in an aggregate.
For the sanitizer build use the same clang command with the two sanitizer flags
above and a new `test-san` output; invoke with `ASAN_OPTIONS=detect_leaks=1`.

Actual output for **each** of GCC, Clang and Clang ASan/UBSan:

```text
game_input_path_test: 1840 checks, 0 failures (core)
FAIL line 188: !peek(D2R_PM_REMOVE)
FAIL line 191: stats.outside_clicks == 1
FAIL line 188: !peek(D2R_PM_REMOVE)
FAIL line 191: stats.outside_clicks == 1
game_input_path_test: 1858 checks, 4 failures (all contracts)
```

Core exit 0; full-contract exit 1. No sanitizer diagnostics were emitted; these
four failures are semantic assertions, not memory errors. Output interleaving
between stdout/stderr varied. Existing broad suites were read, not re-run.
`python3 tools/repo_guard.py tree` returned:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Status: focused diagnostic complete; production edge fix, real executable
wiring and real-window capture validation remain open. The new test is not
registered in shared build/CI targets. Prior [USER32 input documentation](../platform/USER32_INPUT.md)
contains broader historical checks; its older blanket statement that no game
input exists must be read separately from the later scripted world-play path.


## Wave28 implementation and verification

`platform/host/sdl_input.c` now determines inside from the original half-open
view rectangle before division. Subtraction is widened before evaluation, and
scaled coordinates remain 64-bit until clamped. This prevents both the signed
truncation admission and intermediate coordinate overflow for int-sized inputs
with valid positive game dimensions. Output coordinates retain the documented
`[0, game-1]` clamp. A negative window coordinate can still be inside a view with
a negative origin; virtual guest-coordinate snapshots retain signed values.

The bridge's admission, capture/release ownership, and focus logic are unchanged.
The expanded fixture checks all four edges, accepted top-left/last-pixel clicks,
outside matching releases (including negative window coordinates), extreme int
inputs, negative view origins and signed virtual guest coordinates. Existing
focus loss, late physical up, and saturated release-retry scenarios still pass.
The real-window delivery and executable-startup gaps above remain open.

All runs used unique frozen inputs, one `nice -n 10` compiler at a time, C11,
O1, Wall/Wextra/Werror, existing SDL3, and no game assets. Exact compile commands,
per-test logs, SHA256 input manifests and exit codes are retained privately:

* Before: `build/w28-input-fix/run-e65f__oc/`.
* Fix with unchanged original regression: `build/w28-input-fix/run-v5inln0w/`.
* Fix with expanded regression: `build/w28-input-fix/run-y3x3ncv0/`.

Executed `python3 build/w28-input-fix/verify.py` for each snapshot. The runner
sequentially builds and executes game, host helper, and USER32 bridge tests with
GCC, Clang, and Clang ASan/UBSan. Its `.command` files record exact compiler
arguments relative to each frozen directory. All three snapshots reported
`live input drift: []` at completion. The unchanged test was frozen and verified
before adding coverage, so the four-failure comparison has identical assertions.

Actual output in **each** compiler/sanitizer lane:

```text
Before (full exit 1; core exit 0):
game_input_path_test: 1840 checks, 0 failures (core)
FAIL line 188: !peek(D2R_PM_REMOVE)
FAIL line 191: stats.outside_clicks == 1
FAIL line 188: !peek(D2R_PM_REMOVE)
FAIL line 191: stats.outside_clicks == 1
game_input_path_test: 1858 checks, 4 failures (all contracts)

After, unchanged fixture (exit 0):
game_input_path_test: 1840 checks, 0 failures (core)
game_input_path_test: 1858 checks, 0 failures (all contracts)

After, expanded fixture (exit 0):
game_input_path_test: 1840 checks, 0 failures (core)
game_input_path_test: 2091 checks, 0 failures (all contracts)
host_input_test: 5304 checks, 0 failures
user32_host_input_test: 4625 checks passed
```

Established helper and USER32 suites passed with the same counts before and
after. ASan/UBSan with leak detection emitted no sanitizer diagnostics. The
bridge's expected synthetic MessageBox logging is present in retained stderr.
`python3 tools/repo_guard.py tree` returned:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Portable reproduction from current tracked source uses the source/link set in
the wave26 recipe, with `build/w28-input-fix/recheck-XXXXXX` as output directory.
Also freeze `platform/host/host_input_test.c` and
`tests/claude_wave4/user32_host_input_test.c`. For the established bridge suite,
substitute its test source for `game_input_path_test.c` with the same link set.
For the helper suite link only `host_input_test.c` and `sdl_input.c` with SDL3.
Run each with GCC, Clang, and Clang sanitizer flags as documented above.
For a direct rerun of the final frozen executables:

```bash
input_run=build/w28-input-fix/run-y3x3ncv0
for lane in gcc clang san; do
  ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$input_run/game-$lane" --core
  ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$input_run/game-$lane"
  ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$input_run/host-$lane"
  ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$input_run/bridge-$lane"
done
```

Status: edge fix complete and focused suites green. Shared build rules and
aggregate runs remain with w26-build-finish; boot/canonical work remains with
w26-registry-reload. No Makefile, app, boot, or other input source was edited.
The default regression is now suitable for build-owner registration; `--core`
alone is still insufficient. No aggregate or real-window acceptance is claimed.
