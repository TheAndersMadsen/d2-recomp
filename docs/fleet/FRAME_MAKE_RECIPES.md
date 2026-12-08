# Frame Make recipes — source-only verification (copy, session)

Owner: `w38-media-recipe` (FLEET_WAVE38). This is the recorded verification
that the two newly registered cine-frame Make lanes —
`test-cine-frame-copy{,-sanitize}` and `test-cine-frame-session{,-sanitize}`
(Makefile owned by `w38-runtime-build`, used read-only here) — work from a
**source-only curated closure**: real sources, the authored C fixtures, no
`priv/`, no ignored `build/` helper, no shared runner, no Makefile in the
staged tree. Scope is exactly these two lanes; nothing here is a global
aggregate or a whole-HEAD clean-source claim.

## Registered link sets (frozen, three independent sources agree)

| lane | test | sources | headers |
|---|---|---|---|
| copy | `tests/astra_wave28/cine_frame_copy_test.c` | `platform/host/cine_frame_copy.c`, `runtime/src/address_space.c` | `platform/host/cine_frame_copy.h` (+ `runtime/include/d2r/address_space.h`) |
| session | `tests/astra_wave29/cine_frame_session_test.c` | `platform/host/cine_frame_session.c`, `platform/host/cine_frame_copy.c`, `runtime/src/address_space.c` | `platform/host/cine_frame_session.h`, `platform/host/cine_frame_copy.h` (+ `runtime/include/d2r/address_space.h`) |

The authored regression `tests/astra_wave38/test_frame_make_recipes.py`
checks that all three registrations agree — the Makefile
`CINE_FRAME_*_TEST_SRC` variables and object-rule header prerequisites, the
`tools/run_fleet_fixture.py` specs (`pkg_config: None`, `link: []`), and the
published closures in CINE_FRAME_COPY.md / CINE_FRAME_SESSION.md /
CINE_PORTABLE_RECIPE.md lanes 1/2 — and then *proves the closure complete*
by building each lane inside a staged tree that contains nothing else.

## Portable invocation (no make, no priv/, no build helper)

From the repository root, one nice-10 compiler at a time, unique output
directory per run, assertions enabled:

```sh
out=$(mktemp -d build/w38-media-recipe/copy-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host \
  tests/astra_wave28/cine_frame_copy_test.c platform/host/cine_frame_copy.c \
  runtime/src/address_space.c -o "$out/copy"
"$out/copy"
# cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)

out=$(mktemp -d build/w38-media-recipe/session-XXXXXX)
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -Iruntime/include -Iplatform/host \
  tests/astra_wave29/cine_frame_session_test.c \
  platform/host/cine_frame_session.c platform/host/cine_frame_copy.c \
  runtime/src/address_space.c -o "$out/session"
"$out/session"
# cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
```

These are the published commands from CINE_FRAME_COPY.md /
CINE_FRAME_SESSION.md with only the output directory changed; the Makefile
recipes compile the identical link sets with `-O1 -Werror` and the repo
`CFLAGS` (`-std=c11 -O0 -g -Wall -Wextra -Werror`).

## Input file list (staged bytes, sha256, run 20261007T204551Z-c8e675)

Pinned by `build/w38-media-recipe/recipes-20261007T204551Z-c8e675/tree/
manifest.json` (schema `frame-make-recipes-manifest/1`). Explicit
current-worktree claim — **not** a HEAD clean-checkout claim; the shared
worktree is dirty across many owners.

| path | role | bytes | sha256 (first 12) |
|---|---|---|---|
| `tests/astra_wave28/cine_frame_copy_test.c` | test | 8413 | `2110838b3de4` |
| `platform/host/cine_frame_copy.c` | source | 3083 | `c2cb96484d33` |
| `runtime/src/address_space.c` | source | 34139 | `839d0efd7b72` |
| `platform/host/cine_frame_copy.h` | header | 2238 | `ecd024eec4ee` |
| `runtime/include/d2r/address_space.h` | header | 11694 | `183102d8d86c` |
| `tests/astra_wave29/cine_frame_session_test.c` | test | 8755 | `886e8ec7b4c6` |
| `platform/host/cine_frame_session.c` | source | 4186 | `15c79844c396` |
| `platform/host/cine_frame_session.h` | header | 3114 | `1b072d7c86c0` |

Total ≈ 76 KB. The staged tree contains only these files plus the manifest —
no `Makefile`, no `tools/`, no `build/`, no `priv/` — so a passing compile is
itself the proof that the closure is complete.

## Absence of FFmpeg / SDL / private dependency

Three independent proofs, all recorded per run in
`build/w38-media-recipe/recipes-*/record-{copy,session}.json`:

1. **Sources**: no `#include` of any `libav*`/`libsw*`/`SDL*` header and no
   include of the FFmpeg-bound modules (`cine.h`, `cine_ffmpeg*`,
   `cine_binding*`) anywhere in the eight closure files.
2. **Invocation**: the compile argv carries no `pkg-config`, no `-l` linker
   flag, no media token; the registered Makefile block for the four
   `test-cine-frame-*` targets likewise contains none (comment lines
   excluded — they *state* the absence).
3. **Linked binary**: `ldd` on both produced binaries lists only
   `linux-vdso`, `libc.so.6` and the aarch64 loader — no `libav*`, `libsw*`,
   `libSDL*`.

Privacy: the staged tree has no `priv/` directory and the lanes need none;
all pixels are authored fixture data. No Blizzard bytes, movie assets or
original decoder output are used.

## Recipe regression

```sh
python3 tests/astra_wave38/test_frame_make_recipes.py
```

Static-and-build suite, Python stdlib only, GCC only, one nice-10 compiler
at a time, unique per-run directory under `build/w38-media-recipe/`.
Concurrent edits of a closure file by another owner surface as a named
`STAGE_DRIFT` skip; missing closure files as `MISSING_DEPENDENCY` — never
silent passes. The pixels themselves are exercised only by the authored C
fixtures, once per lane; no pixel behaviour is re-derived in Python.
Opt-in registered-target lane (compiles through the real Makefile with a
unique `BUILD_DIR`; off by default because the Makefile is actively owned by
`w38-runtime-build`):

```sh
D2R_FRAME_MAKE_LIVE=1 python3 tests/astra_wave38/test_frame_make_recipes.py
```

## Evidence (2026-10-07, this worktree, GCC 16.1.1, aarch64 Linux)

```text
$ D2R_FRAME_MAKE_LIVE=1 PYTHONDONTWRITEBYTECODE=1 nice -n 10 \
    python3 tests/astra_wave38/test_frame_make_recipes.py
Ran 10 tests in 1.509s
OK
```

All ten pass with the live lane enabled (no skips): 3 staged-closure tests,
2 portable build+run lanes, 4 registration-fidelity tests, 1 live
Make-target lane. Key observed outputs:

```text
copy lane (staged tree, sources only):
  cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write preservation)
session lane (staged tree, sources only):
  cine frame session: PASS (243 checks; authored source, sequencing, timing, copy)
live make (unique BUILD_DIR=…/recipes-20261007T204551Z-c8e675/make):
  test-cine-frame-copy    → cine frame copy: PASS (208 checks; …)
  test-cine-frame-session → cine frame session: PASS (243 checks; …)
ldd (both binaries): linux-vdso.so.1, libc.so.6 => /usr/lib/libc.so.6, ld-linux-aarch64.so.1
$ nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Explicit non-claims

These two lanes prove their own authored boundaries only (copy helper pixel
placement/guards; session sequencing/timing/copy composition). No decoder,
playback, guest-import registration, real-media, surface-owner integration,
boot, gameplay, Apple-device, sanitizer-lane, aggregate or whole-game
acceptance follows. No whole-HEAD clean-source claim is made: the
verification binds to the eight staged files' recorded hashes only. The
Makefile, runner and fixture sources are other owners' files and were not
edited. Clang and sanitizer lanes remain published in CINE_FRAME_COPY.md /
CINE_FRAME_SESSION.md and are not re-run here (one compiler sufficient per
brief).
