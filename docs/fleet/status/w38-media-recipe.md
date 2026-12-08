# w38-media-recipe status

Updated: 2026-10-07T20:50Z — w38 flash worker (FLEET_WAVE38).

## Current task

Verify the newly registered cine frame-copy/session Make recipes work from a
source-only curated closure without priv/build helpers; record the portable
invocation, input file list and absence of FFmpeg/SDL/private dependency.

## Done this wave

- `tests/astra_wave38/test_frame_make_recipes.py`: authored 10-test
  regression. Stages the exact 8-file curated closure (both lanes' tests +
  sources + headers, deduplicated) into a unique per-run tree under
  `build/w38-media-recipe/recipes-*` with NO Makefile/priv/build/tools,
  pins every byte by sha256 (`manifest.json`, current-worktree claim, never
  HEAD), builds each lane there with the published portable GCC invocation
  (nice -n 10, C11 -Wall -Wextra -Werror, one compiler at a time), asserts
  the published PASS oracles (208/243 checks), and proves
  media-dependency absence three ways (no media `#include`, no
  pkg-config/`-l` token in argv or in the registered Makefile block code
  lines, `ldd` lists libc only). Registration fidelity: Makefile
  `CINE_FRAME_*_TEST_SRC` + header prerequisites == runner specs ==
  published closures; sanitizer twins present with published env. Opt-in
  `D2R_FRAME_MAKE_LIVE=1` lane runs the real Make targets with a unique
  BUILD_DIR. Pixels are exercised only by the authored C fixtures, once per
  lane — no duplicate pixel tests, no Makefile-text mirroring (the
  staged-build compile is the ground truth). Named STAGE_DRIFT /
  MISSING_DEPENDENCY skips for concurrent-owner edits; Makefile read-only.
- `docs/fleet/FRAME_MAKE_RECIPES.md`: recorded portable invocation, input
  file list with sha256 table, three-way FFmpeg/SDL/priv absence evidence,
  recipe regression usage, evidence, explicit non-claims.

## Verified (exact commands + key output)

```text
$ D2R_FRAME_MAKE_LIVE=1 PYTHONDONTWRITEBYTECODE=1 nice -n 10 \
    python3 tests/astra_wave38/test_frame_make_recipes.py
Ran 10 tests in 1.509s
OK
```

(all ten green with the live lane enabled, no skips; run dir
`build/w38-media-recipe/recipes-20261007T204551Z-c8e675`)

- Staged source-only builds (cwd = staged tree, no repo access):
  `cine frame copy: PASS (208 checks; exact pixels, guards, rejected-write
  preservation)` and `cine frame session: PASS (243 checks; authored
  source, sequencing, timing, copy)`.
- Live registered targets, `BUILD_DIR=<run>/make`:
  `test-cine-frame-copy` → PASS 208; `test-cine-frame-session` → PASS 243.
- `ldd` on both binaries: only `linux-vdso.so.1`, `libc.so.6`,
  `ld-linux-aarch64.so.1` — no libav/libsw/SDL.
- `nice -n 10 python3 tools/repo_guard.py tree` → `repo_guard: clean — no
  Blizzard binaries/assets tracked (0 violations)`.
- Earlier default-suite runs (opt-in lane off): `OK (skipped=1)` — the
  skip is only the opt-in gate.

## Explicit non-claims

No global aggregate, no whole-HEAD clean-source claim (current dirty
worktree bytes, hashed), no sanitizer/Clang lane re-run (one compiler
sufficient per brief), no decoder/playback/registration/real-media/boot/
gameplay acceptance, no inference of game completion from fixture passes.
Makefile (w38-runtime-build), runner and fixture sources untouched.

## READY TO COMMIT

Files (complete and green):
- `tests/astra_wave38/test_frame_make_recipes.py`
- `docs/fleet/FRAME_MAKE_RECIPES.md`
- `docs/fleet/status/w38-media-recipe.md`
- `docs/fleet/outbox/w38-media-recipe.md`

Orchestrator verify commands:

```sh
D2R_FRAME_MAKE_LIVE=1 PYTHONDONTWRITEBYTECODE=1 nice -n 10 \
  python3 tests/astra_wave38/test_frame_make_recipes.py
nice -n 10 python3 tools/repo_guard.py tree
```

## Next

- If the copy/session fixture owners (w28/w29 lineage) extend their suites,
  update the two pinned PASS oracles in the test + this doc's table.
- A sanitizer twin of the staged-closure check is cheap to add if a later
  wave wants ASan/UBSan coverage of the portable path.
