# Apple controls C contracts — wave31

No production change was needed in `apple_controls.c` or `apple_controls.h`.
The authored [fixture](../../tests/astra_wave31/apple_controls_test.c) passes
115 checks with GCC, Clang, and Clang ASan/UBSan on Linux. It links the actual
Apple controls implementation and actual shared `sdl_input.c` mapper, observing
accepted pointer/key/keyboard callbacks through the public sink API. The sink
can reject delivery to exercise the documented flush retry contract.

## Findings and coverage

Apple touch handling calls `d2r_host_map_pointer` directly. The
[wave28 boundary fix](GAME_INPUT_PATH.md) tests original window bounds before
scaled division; Apple controls already benefits from it. There is no duplicate
coordinate conversion to repair in these owned files. The
[wave29 SDL event-pump fixture](SDL_WINDOW_INPUT.md) separately verified the
SDL-to-guest route; this test does not substitute for or rerun that integration.

The new fixture covers:

- Half-open content bounds at 2x and 3x scale, negative view origins, 0.5x
  downscale and fractional dimensions. One-pixel outside presses on all four
  edges do not click or acquire ownership. Motion/up after a rejected press
  cannot acquire ownership. `INT_MIN`/`INT_MAX` window coordinates remain safe.
- Accepted top-left and final content-pixel coordinates, including the fact that
  downscaled last-window pixels need not map to the final game pixel. An owned
  release outside the view clamps coordinates and clears the button. Duplicate
  releases do not emit another pointer update; `INT64_MIN` is a valid finger ID.
- Primary ownership: other fingers' down/motion/cancel and duplicate primary
  down cannot move or release the primary contact. Secondary motion does not
  promote a finger after primary cancellation; a fresh down is required.
- Touch cancellation removes only touch ownership. Overlay and gamepad holds
  of the same left button survive until their respective source releases.
  Rejected source release and rejected touch-up retry on a later flush.
- `d2r_apple_controls_cancel` clears all desired held actions, primary ownership
  and visible keyboard state. With a rejecting sink, previously delivered keys
  and buttons stay delivered until a successful flush. Late motion/up is ignored;
  a fresh contact works. This is the C cancellation operation used by focus and
  background handling, not an OS-generated focus test.
- Explicit view publication during an active contact: fitted 2x resize, fitted
  downscale, and game-resolution reduction with cursor clamping. The held contact
  survives the view change and its eventual release. NULL, zero-width and
  oversized-game views are ignored; release still uses the last valid view.

The existing `platform/apple/checks/controls_test.c` also passed all three lanes,
retaining its belt/skill, modifier, keyboard, stick and queue-retry coverage.
Existing SDL controls and USER32 controls tests were read but not executed in
this work; their coverage is not included in the 115-check result.

## Verification

Executed 2026-10-07 using installed SDL3 3.4.16; no installs or CMake changes.

```sh
python3 build/w31-apple-controls/verify.py
python3 tools/repo_guard.py tree
```

Frozen run: `build/w31-apple-controls/run-6jhpaal4/`. Source/header SHA256s are in
`manifest.json`; exact compile/run argv and outputs are in `*.command` and
`*.log`; exit statuses are in `results.json`. `drift.json` is `[]`. The runner
copies all six repository compilation inputs before starting, runs one nice10
compiler at a time, and uses separate output binaries. Installed SDL headers and
libraries are external dependencies, not frozen repository inputs. All builds
use C11/O1/g/Wall/Wextra/Werror. The Clang sanitizer lane adds address/undefined
sanitizers, no recovery, and leak detection. All six positive executions exit 0,
with no sanitizer diagnostics. Output for each compiler lane:

```text
apple_controls_test: 115 checks, 0 failures
apple controls: PASS (touch/letterbox, modifiers, belt/skills, text, source release, queue retry, stick)
```

The meaningful negative control changes only the original-window `inside`
initializer to `1` in a private frozen mapper copy. The existing subsequent
scaled-coordinate checks remain. This recreates the signed-division edge
regression without changing any shared source. GCC compilation succeeds; the
same new fixture exits 1 with exactly eight failures (two checks for each
one-pixel top/left rejection at 2x and 3x):

```text
apple_controls_test: 115 checks, 8 failures
live input drift: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Portable positive reproduction from repository root:

```sh
mkdir -p build/w31-apple-controls
apple_run=$(mktemp -d build/w31-apple-controls/recheck-XXXXXX)
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror \
  $(pkg-config --cflags sdl3) -Iplatform/apple -Iplatform/host \
  tests/astra_wave31/apple_controls_test.c platform/apple/apple_controls.c \
  platform/host/sdl_input.c $(pkg-config --libs sdl3) -lm -pthread \
  -o "$apple_run/test"
"$apple_run/test"
```

Repeat with Clang for the second lane; add `-fsanitize=address,undefined
-fno-sanitize-recover=all -fno-omit-frame-pointer` and run with
`ASAN_OPTIONS=detect_leaks=1` for the sanitizer lane. To run the existing test,
replace the fixture path with `platform/apple/checks/controls_test.c`.

## Scope and handoff

Read-only source inspection shows `apple_input_sdl.c` forwards finger cancel as
phase -1 and focus loss/background as controls cancellation; `app_main.c`
publishes the video view during iteration before the controls tick. This fixture
supplies integer window coordinates and views directly. It does not verify SDL
normalized-float conversion, callback ordering across resize, view freshness at
an event callback, UIKit point/pixel conversion, HiDPI presentation, OS event
capture, guest message packing, session startup or actual gameplay. No Apple SDK,
Swift, Figma, device, simulator, boot or canonical build was used. Full aggregate
and `make poc test runtime` were not run; those builds remain with their owners.

Build registration is a proposal to w29-build-register. Apple CMake remains with
w28-identity-repair and boot/canonical with w30-gameplay-next. The inherited
untracked controls implementation/header are preserved byte-for-byte; their
SHA256s at verification were respectively
`8888f76e7c76c513100e7e027c9d8a1086a93ca294990b8b6d452b28812296c6` and
`73b5196e61e9d63828eb107a1e0c5c579fc4fa33db8d023a698a01aed5a2b6c4`.
