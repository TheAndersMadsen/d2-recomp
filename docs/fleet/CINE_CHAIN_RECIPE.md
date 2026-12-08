# Cine full-chain recipe — portable authored IAT/binding/provider reproduction

Owner: `w43-chain-portable`. Single documented standalone reproduction for the
completed w42 authored cinematic full-chain test
[tests/astra_wave42/cine_full_chain_test.c](../../tests/astra_wave42/cine_full_chain_test.c)
(see [CINE_FULL_CHAIN.md](CINE_FULL_CHAIN.md)) that needs **no ignored
`build/w42-cine-full-chain/verify.py` private runner**: every command below
uses only tracked repository sources, a C11 compiler and `pkg-config sdl3`.
Nothing is installed; no Makefile, CI, production or header file is edited.
The fixture, its contract and its frozen acceptance stay with
[CINE_FULL_CHAIN.md](CINE_FULL_CHAIN.md); this doc only makes that
verification reproducible after `build/` is wiped.

Rules observed by the lane: run from the repository root, one nice-10
compiler at a time, fresh unique output directory per run under
`build/w43-chain-portable/`, inputs hashed into the run directory **before**
the compile (the freeze seal), bounded with `timeout 120s` compile /
`timeout 30s` run, assertions enabled (never compile with `NDEBUG`), C11
`-Wall -Wextra -Werror`. Authored pixels only — no Blizzard bytes, game
assets or live playback.

## Distinct from the other cine recipes

- [PACKED_PRESENT_RECIPE.md](PACKED_PRESENT_RECIPE.md) (`w42-packed-recipe`)
  reproduces the packed-presentation adapter alone, with a mock backend and
  an **optional** SDL lane. This recipe is the **actual chain**: the authored
  PE/IAT builder in `tests/claude_wave4/audio_stub_test.c` routes
  BinkOpen/BinkWait/BinkDoFrame/BinkCopyToBuffer/BinkNextFrame through real
  import dispatch, the cine binding refuses to open before explicit opt-in
  callback installation, and the playback provider, decoder bridge, frame
  session, frame copy, graphics-lock publication, surface owner/bridge,
  packed presenter and SDL3 dummy/software readback all run in one process.
- [CINE_PORTABLE_RECIPE.md](CINE_PORTABLE_RECIPE.md)
  (`w33-cine-portable-recipe`) covers the individual frame copy/session/rate
  lanes; it links neither the cine binding nor the PE fixture.
- The decoder seam here is the **authored 56-byte `RAW2` fixture** (header
  plus two 3x2 RGBA frames) parsed by test implementations of the low-level
  `cine.h` interface. This is **not Bink and not FFmpeg codec evidence**;
  the production bridge requires verified Bink metadata, so an arbitrary
  real clip cannot enter this chain. No hardware GPU, real display, live
  Glide routing, audio playback or game boot is exercised: the SDL
  dummy/software backend writes PPM files that are compared byte for byte
  against independent literals. A PASS here is a host-side authored-fixture
  result — **not** a display-parity, movie-playback or real-game activation
  claim; the accepted frozen early Linux gameplay closure is separate
  evidence owned elsewhere.

## Hard dependencies and the opt-in playback define

- **SDL3 is required, not optional**: `main` creates the SDL video window
  unconditionally, so there is no SDL-free lane. Probe first:

  ```sh
  pkg-config --exists sdl3 && echo SDL-READY || echo SDL-MISSING
  ```

  `SDL-MISSING` (or `pkg-config` itself absent) means this recipe is
  **DEPENDENCY_MISSING** on that machine: report it as not run with the
  probe output as evidence, and do not install anything or invent a
  substitute success. On the accepted host `pkg-config --cflags --libs
  sdl3` resolves to `-lSDL3` (SDL 3.4.16).
- **`-DD2R_CINE_BINDING_PLAYBACK` must be on the one compile command.** The
  whole chain is a single `gcc` invocation, so the define reaches **every
  translation unit**: `platform/host/cine_playback_provider.c` `#error`s
  without it, and `platform/host/cine_binding.c` only builds its playback
  surface under it. Do not split the closure into per-TU compile steps —
  a split that drops the define from any TU is a build failure, not a
  variant recipe.

## Closure (tracked sources only) and freeze seal

Exactly the accepted w42/root-rerun compile set, in this order — the test
first, then the cine/host TUs, then the runtime TUs. The test `#include`s
`tests/claude_wave4/audio_stub_test.c` (the authored PE/IAT fixture), so
that file is compiled content even though it is not an argv entry; the seal
covers it:

- test: `tests/astra_wave42/cine_full_chain_test.c` (+ included
  `tests/claude_wave4/audio_stub_test.c`)
- `platform/host/cine_packed_present.c`, `platform/host/cine_graphics_lock.c`,
  `platform/host/cine_surface_owner.c`,
  `platform/host/cine_surface_provider_bridge.c`,
  `platform/host/cine_playback_provider.c`, `platform/host/cine_binding.c`,
  `platform/host/cine_decoder_bridge.c`, `platform/host/cine_frame_session.c`,
  `platform/host/cine_frame_copy.c`, `platform/host/sdl_video.c`,
  `platform/host/sdl_input.c`
- `runtime/src/audio_stub_adapters.c`, `runtime/src/dispatch.c`,
  `runtime/src/cpu.c`, `runtime/src/pe_image.c`,
  `runtime/src/address_space.c`, `runtime/src/winshim.c`
- include dirs `runtime/include`, `platform/host`; link `-pthread -lm`
  plus `$(pkg-config --cflags --libs sdl3)`; `-ffunction-sections
  -fdata-sections -Wl,--gc-sections`

The freeze seal is the 83-entry SHA-256 set: the 19 `.c` files above plus
every header under `runtime/include` and `platform/host`, written **before**
the compile so later worktree movement cannot poison the run's evidence.

## Lane 1 — one bounded GCC run (freeze → compile → run)

```sh
mkdir -p build/w43-chain-portable
out=$(mktemp -d build/w43-chain-portable/run-XXXXXX)
{ sha256sum tests/astra_wave42/cine_full_chain_test.c \
    tests/claude_wave4/audio_stub_test.c \
    platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c \
    platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c \
    platform/host/cine_playback_provider.c platform/host/cine_binding.c \
    platform/host/cine_decoder_bridge.c platform/host/cine_frame_session.c \
    platform/host/cine_frame_copy.c platform/host/sdl_video.c \
    platform/host/sdl_input.c runtime/src/audio_stub_adapters.c \
    runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
    runtime/src/address_space.c runtime/src/winshim.c; \
  find runtime/include platform/host -name '*.h' | sort | xargs sha256sum; \
} > "$out/inputs.txt"
sdlflags=$(pkg-config --cflags --libs sdl3)
timeout 120s nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -DD2R_CINE_BINDING_PLAYBACK -Iruntime/include -Iplatform/host \
  -ffunction-sections -fdata-sections \
  tests/astra_wave42/cine_full_chain_test.c \
  platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c \
  platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c \
  platform/host/cine_playback_provider.c platform/host/cine_binding.c \
  platform/host/cine_decoder_bridge.c platform/host/cine_frame_session.c \
  platform/host/cine_frame_copy.c platform/host/sdl_video.c \
  platform/host/sdl_input.c runtime/src/audio_stub_adapters.c \
  runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
  runtime/src/address_space.c runtime/src/winshim.c \
  -Wl,--gc-sections -pthread -lm $sdlflags -o "$out/gcc-chain"
mkdir -p "$out/data"
SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software ASAN_OPTIONS=detect_leaks=1 \
  timeout 30s nice -n 10 "$out/gcc-chain" "$out/data"
```

This is the root-rerun GCC argv with only the output/data locations moved
inside the unique run directory. Expected stdout — the SDL banner on stderr
followed by exactly these three PASS lines:

```text
d2r_host: render backend 'software' (video driver 'dummy')
PASS authored full chain: IAT/binding/provider/decoder-bridge/session/copy/graphics/owner/packed/SDL
PASS exact 3x2 RGB: 2 frames x 2 orders; opaque upload; 4096-byte guards; rational wait; decode cache
PASS unlock/stale-token/reallocation/closed refusal; 6 uploads/presents; decoder/surface/arena cleanup
```

and inside `$out/data`: `movie.raw2` (the 56 authored bytes) plus four
`frame-<1,2>-order-<0,1>.ppm` readbacks, each `P6 3 2 255` with the exact
18 RGB bytes of the corresponding authored frame. Nothing is written outside
`build/w43-chain-portable/`.

Clang and Clang ASan/UBSan evidence comes from the frozen root rerun below;
it is not a lane here. A fresh Clang/san rerun would be a **new labeled
run** with the same closure plus
`-fsanitize=address,undefined -fno-sanitize-recover=all
-fno-omit-frame-pointer` and `ASAN_OPTIONS=detect_leaks=1` — never an
extension of the frozen evidence.

## Retained frozen evidence and honest drift

The root rerun `build/w42-cine-full-chain/run-p5_zsj0q/` re-ran the full
GCC, Clang and Clang ASan/UBSan matrix to completion on 2026-10-07 with the
exact argv above (`commands.json`), an 83-entry input manifest
(`manifest.json`) and final `drift.json == []` at its freeze. This recipe
cross-checks that run read-only when it exists and skips cleanly when
`build/` has been wiped; a PASS of the lane below never extends or
re-certifies that frozen run.

Drift is reported, never hidden. Since that rerun,
`runtime/src/winshim.c` and `runtime/include/d2r/winshim.h` are **actively
changing under `w43-worker-rollback`** (failed-launch rollback repair), so
a current-tree run is expected to seal `WORKTREE-DRIFTED` on exactly those
two files; any other difference is labeled new drift. A green line with
drift proves the current tree, not the frozen snapshot.

## Recipe regression

```sh
python3 tests/astra_wave43/test_cine_chain_recipe.py
```

Static, deterministic, no compiler needed: it re-parses this doc, checks the
single lane token-for-token against the sealed 83-entry closure (embedded
from the root rerun), verifies every closure input exists in the worktree
(a missing source is a hard, named failure), proves the playback define is
load-bearing (`cine_playback_provider.c` `#error`, `cine_binding.c` opt-in
surface) and present on the single whole-closure compile command, checks the
SDL required-dependency wording and probe, verifies the authored `RAW2`
bytes and expected PPM pixels used for independent verification, forbids
`make`, `verify.py` and `priv/` inside command fences, asserts no duplicate
copy of the fixture was added under `tests/astra_wave43/`, and — when the
ignored frozen run still exists — cross-checks it read-only (manifest,
GCC argv, recorded `drift.json == []`), skipping cleanly when `build/` is
wiped.

Opt-in live lane — unique frozen run dir, hash seal before compile, exactly
one nice-10 GCC compile+run, honest drift labels, byte-exact PPM check:

```sh
D2R_CINE_CHAIN_RECIPE_LIVE=1 python3 tests/astra_wave43/test_cine_chain_recipe.py
```
