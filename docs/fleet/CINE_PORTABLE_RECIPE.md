# Portable cine recipe — copy, session, rate metadata (no private runner)

Owner: `w33-cine-portable-recipe`. This is the single documented standalone
reproduction for the four completed cinematic lanes —
[cine frame copy](CINE_FRAME_COPY.md) (w28),
[cine frame session](CINE_FRAME_SESSION.md) (w29),
[exact Bink rate](CINE_RATE.md) (w31) and
[independent rate review](CINE_RATE_REVIEW.md) (w32) — that needs **no ignored
`build/*/verify.py` private runner**. Every command reuses only the authored
tests, the production modules named below, and installed `pkg-config` modules;
nothing is installed and no runner or checker file is edited.

Rules observed by every command: run from the repository root, one nice-10
compiler at a time, fresh unique output directory per run under
`build/w33-cine-portable-recipe/`, assertions enabled, C11
`-Wall -Wextra -Werror`. No Blizzard bytes, movie assets or original decoder
output are used; all fixtures are authored data.

## Scope and exclusions

- `platform/host/cine_decoder_bridge.[ch]` is **excluded on purpose**: it is
  actively changing under `w32-cine-rate-integration` and is not an acceptance
  input for this recipe. No lane below links or includes it. The bridge's
  exit/canonical and boot integration stay with their owners
  (`w32-bridge-exit`, `w32-build-finish`); gallery, header checker and
  acceptance index stay with `w32-gallery-current`, `w31-headers-next` and
  `w32-acceptance-refresh`.
- No aggregate/canonical build, no `make` target, no boot or gameplay run, no
  private retained build scripts. Nothing tracked is written except this doc
  and `tests/astra_wave33/test_cine_recipe.py`.
- Clang uses exactly the same arguments as GCC per lane. For the sanitizer
  lane add `-fsanitize=address,undefined -fno-sanitize-recover=all
  -fno-omit-frame-pointer` and run with `ASAN_OPTIONS=detect_leaks=1`
  (published sanitizer semantics of all four source docs).

## Lane 1 — cine-frame-copy (w28)

Closure: test `tests/astra_wave28/cine_frame_copy_test.c`; sources
`platform/host/cine_frame_copy.c`, `runtime/src/address_space.c`; header
`platform/host/cine_frame_copy.h`; include dirs `runtime/include`,
`platform/host`; link: none; pkg-config: none (no FFmpeg/SDL).

```sh
out=$(mktemp -d build/w33-cine-portable-recipe/copy-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host \
  tests/astra_wave28/cine_frame_copy_test.c platform/host/cine_frame_copy.c \
  runtime/src/address_space.c -o "$out/copy"
nice -n 10 "$out/copy"
```

This is the published portable command from [CINE_FRAME_COPY.md](CINE_FRAME_COPY.md)
with only the output directory/binary name changed. Expected:
`cine frame copy: PASS (208 checks; ...)`.

## Lane 2 — cine-frame-session (w29)

Closure: test `tests/astra_wave29/cine_frame_session_test.c`; sources
`platform/host/cine_frame_session.c`, `platform/host/cine_frame_copy.c`,
`runtime/src/address_space.c`; headers `platform/host/cine_frame_session.h`,
`platform/host/cine_frame_copy.h`; include dirs `runtime/include`,
`platform/host`; link: none; pkg-config: none.

```sh
out=$(mktemp -d build/w33-cine-portable-recipe/session-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host \
  tests/astra_wave29/cine_frame_session_test.c \
  platform/host/cine_frame_session.c platform/host/cine_frame_copy.c \
  runtime/src/address_space.c -o "$out/session"
nice -n 10 "$out/session"
```

Published source: [CINE_FRAME_SESSION.md](CINE_FRAME_SESSION.md). Expected:
`cine frame session: PASS (243 checks; ...)`.

## Lane 3 — cine-rate (w31)

Closure: test `tests/astra_wave31/cine_rate_test.c`; sources
`platform/host/cine_binding.c`, `runtime/src/audio_stub_adapters.c`,
`runtime/src/winshim.c`, `runtime/src/address_space.c`; include dirs
`runtime/include`, `platform/host`; link `-pthread -lm`; pkg-config
`libavformat libavcodec libswscale libswresample libavutil` (FFmpeg cflags and
libs, one substitution). The test itself `#include`s
`tests/astra_wave23/bink_lifecycle_test.c` and `platform/host/cine_ffmpeg.c`
relative to its own location — they are **not** linked separately, and
compiling from the repository root lets the relative includes resolve.

```sh
out=$(mktemp -d build/w33-cine-portable-recipe/rate-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host tests/astra_wave31/cine_rate_test.c \
  platform/host/cine_binding.c runtime/src/audio_stub_adapters.c \
  runtime/src/winshim.c runtime/src/address_space.c \
  $(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil) \
  -pthread -lm -o "$out/rate"
nice -n 10 "$out/rate"
```

Published source: [CINE_RATE.md](CINE_RATE.md). Expected: the structural,
lifecycle and rate `PASS` lines; the bounded real-clock lane prints
`real clock: SKIP (no private sample supplied)` because the private movie
sample is absent — the lane still exits 0 and never decodes real bytes here.

## Lane 4 — cine-rate-review (w32)

Closure: test `tests/astra_wave32/cine_rate_review_test.c` alone; it
`#include`s `platform/host/cine_ffmpeg.c` (which finds its own `cine.h`), so
FFmpeg headers/libs are the only external inputs; link `-lm`; no repo include
dir is needed beyond the pkg-config cflags. Authored metadata envelope only —
no payload ever reaches a decoder, and the actively-changing decoder bridge is
not compiled.

```sh
out=$(mktemp -d build/w33-cine-portable-recipe/review-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  tests/astra_wave32/cine_rate_review_test.c \
  $(pkg-config --cflags --libs libavformat libavcodec libswscale libswresample libavutil) \
  -lm -o "$out/review"
nice -n 10 "$out/review"
```

Published source: [CINE_RATE_REVIEW.md](CINE_RATE_REVIEW.md). Expected:
`cine_rate_review: PASS (5 boundary clocks, early cache reset, 20-byte caller guards)`.

## FFmpeg is an optional dependency — handled honestly

Lanes 3 and 4 need a system FFmpeg development install **only through
`pkg-config`**. Lanes 1 and 2 need nothing. Probe before running:

```sh
pkg-config --exists libavformat libavcodec libswscale libswresample libavutil \
  && echo FFMPEG-READY || echo FFMPEG-MISSING
```

- `FFMPEG-READY`: run all four lanes.
- `FFMPEG-MISSING` (or `pkg-config` itself absent): lanes 3 and 4 are
  **DEPENDENCY_MISSING** — report them as not run with this exact probe as
  evidence; do not fail them, do not silently skip them, and do not install
  anything. Lanes 1 and 2 remain fully runnable.
- `tests/astra_wave33/test_cine_recipe.py` encodes this split: it asserts the
  runner specs for lanes 1/2 have `pkg_config: None` and that this doc names
  exactly the five FFmpeg modules above for lanes 3/4.

## Frozen-lane alternative (lanes 1 and 2)

The shared runner snapshots, hashes and drift-checks the published inputs into
unique per-run directories — one nice-10 compiler at a time:

```sh
nice -n 10 python3 tools/run_fleet_fixture.py \
  --fixture cine-frame-copy --fixture cine-frame-session \
  --cc gcc --cc clang --out build/w33-cine-portable-recipe
```

Lanes 3 and 4 are not runner fixtures (the runner has no FFmpeg lane); the
commands above are their frozen-source equivalent — record `sha256sum` of the
closure files alongside the run when publishing evidence.

## Recipe regression

```sh
python3 tests/astra_wave33/test_cine_recipe.py
```

Static, deterministic, no compiler required: it re-parses this doc, checks
every command against the published runner specs (`tools/run_fleet_fixture.py`)
and the literal w31/w32 closures, verifies every referenced `.c`/`.h` exists,
forbids `verify.py` / `cine_decoder_bridge` / `make` / private `build/` paths
inside commands, asserts no new C test was added under `tests/astra_wave33/`,
and checks the FFmpeg split above. Opt-in live lane (compiles and runs the two
runner fixtures, nice 10, unique dirs):

```sh
D2R_CINE_RECIPE_LIVE=1 python3 tests/astra_wave33/test_cine_recipe.py
```

## Evidence (2026-10-07, this worktree)

Frozen runner (GCC 16.1.1, Clang 22.1.8, plain, nice 10), run dir
`build/w33-cine-portable-recipe/20261007T195237Z-4nyxg80o`:

```text
cine-frame-copy          gcc      plain       PASS
cine-frame-session       gcc      plain       PASS
cine-frame-copy          clang    plain       PASS
cine-frame-session       clang    plain       PASS
RESULT 4 passed, 0 expected-fail, 0 failed, 0 not run (dependency/source)
```

Portable commands as published above (unique `mktemp` dirs, sequential):

```text
copy lane    gcc/clang: cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
session lane gcc/clang: cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
rate lane    gcc/clang: metadata structural/query PASS; bink lifecycle PASS; rate PASS; real clock: SKIP (no private sample supplied)
review lane  gcc/clang: cine_rate_review: PASS (5 boundary clocks, early cache reset, 20-byte caller guards)
FFmpeg probe: FFMPEG-READY (pkg-config 63.1.102/10.1.102/7.1.102/61.1.102)
```

No aggregate/canonical build, boot, gameplay run, install, bridge compile or
private `verify.py` use was performed, and no production or runner file was
edited. `python3 tools/repo_guard.py tree` stays clean (see
`docs/fleet/status/w33-cine-portable-recipe.md` for the pasted output).
