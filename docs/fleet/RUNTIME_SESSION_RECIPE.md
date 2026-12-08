# Portable runtime-session recipe — exact source-only composition run

Owner: `w41-composition-portable`. This is the single documented standalone
reproduction for the **completed** w40 game_runtime_session composition test
`tests/astra_wave40/game_runtime_session_test.c` — real runtime preparation,
child group, Apple/session coordinator, native primary, USER32 input host,
game audio binding, DirectSound adapters and PCM mixer, real SDL3 modules, and
exactly the three link wrappers (`pthread_create`, `pthread_join`, `munmap`)
— that needs **no ignored `build/*/verify.py` private helper**. Every command
below reuses only authored tracked sources, the tracked runner engine
`tools/run_fleet_fixture.py` (imported read-only) and installed `pkg-config`
modules. Nothing is installed; no runner or checker file is edited; the ignored
w40 helper is never executed.

Rules observed by every command: run from the repository root, one nice-10
compiler at a time, fresh unique output directory per run under
`build/w41-composition-portable/`, assertions enabled, C11
`-Wall -Wextra -Werror`, ASan/UBSan with `-fno-sanitize-recover=all`
exactly as the published verification used. No Blizzard bytes: the only image
is the inert authored PE built inside the test itself.

## Scope and exclusions

- This recipe reproduces the **w40 composition test only**. It is not the
  active `w41-session-independent-review` review test, not an aggregate or
  canonical build, not a `make` target, not a boot or gameplay run, and not a
  production cooperative-capability, worker-binding, activation or Apple-device
  claim. The test's primary is an ordinary host callback; PCM rendering is
  silence; the authored child RET byte is never executed.
- `runtime/src/winshim.c`, `runtime/include/d2r/winshim.h` and
  `runtime/include/d2r/video_driver.h` are actively changing under their
  wave-41 owners (see the drift label below). This recipe therefore certifies a
  **frozen snapshot**, not the moving tree.
- No shared Makefile/runner allowlist change is made; registering this lane is
  left to root (see `docs/fleet/status/w41-composition-portable.md`).

## The frozen closure

36 compile inputs (test + 35 sources, exact link order) plus the 36 project
headers transitively included by the closure at freeze time, exactly as frozen
by root's run `build/w40-session-runtime-compose/run-scpflben/` (ignored
directory; its `inputs.json` SHA-256 manifest is embedded machine-checkably in
`tests/astra_wave41/test_runtime_session_recipe.py` as `FROZEN_SHA256`, 72
entries, so the freeze record survives in tracked source). The include
directories have grown since that freeze (a fresh runner freeze today records
more headers); drift is computed against the embedded manifest file by file,
so only frozen inputs that changed are reported:

- test: `tests/astra_wave40/game_runtime_session_test.c`
- platform/apple: `apple_session.c`, `apple_audio.c`, `apple_lifecycle.c`,
  `apple_user32_input.c`, `apple_controls.c`
- platform/host: `sdl_audio.c`, `game_session.c`, `user32_host_input.c`,
  `sdl_input.c`, `game_runtime.c`, `game_runtime_session.c`,
  `game_audio_binding.c`
- runtime/src: `dsound_adapters.c`, `mixer.c`, `winshim.c`, `dispatch.c`,
  `cpu.c`, `pe_image.c`, `address_space.c`, `user32shim.c`, `palette.c`,
  `kernel32_memory_adapters.c`, `kernel32_process_adapters.c`,
  `kernel32_files_adapters.c`, `kernel32_sync_adapters.c`,
  `kernel32_text_adapters.c`, `advapi_adapters.c`, `user32_adapters.c`,
  `gdi32_adapters.c`, `misc_adapters.c`, `audio_stub_adapters.c`,
  `import_gap_adapters.c`, `kernel32_boot_adapters.c`,
  `socket_stub_adapters.c`, `winsock_adapters.c`
- include dirs: `runtime/include`, `platform/host`, `platform/apple`
- link: `-Wl,--wrap=pthread_create -Wl,--wrap=pthread_join
  -Wl,--wrap=munmap -pthread -lm`
- external: SDL3 development files through exactly one pkg-config `sdl3`
  cflags/libs substitution in the command above (the only external library)

## Portable command

```sh
mkdir -p build/w41-composition-portable
out=$(mktemp -d "$PWD/build/w41-composition-portable/recipe-XXXXXXXX")
nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror -fno-strict-aliasing \
  -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -Iruntime/include -Iplatform/host -Iplatform/apple \
  tests/astra_wave40/game_runtime_session_test.c \
  platform/apple/apple_session.c \
  platform/apple/apple_audio.c \
  platform/apple/apple_lifecycle.c \
  platform/apple/apple_user32_input.c \
  platform/apple/apple_controls.c \
  platform/host/sdl_audio.c \
  platform/host/game_session.c \
  platform/host/user32_host_input.c \
  platform/host/sdl_input.c \
  runtime/src/dsound_adapters.c \
  runtime/src/mixer.c \
  runtime/src/winshim.c \
  runtime/src/dispatch.c \
  runtime/src/cpu.c \
  runtime/src/pe_image.c \
  runtime/src/address_space.c \
  runtime/src/user32shim.c \
  runtime/src/palette.c \
  platform/host/game_runtime.c \
  platform/host/game_runtime_session.c \
  platform/host/game_audio_binding.c \
  runtime/src/kernel32_memory_adapters.c \
  runtime/src/kernel32_process_adapters.c \
  runtime/src/kernel32_files_adapters.c \
  runtime/src/kernel32_sync_adapters.c \
  runtime/src/kernel32_text_adapters.c \
  runtime/src/advapi_adapters.c \
  runtime/src/user32_adapters.c \
  runtime/src/gdi32_adapters.c \
  runtime/src/misc_adapters.c \
  runtime/src/audio_stub_adapters.c \
  runtime/src/import_gap_adapters.c \
  runtime/src/kernel32_boot_adapters.c \
  runtime/src/socket_stub_adapters.c \
  runtime/src/winsock_adapters.c \
  $(pkg-config --cflags --libs sdl3) \
  -Wl,--wrap=pthread_create -Wl,--wrap=pthread_join -Wl,--wrap=munmap \
  -pthread -lm -o "$out/test"
timeout 20s "$out/test"
```

Repeat with `clang` in place of `gcc` only when a second compiler is
deliberately wanted; this recipe's default is exactly one compiler per run.
Expected (exit 0, alarm(20) bounds the binary):

```text
PASS mode 0: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 1: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 2: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 3: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS runtime-session composition: natural/stop/unstarted/create-failure; owner/reentry; real child, producer and output joins
```

## Drift label

Publication: 2026-10-07. Frozen reference: root's
`build/w40-session-runtime-compose/run-scpflben/` (GCC/Clang, ASan/UBSan, zero
drift at its own run time). At publication the live worktree drifted from that
frozen manifest in exactly these files:

- `runtime/src/winshim.c` and `runtime/include/d2r/winshim.h` —
  `w41-worker-stop-binding` (active worker-binding implementation);
- `runtime/include/d2r/video_driver.h` — `w41-pixel-contract-doc`
  (independently inspected as comment-only by `w41-session-independent-review`);
- `runtime/src/dispatch.c` and `runtime/include/d2r/dispatch.h` — unattributed at publication: a dispatch production adapter for worker-stop binding was requested in the `w41-worker-stop-binding` outbox, and both files moved while this recipe was written.

This label is a dated publication-time fact, **not** a claim that the worktree
matches any branch or label; the recipe never asserts a repository state. The
frozen manifest itself is authoritative, and drift is re-checked on every test
run (each differing file is printed as a `DRIFT` line):

```sh
python3 tests/astra_wave41/test_runtime_session_recipe.py
```

If drift is reported, the portable command above still compiles the **current**
worktree sources; to certify an updated closure, freeze the inputs again (the
opt-in runner below does this automatically per run) and record a new dated
label in this section.

## Explicit dependencies

The lane has exactly one external library dependency and no network, device or
private-file inputs. Required toolchain: a C11 compiler (`gcc` or `clang`),
`pkg-config` with the `sdl3` module (SDL3 development files; the verification
used SDL3 3.4.16), POSIX threads, libm, `python3` for the regression/runner,
and a linker supporting `-Wl,--wrap` (GNU ld/gold/lld). Compiles and test runs
are strictly sequential, one at a time under `nice -n 10`, and the test binary
run is bounded by `timeout` (20s; the binary's own `alarm(20)` agrees).

Probe before running:

```sh
pkg-config --exists sdl3 && echo SDL3-READY || echo SDL3-MISSING
```

- `SDL3-READY`: run the portable command and/or the source-only runner below.
- `SDL3-MISSING` (or `pkg-config` itself absent): the lane is
  **DEPENDENCY_MISSING** — report it as not run with this exact probe as
  evidence; do not fail it as a product defect, do not silently skip it, and
  do not install anything. The static recipe regression stays fully runnable
  without SDL3 and without a compiler.

## Source-only runner (opt-in, one compiler, bounded)

The tracked engine `tools/run_fleet_fixture.py` is imported read-only by the
recipe test with an authored spec equal to the frozen closure above
(this lane is deliberately **not** in the shared runner allowlist; no runner,
Makefile or CI file is edited). The runner freezes the current inputs into a
unique per-run directory under `build/w41-composition-portable/`, compiles once
per compiler at nice 10 with the exact published flags, runs the binary bounded
by its own `alarm(20)`/`run_timeout`, writes `inputs-sha256.json`, logs,
`results.json` and the drift list, and labels a missing compiler/pkg-config/
SDL3 as `DEPENDENCY_MISSING` with the probe reason:

```sh
D2R_RUNTIME_SESSION_RECIPE_LIVE=1 python3 tests/astra_wave41/test_runtime_session_recipe.py
D2R_RUNTIME_SESSION_RECIPE_LIVE=1 D2R_RECIPE_CC=clang python3 tests/astra_wave41/test_runtime_session_recipe.py
```

Default compiler is `gcc`; the sanitizer mode is fixed to the published
`asan-ubsan`. Missing SDL3 is honest: the live lane skips with the literal
`DEPENDENCY_MISSING` reason plus probe evidence, never a fake pass. The full
GCC+Clang matrix is intentionally **not** repeated here; root's frozen
run already certifies both compilers for this closure.

## Recipe regression

Static, deterministic, no compiler and no SDL3 required: it re-parses this doc,
checks the portable command token-for-token against the frozen closure,
verifies every input exists, forbids ignored-helper/`priv/`/`make`/foreign
build paths inside commands, asserts the explicit dependency list and honest
missing-SDL behaviour, checks the drift label and prints the live `DRIFT`
lines against the embedded frozen manifest, and adds no new C test:

```sh
python3 tests/astra_wave41/test_runtime_session_recipe.py
```

## Evidence (2026-10-07, this worktree)

Static recipe regression (no compiler, no SDL needed):

```text
$ python3 -B tests/astra_wave41/test_runtime_session_recipe.py
SDL3-READY (SDL3 3.4.16)
DRIFT vs run-scpflben frozen manifest (5 file(s)):
DRIFT runtime/include/d2r/dispatch.h
DRIFT runtime/include/d2r/video_driver.h
DRIFT runtime/include/d2r/winshim.h
DRIFT runtime/src/dispatch.c
DRIFT runtime/src/winshim.c
Ran 15 tests in 0.006s
OK (skipped=1)            # the skipped test is the opt-in live lane
```

Missing-dependency behaviour, demonstrated by masking `pkg-config`
(`PATH=/tmp/opencode/fakebin gcc+nice only`) with the live lane enabled:

```text
test_published_recipe_passes_one_frozen_bounded_compiler ... skipped 'DEPENDENCY_MISSING: pkg-config not found (needed for sdl3)'
OK (skipped=1)
```

Source-only runner, one compiler (GCC 16.1.1, ASan/UBSan, nice 10, current
inputs frozen into a unique run dir; the 5-file drift above was frozen into it
and passed as-is — a point-in-time result, not a repository-state claim):

```text
RUN .../build/w41-composition-portable/20261007T212614Z-lvcd9e_0
LIVE runtime-session gcc asan-ubsan -> PASS (drift 0 file(s))   # drift during the 10s run
run log (exit 0; compile 10.28s, run 0.17s):
PASS mode 0: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 1: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 2: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS mode 3: real runtime/session/group; ordered fences/media/retire/release; retained retries
PASS runtime-session composition: natural/stop/unstarted/create-failure; owner/reentry; real child, producer and output joins
LIVE DRIFT vs frozen manifest: 5 file(s)
```

The portable command exactly as published above, verbatim, unique
`recipe-B87iQThH` directory, `exit=0`:

```text
PASS mode 0 ... PASS mode 3 and
PASS runtime-session composition: natural/stop/unstarted/create-failure; owner/reentry; real child, producer and output joins
exit=0 out=.../build/w41-composition-portable/recipe-B87iQThH
```

`python3 -B tools/repo_guard.py tree` stays clean (pasted in
`docs/fleet/status/w41-composition-portable.md`).

Limits: composition test evidence only — no gameplay, boot, activation,
Apple-device, cooperative-capability or worker-binding certification; no
aggregate/canonical build; no private assets; no ignored helper executed; no
file outside this recipe's ownership modified. The live pass certifies the
inputs frozen at its own run timestamp (drifting winshim/dispatch included as
they stood); it does not certify the moving tree or any future state.

## Recipe regression evidence retention

The live runner keeps per-run `inputs-sha256.json`, exact compile/run argv,
logs and `results.json` under the unique run directory it prints
(`RUN build/w41-composition-portable/<stamp>-<rand>`), so any pass can be
re-derived from the saved closure without this worktree's state.
