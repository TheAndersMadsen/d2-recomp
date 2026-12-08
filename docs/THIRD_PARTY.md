# Third-party code and build provenance

This inventory separates four classes. **Vendored**: third-party source actually
copied into this tree — currently only `third_party/softfloat/`. **External build
dependencies**: SDL3 and FFmpeg, fetched or linked at build time, never copied
into the tree. **Reference-only checkouts**: the read-only upstream trees under
`reference/`, used for study and provenance inspection, never compiled into any
target. **Proposed, not vendored**: libraries considered during prior-art
research and rejected or deferred. Each entry records what the evidence covers;
nothing here is a legal conclusion or a distribution authorization.

## Berkeley SoftFloat 3e (vendored subset)

Directory: `third_party/softfloat/` — the only third-party source code actually
vendored into this repository.

Upstream: Berkeley SoftFloat, Release 3e, by John R. Hauser; `COPYING.txt` is
dated 2018 January 20 and every vendored file header reads "Release 3e". Project
page: <https://www.jhauser.us/arithmetic/SoftFloat.html>; common Git mirror:
<https://github.com/ucb-bar/berkeley-softfloat-3>.

License notice: "Copyright 2011, 2012, 2013, 2014, 2015, 2016, 2017, 2018 The
Regents of the University of California. All rights reserved.", vendored
verbatim as `third_party/softfloat/COPYING.txt`. That file states it applies to
the whole of Release 3e **and to each source file individually**: source
redistributions must retain the copyright notice, list of conditions and
disclaimer; binary distributions must reproduce them in the documentation or
materials provided; the University's name may not be used for endorsement. The
text is in the vendored directory and is not duplicated here, to avoid drift.
This description restates the notice; it is not a legal conclusion.

Contents at this checkpoint (71 files):

- 67 upstream files, copied unmodified: 59 `.c` files, the 7 upstream headers
  (`internals.h`, `opts-GCC.h`, `primitives.h`, `primitiveTypes.h`,
  `softfloat.h`, `softfloat_types.h`, `specialize.h`), and `COPYING.txt`. The
  subset covers extF80 (80-bit) arithmetic, comparisons, conversions and
  rounding, the f32/f64 conversion targets of those operations, the shared
  128-bit integer primitives, and the state/exception-flag routines.
- 4 locally authored files, each self-identified as "Not part of the SoftFloat
  distribution":
  - `platform.h` — replaces upstream's per-target `build/<target>/platform.h`;
    pins little-endian hosts, `static inline` INLINE, GCC/clang `__int128` and
    count-leading-zeros builtins, `SOFTFLOAT_FAST_INT64`, and `_Thread_local`
    per-thread rounding mode/flags state.
  - `d2r_softfloat.h` — the single include front end for project code; applies
    `platform.h` before upstream `softfloat.h`.
  - `d2r_softfloat.c` — a one-translation-unit build that `#include`s all 59
    vendored `.c` files (verified: the include list matches the directory, none
    missing) so consumers need one object file. Upstream sources are included
    unmodified; exactly two diagnostics are suppressed for this translation
    unit only: `-Wimplicit-fallthrough` for the intended switch fall-through in
    `extF80_roundToInt.c`, and `-Wunused-label` for `packReturn` in
    `s_roundPackToF32.c` / `s_roundPackToF64.c`.
  - `README.d2r.md` — wrapper notes added in wave 17 (w17-docrefs): what is
    upstream versus locally authored, the license pointer, the build command
    with its two suppressed diagnostics, and the integration limits and
    provenance state below.

Integration status (re-verified by grep 2026-10-07, wave 17): no Makefile or
CMake target compiles
or links `third_party/softfloat` (checked over `Makefile`,
`platform/host/host.mk`, `platform/apple/**`); `d2r_softfloat.h` has no
consumers outside the directory. `runtime/include/d2r/fp80.h` states the
current fp80 implementation needs no SoftFloat dependency. The vendored tree is
inherited uncommitted work from the wave-10 x87 task and is owned by the fp80
task lineage (wave-12 w12-fp80, continued as wave-13 w13-fp80-lifter; the
wave-17 roster assigns no fp80 agent). `README.d2r.md` and this inventory file
are owned in wave 17 by w17-docrefs (see `docs/FLEET_WAVE17.md`).

Standalone build evidence (private output, `build/w12-licenses/inv-185554/`):

```sh
nice -n 10 gcc   -std=c11 -Wall -Wextra -Werror -Ithird_party/softfloat \
    -c third_party/softfloat/d2r_softfloat.c -o d2r_softfloat_gcc.o    # OK
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -Ithird_party/softfloat \
    -c third_party/softfloat/d2r_softfloat.c -o d2r_softfloat_clang.o  # OK
```

Provenance gaps (stated, unresolved): no upstream commit, tag or release hash
is recorded anywhere in the vendored tree, and no pristine upstream copy exists
on this machine, so byte-level identity with upstream Release 3e is **not**
verified in this environment. Identity evidence is limited to the in-file
"Release 3e" notices, the `COPYING.txt` date, and the locally authored
wrapper's unmodified-upstream claim. A future re-vendoring should record the
exact upstream commit next to `COPYING.txt`.

### Executable checks and the README reference

`tools/check_third_party.py` (synthetic-fixture tests:
`tests/test_third_party.py`) re-derives, locally and deterministically, the
facts inventoried above that have local evidence: the file census (67 upstream
+ 4 locally authored), the "Release 3e" notice in every upstream file, the
Regents copyright notice in `COPYING.txt` (matched after whitespace
normalisation, since the notice is line-wrapped), the exact include list of
`d2r_softfloat.c`, the presence of the two documented local license files
(`third_party/softfloat/COPYING.txt`,
`platform/apple/licenses/AbyssEngine-MIT.txt`), the SDL3 `release-3.4.20`
CMake pin, and — when the local reference checkout exists — the byte equality
of the AbyssEngine LICENSE copy and its pinned HEAD. The tool prints sha256
prefixes of the license files it checks, uses no network, and asserts **no**
"unmodified upstream" property: without a pristine copy, identity with
upstream remains unverified here, exactly as stated under "Provenance gaps".

The `README.d2r.md` pointer history: `d2r_softfloat.c` line 2 cited
`README.d2r.md`, which did not exist, so the wave-15 license checker
registered it as **known-dangling** (reported `[known]`, non-fatal) and this
inventory carried the reader-facing content by explanation. On 2026-10-07
(wave 17 w17-docrefs) `README.d2r.md` was added next to the wrapper with that
content, so the reference now resolves, the registry entry in the checker is
inert, and the census reports the file as an expected optional entry
(`[note] … registry entry resolved`). Any *other* missing document cited from
the locally authored wrapper files still fails the check. Retiring the now
inert registry entry belongs to the checker's owner lineage (w15-license-check
/ root); leaving it in place is harmless and keeps old fixture tests valid.

## AbyssEngine (current C repository)

Upstream: https://github.com/AbyssEngine/AbyssEngine

Pinned commit: `885eea067f0d41a4fb75de2e88b3704215859a58`.
Inspected with `git -C reference/AbyssEngine rev-parse HEAD` and read-only
`git ls-tree`; root `LICENSE` copied verbatim to
`platform/apple/licenses/AbyssEngine-MIT.txt`. That notice is explicitly included
as a resource in the Apple app targets. No upstream icons, game files, branding
images, configuration content, or generated game code were copied.

| Upstream file | Local use and changes |
| --- | --- |
| `CMakeLists.txt` | `platform/apple/cmake/AbyssBuild.cmake`: adapted Xcode source grouping and macOS bundle/install structure. Explicit target-local C11/warning settings and out-of-source enforcement replace global flags. Resource copying is an explicit allowlist. Its commented CPack proposal is implemented with newly authored DragNDrop configuration. |
| `extra/macos/MacOSXBundleInfo.plist.in` | `platform/apple/macos/Info.plist`: base bundle-key layout adapted, product identity/version replaced, modern deployment/sandbox/LAN fields retained or added. Icon/branding references omitted. |
| `CMakeLists.txt` SDL/FFmpeg/framework sections | `platform/apple/CMakeLists.txt` and `cmake/AppleMedia.cmake`: target-based SDL3 static provider and avformat/avcodec/avutil/swscale/swresample component inventory, with VideoToolbox/CoreMedia/Security links. Fresh dependency-discovery code, explicit SDK prefix for iOS, optional native cinematic target using our existing `cine_ffmpeg.c`. |

### Apple app artwork and fonts (no third-party content)

The app icon, the emblem and the touch overlay's stone, plates, glyphs and
buttons are original work generated by `tools/apple_assets/make_icon.py`
(sources in `platform/apple/artwork/`, rendered PNGs in
`platform/apple/Assets.xcassets`). Nothing in them is copied, traced or
extracted from the game, from AbyssEngine or from any other project, and the
repository holds no third-party image or font file. The generator uses only
the Python standard library; `rsvg-convert` and ImageMagick are tools for its
`--render` step and are not shipped. Lettering uses fonts installed with iOS
(Copperplate, Palatino) by name with system fallbacks; no font is bundled.
One glyph is the Elder Futhark letter fehu, a historical letter form.

### Touch layout: design references (no third-party code)

Where the landscape controls go was worked out from two touch action games.
Neither contributes code, artwork or any other file to this repository, and
neither is checked out under `reference/`.

- **Path of Exile Mobile** (Grinding Gear Games), as shown in public footage
  and press material from ExileCon 2019 and 2023: the picture edge to edge, a
  faint stick, a main button with skills on an arc, potions up one edge. A
  study of published screenshots; nothing was taken from it.
- **d2r-mobile**, <https://github.com/jhaizhou-ops/d2r-mobile>, "MIT License,
  Copyright (c) 2026 jhaizhou" (read at commit `13fe1edd`, 2026-12-07). The
  proportions of its published touch-layout description (the main button with
  four skill keys on a quarter circle around it, their sizes relative to the
  screen, where the stick rests) are what `place_world_over` in
  `platform/apple/apple_play.c` starts from. The placement code is written
  here against this project's own layout and tests; no source file, layout
  file or image of d2r-mobile is copied.

### Controller mapping and state reader: two projects read for comparison (no third-party code)

Two projects that work from the same `Game.exe` were read on 2026-12-08;
[RELATED_PROJECTS.md](RELATED_PROJECTS.md) has the comparison. Neither
contributes code, artwork or any other file to this repository, and neither
is checked out under `reference/`.

- **D2Decomp**, <https://github.com/psi29a/d2decomped>, GPL-3.0-or-later
  (read at commit `bf2909aa`). Its README's description of a gamepad layout
  showed what a controller could not reach here. Ideas only: the second set
  of buttons, the on-screen sheet, the prompt and the handling of exits in
  `platform/apple/apple_play.c` are written against this project's own layer
  and tests. No source file and no text of D2Decomp is copied or adapted.
- **d2-recon**, <https://github.com/igorkonovalov/diablo-2-recompilation>,
  "Copyright (c) 2026 Igor Konovalov", documentation under
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), tools MIT (read
  at commit `afb4ce44`). Two documented facts are restated in this
  repository's own words, with this attribution: the layout of a room's
  collision grid and of a level's warp points (used only by a throwaway lab
  aid that is not in the repository, to plan the walk in
  `platform/apple/scripts/lab_cave_tour.script`), and that the server's copy
  of a monster keeps unit flag `0x02` on a usable corpse (a comment in
  `platform/host/game_control.h`). No file, table or passage of d2-recon is
  copied, and none of its tools is used.

`extra/CMakeDMGSetup.scp` is tracked in this MIT-root commit but still references
OpenDiablo2, and its inherited provenance is unresolved. It is **not copied or
adapted**. Our CPack configuration uses the generator's standard Applications
symlink without a Finder script, artwork or automated Finder control.

`cmake/FindFFMPEG.cmake` has its own BSD notice naming Matthias Kretz (2006),
Alexander Neundorf (2008), and Michael Jansen (2011), referring to a missing
`COPYING-CMAKE-SCRIPTS`. It is **not vendored** or attributed as MIT. The separate
AbyssEngineOld and OpenDiablo2 GPL-3.0 trees remain factual references only; no
code from them is incorporated here. The wider format/oracle inventory belongs
to [the harvest report](research/prior-art/abyssengine.md).

Full AbyssEngine root MIT license:

```text
MIT License

Copyright (c) 2024 Timothy Sarbin

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## SDL3 and FFmpeg

SDL3 is a separate zlib-licensed dependency, pinned by the Apple CMake fetch
provider to `release-3.4.20`; its source license remains in the fetched package.
The pin moved from `release-3.2.14` on 2026-12-07: SDL 3.4 is the first line
whose UIKit backend adopts the UIScene life cycle, which UIKit enforces for apps
built with the iOS 27 SDK (the 3.2.14 build was terminated at launch in the
Xcode 27.1 simulator). The fetch has now been run on macOS 27 / Xcode 27.1 for
the iOS-simulator and macOS builds; it has not been run on the Linux fleet
machine. Linux
portable checks use the installed SDL3 package, recording its version in the
verification results. Apple bundles statically link SDL3; preserve SDL's license
when distributing a build.

The optional FFmpeg target links the existing native cinematic layer against
external FFmpeg libraries. No FFmpeg source or binary is copied into this tree.
The CMake target is decoder/linkage integration, not a complete signed framework
packaging solution. A distribution build must audit the actual supplied FFmpeg
configuration and notices; the target rejects a `.a` dependency through the
explicit SDK-prefix path. Its current app bundle path does not embed FFmpeg.
FFmpeg licensing and source/relink requirements must be checked against the
selected build, following [FFmpeg's own license guidance](https://ffmpeg.org/legal.html).

## Not vendored: tools, oracles and proposed libraries

- **Unicorn / QEMU softfloat** — the fp80 oracle `tests/glm_wave1/fp80_oracle.py`
  names Unicorn 2.1.4 with QEMU's softfloat as its value-evidence engine in its
  own docstring. It is a dev-time installed package used for offline synthetic
  vectors; no Unicorn or QEMU source is vendored, and no exactness claim is
  derived from it here.
- **FEX-Emu and QEMU as x87 libraries** — evaluated and documented as prior art
  in `docs/research/prior-art/recomp-tooling.md`; **proposed, not vendored**.
  Their SoftFloat subtrees carry separate BSD notices; nothing was copied from
  them.
- **`reference/` checkouts** — AbyssEngine (MIT root, pinned above), the GPL
  AbyssEngineOld/OpenDiablo2 trees, and the other prior-art repositories under
  `reference/` are read-only study inputs. The wave-12 license sweep (license
  notice and SPDX grep over `runtime/`, `tools/`, `platform/`, `tests/`,
  `metadata/`) found no vendored third-party source outside
  `third_party/softfloat/` and the verbatim `platform/apple/licenses/`
  notice copy documented above.

## Private translated game

The generated C, object files and translated `libgame114b` remain under ignored
`build/` or `priv/`. The original PE is hashed at configure time and later imported
as private loader data; it is never a bundle resource. No game archives, image
bytes, game fonts, saves or generated C are committed by the Apple work.
A personal app containing the user's translated game is not the same artifact as
an independently redistributable host shell; static recompilation is not a
copyright license. This inventory does not authorize distributing game-derived
native code or user assets.
