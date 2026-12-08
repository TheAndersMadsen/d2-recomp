# Packed present recipe — portable w41 packed presentation reproduction

Owner: `w42-packed-recipe`. Single documented standalone reproduction for the
completed w41 packed presentation adapter test
[tests/astra_wave41/cine_packed_present_test.c](../../tests/astra_wave41/cine_packed_present_test.c)
(see [CINE_PACKED_PRESENT.md](CINE_PACKED_PRESENT.md)) that needs **no ignored
`build/w41-packed-presentation/verify.py` private runner**: every command uses
only tracked repository sources, a C11 compiler and — only for the optional
exact readback lane — `pkg-config sdl3`. Nothing is installed; no Makefile,
CI, production or header file is edited. The adapter itself, its contract and
its frozen acceptance stay with [CINE_PACKED_PRESENT.md](CINE_PACKED_PRESENT.md);
this doc only makes that verification reproducible after `build/` is wiped.

Rules observed by every lane: run from the repository root, one nice-10
compiler at a time, fresh unique output directory per run under
`build/w42-packed-recipe/`, inputs hashed into the run directory **before**
the compile (the hash seal), runs bounded with `timeout 30s`, assertions
enabled, C11 `-Wall -Wextra -Werror`. Authored pixels only — no Blizzard
bytes, game assets or live playback; a missing environment is reported, never
papered over with an invented success.

## Closure (tracked sources only)

Plain lane — exactly the accepted w41 compile set, in this order:

- test: `tests/astra_wave41/cine_packed_present_test.c` (referenced in place;
  this wave adds no copy of it)
- `platform/host/cine_packed_present.c`, `platform/host/cine_graphics_lock.c`,
  `platform/host/cine_surface_owner.c`,
  `platform/host/cine_surface_provider_bridge.c`
- `runtime/src/address_space.c`, `runtime/src/palette.c`
- include dirs `runtime/include`, `platform/host`
- link: `-pthread -Wl,--wrap=d2r_mem_host_ptr` (the fixture's wrap forwards to
  the real `d2r_mem_host_ptr`; it never stubs it)

Optional SDL lane adds `platform/host/sdl_video.c`,
`platform/host/sdl_input.c`, `-DTEST_SDL -ffunction-sections
-fdata-sections -Wl,--gc-sections` and `$(pkg-config --cflags --libs sdl3)`.

The hash seal covers the nine `.c` files above plus every header under
`runtime/include` and `platform/host` (73 entries on the accepted w41 run:
nine `.c` + 64 `.h`), written in `sha256sum` form so it can be compared line
for line with the sealed `build/w41-packed-presentation/run-0u5x5cwa/manifest.txt`.

## Lane 1 — portable core (mock backend, no SDL)

```sh
out=$(mktemp -d build/w42-packed-recipe/plain-XXXXXX)
{ sha256sum tests/astra_wave41/cine_packed_present_test.c \
    platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c \
    platform/host/cine_surface_owner.c \
    platform/host/cine_surface_provider_bridge.c \
    runtime/src/address_space.c runtime/src/palette.c \
    platform/host/sdl_video.c platform/host/sdl_input.c; \
  find runtime/include platform/host -name '*.h' | sort | xargs sha256sum;
} > "$out/inputs.txt"
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -g -pthread \
  -Iruntime/include -Iplatform/host -Wl,--wrap=d2r_mem_host_ptr \
  platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c \
  platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c \
  runtime/src/address_space.c runtime/src/palette.c \
  tests/astra_wave41/cine_packed_present_test.c -o "$out/gcc-test"
timeout 30s nice -n 10 "$out/gcc-test"
```

This is the accepted w41 GCC command with only the output directory changed;
the seal lists the full nine-source closure even though lane 1 compiles seven
of them, so both lanes seal identically. Expected (stdout):
`PASS real mock: pixels BGR0/RGB0 opaque, guards, pin, rejection, resize, teardown`.

## SDL3 dependency policy (probe first)

SDL3 is an optional dependency, handled honestly. Probe before lane 2:

```sh
pkg-config --exists sdl3 && echo SDL-READY || echo SDL-MISSING
```

- `SDL-READY`: run the lane below. On this host `pkg-config --cflags --libs
  sdl3` resolves to `-lSDL3` (SDL 3.4.16, as recorded by the accepted run).
- `SDL-MISSING` (or `pkg-config` itself absent): lane 2 is
  **DEPENDENCY_MISSING** — report it as not run, with the probe output as the
  evidence. Do not fail it, do not silently skip it, and do not install
  anything. Lane 1 stays fully runnable without SDL. Never substitute an
  invented readback "success": the lane's entire value is the exact 3x2 RGB
  pixel comparison against authored expected values, so an environment that
  cannot run it must say so explicitly.

## Lane 2 — optional SDL3 exact readback

```sh
out=$(mktemp -d build/w42-packed-recipe/sdl-XXXXXX)
{ sha256sum tests/astra_wave41/cine_packed_present_test.c \
    platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c \
    platform/host/cine_surface_owner.c \
    platform/host/cine_surface_provider_bridge.c \
    runtime/src/address_space.c runtime/src/palette.c \
    platform/host/sdl_video.c platform/host/sdl_input.c; \
  find runtime/include platform/host -name '*.h' | sort | xargs sha256sum;
} > "$out/inputs.txt"
sdlflags=$(pkg-config --cflags --libs sdl3)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -g -pthread \
  -Iruntime/include -Iplatform/host -Wl,--wrap=d2r_mem_host_ptr \
  -DTEST_SDL -ffunction-sections -fdata-sections \
  platform/host/cine_packed_present.c platform/host/cine_graphics_lock.c \
  platform/host/cine_surface_owner.c platform/host/cine_surface_provider_bridge.c \
  runtime/src/address_space.c runtime/src/palette.c \
  tests/astra_wave41/cine_packed_present_test.c \
  platform/host/sdl_video.c platform/host/sdl_input.c \
  -Wl,--gc-sections $sdlflags -o "$out/sdl-test"
SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
  timeout 30s nice -n 10 "$out/sdl-test" "$out/pixels.ppm"
```

Expected: the SDL log banner
`d2r_host: render backend 'software' (video driver 'dummy')` (stderr), then
`PASS SDL dummy: exact 3x2 RGB readback plus adapter lifecycle checks`
(stdout). The PPM lands inside the same unique run directory; nothing is
written outside `build/w42-packed-recipe/`.

## Retained w41 frozen evidence

GCC and Clang plain, Clang ASan+UBSan and the SDL dummy lane all completed in
the accepted frozen run `build/w41-packed-presentation/run-0u5x5cwa/`
(73-entry `manifest.txt`, `DRIFT []`); the full commands and output are
preserved in [CINE_PACKED_PRESENT.md](CINE_PACKED_PRESENT.md). This recipe
does not repeat the sanitizer matrix or the Clang lane; if a fresh seal is
published for them, label it as a new run instead of extending the w41
evidence. Nothing here claims macOS/iOS delivery or gameplay: the accepted
early Linux gameplay closure is a separate, already-frozen result owned
elsewhere.

## Recipe regression

```sh
python3 tests/astra_wave42/test_packed_present_recipe.py
```

Static, deterministic, no compiler required: it re-parses this doc, checks
both lanes token-for-token against the literal accepted w41 closure, verifies
every closure input exists (a missing source is a hard, named failure —
worktree state, not a silent skip), checks the fixture forwards
`d2r_mem_host_ptr` to the real implementation instead of stubbing it, checks
the SDL path really compares every expected pixel and reads the PPM to EOF,
forbids `make` / `verify.py` / `priv/` inside command fences, and asserts no
duplicate C fixture was added under `tests/astra_wave42/`. When the ignored
frozen run still exists it is cross-checked read-only (sealed closure set,
recorded commands, recorded PASS lines, `DRIFT []`) and skips cleanly when
`build/` has been wiped.

Opt-in live lane — unique frozen run dir, hash seal, drift label, one bounded
GCC compile and run:

```sh
D2R_PACKED_PRESENT_RECIPE_LIVE=1 python3 tests/astra_wave42/test_packed_present_recipe.py
```

The live lane snapshots the closure into `build/w42-packed-recipe/<ts>-*/,
writes `inputs.txt` (same `sha256sum` format as the w41 manifest), labels the
result `WORKTREE` or `WORKTREE-DRIFTED` against the sealed w41 manifest (a
green line is never mistaken for fresh-HEAD proof; shared inputs may
legitimately move under their own owners), and compiles and runs exactly one
GCC plain lane. The optional SDL lane additionally requires
`D2R_PACKED_PRESENT_RECIPE_SDL=1` and honors the dependency policy above.
