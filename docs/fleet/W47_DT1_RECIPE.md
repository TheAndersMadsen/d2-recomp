# W47 DT1 portable focused recipe (w47-dt1-recipe)

Portable replacement for the verify command of the completed
[W46_DT1_SHARED](W46_DT1_SHARED.md) lane: it runs
`tests/astra_wave46/dt1_shared_test.c` directly from the current worktree with
real compilers, without the pruned private verifier
(`build/w46-dt1_shared/.../verify.py`) and without any game assets by default.
Owner: `tests/glm_wave47/dt1_recipe.py` only. No Makefile, runner, test or
production files were edited; no full sweep was run.

## Portable command

```sh
python3 tests/glm_wave47/dt1_recipe.py
```

Default behaviour (asset-free, build-dir-free, honest):

- compiles and runs the real test binary three times, sequentially, one
  `nice -n 10` compiler at a time: `gcc`, `clang`, and clang with ASan+UBSan
  (`-fsanitize=address,undefined -fno-sanitize-recover=all`,
  `detect_leaks=1`, `halt_on_error=1`), C11 `-O1 -g -Wall -Wextra -Werror`,
  linking only `runtime/src/dt1.c` + `runtime/include/d2r/dt1.h` + the test;
- each variant gets its own subdirectory of a unique run dir
  `build/w47-dt1-recipe/run-<ts>-<id>/` (`build.log`, `run.log`, own binary);
  no two variants share an output file;
- runs the authored in-file fixture only (no arguments) and asserts the
  test's own `authored: ... PASS` line and the honest
  `real: NOT RUN (supply private asset paths)` line — real-asset coverage is
  **never** claimed without samples;
- variant stdouts must be byte-identical; on drift it fails with per-variant
  `.drift.txt` dumps;
- expanded commands/rc/stdout/stderr go to `commands.json` (incremental),
  input SHA256s and the run summary to `manifest.json`; binaries are removed
  at the end unless `D2R_KEEP_SCRATCH=1`.

## Explicit dependencies

- `python3` (stdlib only), `gcc` and `clang` on PATH. Nothing is installed.
- No `priv/`, no `build/glm2-asset-sweep`, no pruned W46 evidence, no game
  bytes, no make. If clang is missing, the recipe fails at that variant with
  the compiler's error — it does not silently skip it.

## Opt-in real samples (explicit, never auto-discovered)

```sh
python3 tests/glm_wave47/dt1_recipe.py --sample <real DT1 file>.dt1 \
    --sample <more.dt1>
```

Passes the paths to the test binary exactly like the W46 verify command did.
A missing path is a hard error (`FAIL --sample does not exist`), never a
silent skip. With samples, all variant stdouts (tile counts and per-file
`canvas_fnv`) must still be byte-identical across compilers and sanitizers.
W46 cross-check: with the frozen private corpus the recipe reproduces
gargtrap `canvas_fnv=3ad14a52` and the v7.6 blank control `765ba5c5`,
matching W46_DT1_SHARED's published hashes.

## Opt-in W46 baseline drift check

```sh
python3 tests/glm_wave47/dt1_recipe.py \
    --baseline build/w46-dt1_shared/<run>/baseline
```

Adds a fourth variant compiling the current test with `-DDT1_SHARED_BASELINE`
against the frozen pre-metadata tree's `runtime/src/dt1.c` +
`runtime/include/d2r/dt1.h` (the same layout W46's verifier used) and
requires identical stdout (`canvas/count drift=0`). Omitted by default; the
recipe never claims a baseline run that did not happen. The `-DDT1_SHARED_
BASELINE` comparison stays opt-in precisely because the baseline copies live
in a prunable `build/` directory.

## Drift label

The recipe embeds the W46 frozen SHA256 of `runtime/src/dt1.c`,
`runtime/include/d2r/dt1.h`, `tests/astra_wave46/dt1_shared_test.c`
(W46_DT1_SHARED.md) and prints a `DRIFT` line per differing file every run.
Drift is informational: concurrent wave-47 owners legitimately move these
files; the recipe certifies its own run's hashes recorded in `manifest.json`,
never HEAD. At authoring time: DRIFT none.

## Recipe regression (2026-10-08, this worktree)

```
$ python3 tests/glm_wave47/dt1_recipe.py
gcc (authored): PASS
clang (authored): PASS
clang-san (authored): PASS
real: NOT RUN by default (explicit --sample only); authored coverage real, real-asset coverage NOT claimed
DRIFT none — worktree inputs match the W46 frozen SHA256
w47-dt1-recipe: PASS (gcc, clang, clang-san)
EVIDENCE build/w47-dt1-recipe/run-20261008-092920-e82e6afc

$ python3 tests/glm_wave47/dt1_recipe.py --sample .../gargtrap.dt1 \
    --sample .../blank.dt1 --baseline .../20261008-085524-d16457ff/baseline
gcc (authored+2 sample(s)): PASS
clang (authored+2 sample(s)): PASS
clang-san (authored+2 sample(s)): PASS
samples: 2 file(s), outputs byte-identical across gcc/clang/clang-san
baseline vs W46 frozen pre-metadata dt1: PASS; canvas/count drift=0
DRIFT none — worktree inputs match the W46 frozen SHA256
w47-dt1-recipe: PASS (gcc, clang, clang-san, baseline-gcc)
EVIDENCE build/w47-dt1-recipe/run-20261008-092936-3ac8727a

$ python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## Scope and non-goals

- Focused on `dt1_shared_test.c` only: the runtime `dt1_test.c` and the six
  frozen-file corpus assertions of the W46 verifier stay in the W46 lane /
  existing runtime checks; this recipe adds no second copy of any C test.
- No claim about the 76 empty v4.1 tiles, pixel correctness, or
  "populated = correct"; W46's partial status is inherited unchanged.
- Aggregate fleet gates remain with w45-build_audit; this recipe replaces
  only the W46 lane's own verify command with a portable one.

## Proposed Make target (proposal only — Makefile is owned by
w47-audio-registration)

```make
.PHONY: test-dt1-recipe
test-dt1-recipe:
	$(PYTHON) tests/glm_wave47/dt1_recipe.py
```

Optional sanitizer twin is unnecessary: the recipe itself already runs the
clang ASan+UBSan variant every invocation.
