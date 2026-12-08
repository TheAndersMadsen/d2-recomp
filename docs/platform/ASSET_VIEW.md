# SDL3 asset viewer

`d2r_view` composes user-supplied DC6/DCC assets through the native indexed
surface, raster, palette LUT and SDL3 backend. Extracted-directory rendering
is tested end to end on Linux (SDL 3.4.16). The LoD scene contains the snowy
Harrogath backdrop and animated burning logo at 800x600; it has no menu
buttons, navigation or game execution. It is not a full-game milestone, and
there is no macOS/iOS verification claim.

The native MPQ source (`--mpq-dir`) has its own acceptance, recorded in
[../reversing/ASSET_VIEW.md](../reversing/ASSET_VIEW.md). Frames 1 and 30 of
the menu, read from archives by `runtime/src/mpq.c`, match an independent
Python reader and composition pixel for pixel. That evidence is limited:

* It used a **candidate** 1.14d archive set rebuilt by `tools/intake.py`
  under ignored `build/`. The intake is still `incomplete` (delta terminals
  are undecoded), so these are not verified 1.14d archives. The supplied
  `priv/game/1.14d/patch_d2.mpq` predates the reader fix and fails to render
  the menu.
* It covers the palette, the five menu assets and one item DC6, not every
  archive file or codec.
* Archive order is the viewer's policy, not a traced Storm behavior.
* It is a host-side viewer. The recompiled game has not reached WinMain or
  its menu.

## Usage

```sh
make view  # SDL3, zlib and bzip2 development libraries required

SDL_VIDEO_DRIVER=offscreen ./build/d2r_view --from-dir build/assets \
    --menu --frames 1 --screenshot build/codex-view-integration/menu_0.ppm

# Screenshot the last frame of a 30-frame fire-animation run:
SDL_VIDEO_DRIVER=offscreen ./build/d2r_view --from-dir build/assets \
    --menu --frames 30 --novsync \
    --screenshot build/codex-view-integration/menu_29.ppm

# Classic tiled title-screen composition, with a chosen palette:
SDL_VIDEO_DRIVER=offscreen ./build/d2r_view --from-dir build/assets \
    --dc6 'data\global\ui\FrontEnd\TitleScreen.DC6' --palette loading \
    --frames 1 --screenshot build/codex-view-integration/title.ppm

# Center one DC6 frame, or decode/cycle one DCC direction:
./build/d2r_view --from-dir build/assets \
    --dc6 ui/FrontEnd/D2logoFireLeft.DC6 --frame 0
./build/d2r_view --from-dir build/assets --dcc babarbarian.dcc --dir 4 --anim

# Native archive source (see ../reversing/ASSET_VIEW.md for its scope);
# --trace-assets logs name/size/CRC-32 of each read, --mpq-priority base
# ranks the patch archive below the base archives:
./build/d2r_view --mpq-dir build/claude-wave4/asset_view/intake \
    --menu --frames 1 --trace-assets
```

Asset paths are relative to the source. Lookup normalizes case, `/` versus
`\`, and the `data/global/` prefix. `--palette` takes a palette directory
name (`act1`, `loading`, etc.) or a source-relative `.dat` path; the default
is `act1`. `--dc6` without `--frame` composes all frames as a row-major tile
sheet; with `--frame N` it centers one frame. `--dcc` requires `--dir D`;
it centers frame 0 unless `--anim` cycles the direction's decoded frames.

`--mode WxH` defaults to 800x600. `--window WxH` defaults to the mode; that
makes screenshots mode-sized at 1x. Both dimensions must be 1..16384,
matching the SDL backend surface cap. `--frame` and `--dir` accept unsigned
32-bit indices, then check the relevant asset count. `--frames` accepts an
unsigned 64-bit count: 0 or omission means interactive operation; a positive
count writes `--screenshot FILE.ppm` after its last frame. `--fps` accepts
0..INT_MAX (default 30); 0 freezes animation and disables pacing.
`--novsync` disables the vsync request. Junk, negatives and numeric overflow
are usage errors (exit 2).

The main thread pumps SDL events in both interactive and finite runs.
Window close, Escape or `SDL_QUIT` gives an orderly exit (0). A user exit
before the final finite frame does not write a screenshot. A screenshot
option without a positive frame limit does not trigger readback.

Missing/invalid assets or palettes, out-of-range asset indices, allocation,
decode, raster, video setup and screenshot failures return 1. Every menu
asset is required: background, two black silhouettes and two fire halves.
If any draw fails, the incomplete frame is neither uploaded nor saved;
a pre-existing screenshot file is left untouched. All parsed DC6/DCC
allocations and borrowed file buffers are released on every exit path.
Backend upload/present hooks return `void`; the viewer cannot propagate
errors that the SDL backend only logs inside those hooks.

`make test-menu-native` runs the optional SDL3 synthetic archive suite,
including independent pixel comparisons and ASan/UBSan builds. It requires
SDL3 through `pkg-config`, zlib and bzip2; it reads no private game assets.

Archive ranks are chosen from the file name, ignoring ASCII case, so the
retail spellings (`Patch_D2.mpq`, `D2Exp.mpq`, ...) rank the same as the
lowercase ones. Asset names of 512 bytes or more are rejected rather than
truncated.

The default build links `runtime/src/mpq.c`. A directory-only build can use
`-DD2R_VIEW_NO_MPQ` and omit `mpq.c` (and its zlib/bzip2 link flags); it
refuses `--mpq-dir` with an error. The directory source remains available in
the normal build without opening native archives.

## Composition and palette observations

The tested 800x600 DC6 UI screens have twelve row-major tiles: each row is
256 + 256 + 256 + 32 pixels wide; the three row heights are 256, 256 and 88.
The viewer wraps when the next tile would exceed the destination width,
using the tallest tile as the row height. Other mode sizes change this
layout; there is no scaling inside the raster compositor.

The logo uses the DC6 frame offsets with the viewer's anchor (400, 118):
`top_left = (anchor_x + offset_x, anchor_y + offset_y - height + 1)`.
Black silhouettes are drawn first, then fire frames cycle independently
modulo each half's frame count. This placement was visually checked with
extracted assets; the original game's draw call/anchor has not been traced.
All offset arithmetic and tile walking use `int64_t`, and placement is
checked before conversion to the raster API's `int32_t` coordinates.
DC6/DCC decoded buffers use index 0 as transparent. The shared
[`d2r/raster.h`](../../runtime/include/d2r/raster.h) API clips safely and
snapshots the entire clipped source into a temporary allocation for each
nonempty blit; allocation errors propagate to the scene. See
[RASTER.md](../reversing/RASTER.md) for that contract and its cost.

The `act1` palette gives the composed LoD backdrop white snow, orange
flames and gold lettering in the inspected images. Classic
`TitleScreen.DC6` uses index 225 in its sky, which `act1` maps to
RGB (252, 0, 128); `loading` avoids that pink band. These are asset-viewer
palette observations. Whether the original runtime selects `loading`,
patches palette entries, or follows another path remains unverified.

**Palette follow-up (re-verified by eye, 2026-10-08):** for the classic
`TitleScreen.DC6` the `Sky` palette is the correct match, not merely
pink-free: `--palette sky` renders the authentic night scene (deep-blue
starry sky with clouds, dark silhouettes, campfire, warm accents).
`act1` and `Sky` differ ONLY in palette indices 225-254 — the animated
overlay ramp (verified by diffing the two `pal.dat` files) — and that
single band is exactly the pink horizon artifact. `loading` also avoids
the pink but washes the scene. Practical rule for UI screens: try `sky`
for the classic title screen, `act1` for LoD front-end screens; neither
choice is a traced game behavior.

## Integration verification

Temporary fixtures, build logs, sanitizer logs and current screenshots live
under ignored `build/codex-view-integration/`; no user asset bytes or derived
images belong in tracked tests or documentation. The review verification
covers strict C11 builds, extracted menu/DC6/DCC rendering, animation,
missing required background/logo, malformed decode, numeric validation,
synthetic placement extremes, allocation failures and injected SDL exit
events. Exact commands and outputs are recorded in the integration report
at `build/codex-view-integration/REPORT.md` and the full `verify.log`.

The strict builds used `-std=c11 -Wall -Wextra -Werror -pedantic` in both
native-enabled and directory-only flavors. The native-enabled sanitizer
build and private harness passed with `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`
and `UBSAN_OPTIONS=halt_on_error=1`. The harness injects nine setup/allocation
failures and SDL_QUIT, window-close and Escape events, without adding
production test hooks. All 48 invalid numeric CLI cases exited 2.
`--dc6 ... --frame 99` exited 1 without a leak, and required-asset failures
created no screenshot and preserved an existing output file.

Current inspected images are `menu_0.png`, `menu_29.png`, `title.png` and
`dcc_11.png` in that directory (all 800x600). Menu frames 0/29 differ in
46,184 RGB bytes; DCC frames 0/11 differ in 443. These are focused viewer
checks; the aggregate runtime suite is checked separately during root
integration. The native archive checks and their limits are described at the
top of this document.
The repository asset guard reported zero violations.
