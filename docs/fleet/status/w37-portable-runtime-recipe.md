# Status — w37-portable-runtime-recipe

Task: document the portable exact source/compiler/link-wrapper recipe for the
completed pre-entry runtime-prepare verification (terminal w33), without the
ignored `build/w33-runtime-prepare/verify.py`; regression test + historical
labeling. Done.

## Deliverables (complete)

- `docs/fleet/RUNTIME_PREPARE_RECIPE.md` — the recipe: exact 23-source
  closure, C11 flags, all 20 `-Wl,--wrap` symbols, worktree lanes (GCC plain
  + sanitizer variant), Clang note (identical args), HISTORICAL section
  freezing `verify-rmis7b8n` (terminal w33) and `verify-unw0q_yo` (root,
  pre-adoption) with their drift inventories, explicit exclusion of the
  active `w37-runtime-thread-adoption` upgrades, and the no-fresh-HEAD-claim
  section naming the uncommitted dependencies.
- `tests/astra_wave37/test_runtime_prepare_recipe.py` — 15 tests, static by
  default: doc lanes checked token-for-token against the literal recorded
  closure (authored constants, no copied helper), closure inputs exist, the
  14 real registrars are wrapped via the fixture's `WRAP_LANE` forwarding and
  defined in the real adapter sources (no stub), portability (no
  `verify.py`/`make`/`priv/`, outputs only under
  `build/w37-portable-runtime-recipe/`), snapshot labeling + exclusion
  phrases, no-fresh-HEAD section; read-only cross-check vs the recorded
  `gcc.command`/`clang.command`/`sanitize.command`/`inputs.json` when the
  ignored snapshots exist (skips cleanly otherwise). Opt-in
  `D2R_RUNTIME_RECIPE_LIVE=1` lane: exactly ONE bounded nice-10 gcc
  compile+run, labeled WORKTREE when the worktree matches the sealed inputs,
  HISTORICAL-SNAPSHOT (sealed `source/` re-verification) while the active
  adoption holds the worktree; failure matrix never repeated.

## Verified (2026-10-07)

```text
$ python3 tests/astra_wave37/test_runtime_prepare_recipe.py
Ran 15 tests in 0.007s
OK (skipped=1)

$ D2R_RUNTIME_RECIPE_LIVE=1 python3 tests/astra_wave37/test_runtime_prepare_recipe.py
Ran 15 tests in 2.495s
OK
HISTORICAL-SNAPSHOT live lane run dir:
  build/w37-portable-runtime-recipe/20261007T2239CEST-ibwb3u_c

$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Worktree exclusion proven, not assumed: Lane 1 against today's worktree
fails at link with `undefined reference to '__real_d2r_thread_group_begin'`
(+ end/pthread_join/mem_unmap) — recorded in
`build/w37-portable-runtime-recipe/worktree-probe-xGXRa3/link.log` and
quoted in the doc. WORKTREE state, not a recipe defect.

No Makefile/header/runtime edits, no aggregate/canonical build, no git
writes, no installs, one compiler per round (gcc only), unique output dirs
under `build/w37-portable-runtime-recipe/`.

## READY TO COMMIT

Files:

- `docs/fleet/RUNTIME_PREPARE_RECIPE.md`
- `tests/astra_wave37/test_runtime_prepare_recipe.py`

Verify commands (repo root):

```sh
python3 tests/astra_wave37/test_runtime_prepare_recipe.py
python3 tools/repo_guard.py tree
```

Optional evidence re-display:

```sh
D2R_RUNTIME_RECIPE_LIVE=1 python3 tests/astra_wave37/test_runtime_prepare_recipe.py
build/w33-runtime-prepare/verify-rmis7b8n/gcc   # HISTORICAL, retained binary
```
