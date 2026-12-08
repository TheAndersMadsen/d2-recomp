# w39-surface-portable

Task: tracked portable source-only runner/recipe for the completed w38
`cine_surface_owner` authored verification, without the ignored
`build/w38-surface-lease/verify.py` private runner. Done.

## Deliverables (complete)

- `docs/fleet/SURFACE_OWNER_RECIPE.md` — the recipe: exact w38 closure
  (`tests/astra_wave38/cine_surface_owner_test.c`,
  `platform/host/cine_surface_owner.[ch]`,
  `platform/host/cine_frame_copy.[ch]`, `runtime/src/address_space.c`,
  `runtime/include` + `platform/host` includes), C11
  `-Wall -Wextra -Werror -O1 -g`, `-pthread -Wl,--wrap=d2r_mem_unmap`,
  three lanes (GCC, Clang identical-args, Clang ASan/UBSan with
  `ASAN_OPTIONS=detect_leaks=1` matching the frozen san command's flag
  placement). Each lane snapshots the closure into a unique
  `build/w39-surface-portable/` mktemp dir with an `inputs.sha256` manifest
  before compiling, one nice-10 compiler at a time, `timeout 30s` runs.
  Publishes: no duplicate lifetime-semantics testing, active w39 provider
  bridge excluded on purpose, no Makefile/implementation edits, no
  FFmpeg/SDL/pkg-config/private media (standalone-only claim), frozen
  `verify-ca36jio_` evidence sealed and not rebuilt, live runs are
  point-in-time observations.
- `tests/astra_wave39/test_surface_owner_recipe.py` — 15 tests, static by
  default: doc lanes checked token-for-token against the literal accepted
  w38 closure (authored constants; the frozen snapshot's
  `src/runtime/src/` vs the published command's `src/runtime/` spelling of
  `address_space.c` canonicalizes to the tracked path), closure inputs must
  exist (missing source = hard, named failure), unmap wrapper must forward
  `__real_d2r_mem_unmap` (no stub; real unmap stays in `address_space.c`),
  portability (no `verify.py`/provider bridge/make/`priv/`/FFmpeg/SDL/
  pkg-config; outputs only under `build/w39-surface-portable/`), scope
  phrases, no duplicate owner fixture in this wave; read-only cross-check of
  doc vs sealed `manifest.json`/`commands.json`/`drift.json`/logs when the
  ignored run exists (skips cleanly otherwise). Opt-in
  `D2R_SURFACE_OWNER_RECIPE_LIVE=1` lane: unique run dir, sha256
  `inputs.json`, snapshot freeze, then sequential nice-10 gcc and clang
  compile+run with the published 30s bound; sanitizer matrix never repeated.
  Drift vs the sealed manifest is recorded (`worktree-drift.json`) and the
  run labeled WORKTREE vs WORKTREE-DRIFTED.

## Verified (2026-10-07, this worktree)

```text
$ python3 tests/astra_wave39/test_surface_owner_recipe.py
Ran 15 tests in 0.004s
OK (skipped=1)        # the one skip is the opt-in live compile lane

$ D2R_SURFACE_OWNER_RECIPE_LIVE=1 python3 tests/astra_wave39/test_surface_owner_recipe.py
Ran 15 tests in 0.823s
OK
WORKTREE-DRIFTED live lane run dir: build/w39-surface-portable/20261007T2256CEST-jzmj6tum (gcc then clang)
```

All three published doc lanes executed verbatim (extracted from the doc
fences, sequential, one compiler at a time); each exited 0 with:

```text
surface owner: PASS allocation / bounds / context / generation / RW / release / thread / retry / actual frame copy
surface owner: PASS concurrent release / protect / close / arena teardown wait for callback pin
surface owner: standalone opt-in proof only; no Glide integration or playback activation
```

Run dirs `build/w39-surface-portable/owner-gcc-mufwDw`, `owner-clang-kt3PN4`,
`owner-san-HDGYso`; `inputs.sha256` in each matches the sealed
`verify-ca36jio_/manifest.json` hashes for all six closure files.

WORKTREE-DRIFTED honesty: the live lane drifted from the seal in exactly
`runtime/include/d2r/cpu.h` and `runtime/include/d2r/dispatch.h`
(`build/w39-surface-portable/20261007T2256CEST-jzmj6tum/worktree-drift.json`,
actively owned by w38-exit-propagation). The six closure files themselves are
byte-identical to the seal. Per the recipe, drifted headers stay excluded
from fresh-HEAD claims; green applies to the tested frozen closure, not HEAD.

```text
$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Missing-source failure demonstrated without touching tracked files
(module REPO pointed at a nonexistent tree):

```text
meaningful failure as designed:
  missing input: tests/astra_wave38/cine_surface_owner_test.c (worktree state; the published surface owner recipe cannot be verified without it)
```

## READY TO COMMIT (root only)

- docs/fleet/SURFACE_OWNER_RECIPE.md
- tests/astra_wave39/test_surface_owner_recipe.py
- docs/fleet/status/w39-surface-portable.md
- docs/fleet/outbox/w39-surface-portable.md

VERIFY (re-run):

```sh
python3 tests/astra_wave39/test_surface_owner_recipe.py
D2R_SURFACE_OWNER_RECIPE_LIVE=1 python3 tests/astra_wave39/test_surface_owner_recipe.py
python3 tools/repo_guard.py tree
```

No Makefile, implementation, runner or other-owner edits; no git writes,
installs, nested agents, schedules, aggregate build, boot or game runs; no
private media, FFmpeg or SDL; frozen w38 seals untouched.

PROPOSALS: none required outside my ownership. Optional: the registration
census owner (`w39-caller-ci`) may add
`tests/astra_wave39/test_surface_owner_recipe.py` to the curated
`KNOWN_MANUAL_TESTS` table in `tools/check_test_registration.py` with
command `python3 tests/astra_wave39/test_surface_owner_recipe.py` (the
w33/w37 recipe regressions are likewise unlisted; the default census
candidate set is unchanged by this file).

NEXT: if the active w39 provider bridge lands, a successor recipe wave could
add an opt-in composition lane — only after its owner freezes accepted
evidence; this recipe must stay bridge-free until then.
