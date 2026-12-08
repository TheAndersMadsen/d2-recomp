# Portable surface-owner recipe — standalone cine_surface_owner (no private runner)

Owner: `w39-surface-portable`. This is the single documented standalone
reproduction of the **completed w38 surface-owner verification**
([CINE_SURFACE_OWNER.md](CINE_SURFACE_OWNER.md), authored test
`tests/astra_wave38/cine_surface_owner_test.c`) that needs **no ignored
`build/w38-surface-lease/verify.py` private runner**: it publishes the exact
source closure, compiler flags and the single GNU ld `--wrap` symbol as plain
shell commands over the tracked worktree inputs. Nothing is installed, no
runner/checker/Makefile/header/runtime file is edited, and no helper is copied
into a tracked deliverable.

Rules observed by every command: run from the repository root, one nice-10
compiler at a time (sequential — never parallel), fresh unique output directory
per run under `build/w39-surface-portable/`, C11 `-Wall -Wextra -Werror`,
snapshot the closure into the run directory first so every run freezes exactly
the bytes it compiled, and bound each execution with `timeout 30s` (the same
bound the frozen verifier used). No Blizzard bytes are used; every fixture is
authored data inside the test itself.

## Scope and exclusions

- **No duplicate semantics testing.** Allocation/bounds/context/generation/RW/
  release/thread/retry and the concurrent callback-pin teardown ordering are
  proven by the authored w38 C suite linked below. This recipe reproduces its
  portable build/run only; nothing here adds or replaces a lifetime-semantics
  test.
- **The active w39 provider bridge is outside this closure on purpose.**
  `platform/host/cine_surface_provider_bridge.[ch]`
  (`w39-surface-compose`) must not appear in any command below, and no lane
  compiles or includes it. Composition with the w37 playback provider stays
  with its owner.
- No Makefile, header, production or runner edits; no aggregate/canonical
  build; no boot or gameplay run; no install; no git writes. Nothing tracked
  is written except this doc and
  `tests/astra_wave39/test_surface_owner_recipe.py` (plus this wave's
  status/outbox files).
- **Standalone-only claim preserved.** This lane needs no FFmpeg, no SDL, no
  `pkg-config` module and no private media sample: the suite's copy fixtures
  are authored pixels in the test source. A green run proves the standalone
  owner only — no Glide integration, no provider composition, no playback
  activation.
- The lane is intentionally **not** in the
  `tools/run_fleet_fixture.py` fixture allowlist (runner owned by others; the
  frozen accepted evidence is the w38 run, not a new runner lane).

## Input closure

Compiled inputs, in this exact order — the order the accepted w38 frozen run
(`build/w38-surface-lease/verify-ca36jio_/manifest.json` and
`commands.json`) recorded:

- authored test: `tests/astra_wave38/cine_surface_owner_test.c`
- module: `platform/host/cine_surface_owner.c`
- helper: `platform/host/cine_frame_copy.c`
- core: `runtime/src/address_space.c`

Snapshot-copied headers: `platform/host/cine_surface_owner.h`,
`platform/host/cine_frame_copy.h`. Include side: the whole `runtime/include`
tree plus `platform/host`, via the two `-I` flags (the frozen run recorded the
same runtime/include header closure in its manifest).

Link: `-pthread` and the single unmap wrapper
`-Wl,--wrap=d2r_mem_unmap`. The authored test's `__wrap_d2r_mem_unmap`
forwards to `__real_d2r_mem_unmap` (defined in `runtime/src/address_space.c`)
for every call except one injected failure — the cleanup-retry case is
exercised through the **real** unmap boundary, no stub replaces it.

## Lane 1 — owner suite, frozen worktree snapshot (GCC)

```sh
out=$(mktemp -d build/w39-surface-portable/owner-gcc-XXXXXX)
mkdir -p "$out/src/runtime" "$out/src/platform/host" "$out/src/tests/astra_wave38"
cp -R runtime/include "$out/src/runtime/"
cp runtime/src/address_space.c "$out/src/runtime/"
cp platform/host/cine_surface_owner.c platform/host/cine_surface_owner.h \
   platform/host/cine_frame_copy.c platform/host/cine_frame_copy.h "$out/src/platform/host/"
cp tests/astra_wave38/cine_surface_owner_test.c "$out/src/tests/astra_wave38/"
sha256sum runtime/src/address_space.c platform/host/cine_surface_owner.c \
  platform/host/cine_surface_owner.h platform/host/cine_frame_copy.c \
  platform/host/cine_frame_copy.h tests/astra_wave38/cine_surface_owner_test.c \
  > "$out/inputs.sha256"
src="$out/src"
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -O1 -g \
  -I"$src/runtime/include" -I"$src/platform/host" \
  "$src/tests/astra_wave38/cine_surface_owner_test.c" \
  "$src/platform/host/cine_surface_owner.c" "$src/platform/host/cine_frame_copy.c" \
  "$src/runtime/address_space.c" -pthread -Wl,--wrap=d2r_mem_unmap \
  -o "$out/test-gcc"
timeout 30s nice -n 10 "$out/test-gcc"
```

Expected exit 0 and exactly these three lines (the authored suite's final
output):

```text
surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
```

## Lane 2 — Clang, identical arguments

Same closure and flags, compiler name swapped only. Run it **after** Lane 1
finished — one compiler at a time, in its own unique output directory:

```sh
out=$(mktemp -d build/w39-surface-portable/owner-clang-XXXXXX)
mkdir -p "$out/src/runtime" "$out/src/platform/host" "$out/src/tests/astra_wave38"
cp -R runtime/include "$out/src/runtime/"
cp runtime/src/address_space.c "$out/src/runtime/"
cp platform/host/cine_surface_owner.c platform/host/cine_surface_owner.h \
   platform/host/cine_frame_copy.c platform/host/cine_frame_copy.h "$out/src/platform/host/"
cp tests/astra_wave38/cine_surface_owner_test.c "$out/src/tests/astra_wave38/"
sha256sum runtime/src/address_space.c platform/host/cine_surface_owner.c \
  platform/host/cine_surface_owner.h platform/host/cine_frame_copy.c \
  platform/host/cine_frame_copy.h tests/astra_wave38/cine_surface_owner_test.c \
  > "$out/inputs.sha256"
src="$out/src"
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g \
  -I"$src/runtime/include" -I"$src/platform/host" \
  "$src/tests/astra_wave38/cine_surface_owner_test.c" \
  "$src/platform/host/cine_surface_owner.c" "$src/platform/host/cine_frame_copy.c" \
  "$src/runtime/address_space.c" -pthread -Wl,--wrap=d2r_mem_unmap \
  -o "$out/test-clang"
timeout 30s nice -n 10 "$out/test-clang"
```

## Lane 3 — sanitizer variant (Clang), matching the frozen san lane

The accepted w38 run's third lane compiled the same snapshot with Clang
ASan/UBSan and ran it with leak detection. Flag placement follows the recorded
command exactly (sanitizer flags after the `-I` pair, before the sources):

```sh
out=$(mktemp -d build/w39-surface-portable/owner-san-XXXXXX)
mkdir -p "$out/src/runtime" "$out/src/platform/host" "$out/src/tests/astra_wave38"
cp -R runtime/include "$out/src/runtime/"
cp runtime/src/address_space.c "$out/src/runtime/"
cp platform/host/cine_surface_owner.c platform/host/cine_surface_owner.h \
   platform/host/cine_frame_copy.c platform/host/cine_frame_copy.h "$out/src/platform/host/"
cp tests/astra_wave38/cine_surface_owner_test.c "$out/src/tests/astra_wave38/"
sha256sum runtime/src/address_space.c platform/host/cine_surface_owner.c \
  platform/host/cine_surface_owner.h platform/host/cine_frame_copy.c \
  platform/host/cine_frame_copy.h tests/astra_wave38/cine_surface_owner_test.c \
  > "$out/inputs.sha256"
src="$out/src"
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -O1 -g \
  -I"$src/runtime/include" -I"$src/platform/host" \
  -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  "$src/tests/astra_wave38/cine_surface_owner_test.c" \
  "$src/platform/host/cine_surface_owner.c" "$src/platform/host/cine_frame_copy.c" \
  "$src/runtime/address_space.c" -pthread -Wl,--wrap=d2r_mem_unmap \
  -o "$out/test-san"
ASAN_OPTIONS=detect_leaks=1 timeout 30s nice -n 10 "$out/test-san"
```

## Frozen accepted evidence (do not rebuild)

The completed w38 verification is sealed in the ignored frozen run
`build/w38-surface-lease/verify-ca36jio_`: `manifest.json` records the SHA-256
of every input (the closure above plus the `runtime/include` header tree),
`src/` holds the frozen snapshot, `commands.json` the exact compiler argv,
`gcc.log`/`clang.log`/`san.log` the passing output, and `drift.json` is `[]`.
It was produced by the retained private runner; this recipe exists so nobody
needs that runner. Re-running its retained binaries only re-displays recorded
evidence and proves the sealed snapshot, never the current worktree.

A live run of the lanes above is a point-in-time observation of whatever it
snapshotted: if the closure files have drifted from the sealed manifest since
2026-10-07, the run proves the drifted bytes and must be labeled as such
(the regression test records `worktree-drift.json` in its run dir when this
happens). Every drifted file stays excluded from fresh-HEAD claims until its
owner's commit and a new sealed run.

## Recipe regression

```sh
python3 tests/astra_wave39/test_surface_owner_recipe.py
```

Static, deterministic, no compiler required: re-parses this doc, checks all
three lanes token-for-token against the literal closure recorded by the
accepted w38 run (embedded authored constants, not copied helper code),
verifies every closure input exists (a missing source is a hard, named
failure), that the unmap wrapper forwards to the real `d2r_mem_unmap` instead
of stubbing it, that commands stay portable (no `verify.py`, no provider
bridge, no `make`, no `priv/`, no FFmpeg/SDL/pkg-config token, outputs only
under `build/w39-surface-portable/`), and — when the ignored frozen run
exists — cross-checks this doc read-only against the recorded
`manifest.json`/`commands.json`. Opt-in bounded live lane
(`D2R_SURFACE_OWNER_RECIPE_LIVE=1`): snapshots the closure into a unique
run dir with a sha256 manifest, then compiles and runs GCC and Clang plain
lanes sequentially, one nice-10 compiler at a time; the sanitizer matrix is
never repeated (the frozen san evidence above is retained).

```sh
D2R_SURFACE_OWNER_RECIPE_LIVE=1 \
  python3 tests/astra_wave39/test_surface_owner_recipe.py
```

## Evidence (2026-10-07, this worktree)

Recorded in `docs/fleet/status/w39-surface-portable.md` after running:
the static regression, the opt-in live lane, all three published lanes above
in fresh `mktemp` dirs, and `python3 tools/repo_guard.py tree`. The retained
w38 frozen run `verify-ca36jio_` (GCC 16.1.1, Clang 22.1.8) already shows the
three PASS lines on all three lanes with empty drift; portable runs after it
prove the published commands against the tracked worktree inputs as of their
run time only.
