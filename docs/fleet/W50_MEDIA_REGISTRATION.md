# Wave 50 media/data registration — sole Makefile owner

2026-10-08, lane `w50-media-register` (flash, implementation; sole Makefile
owner, succeeding terminal `w47-audio-registration` per FLEET_WAVE50).
Starting HEAD `e8efe4616f5ef7f64f4f063b7c79f688257ef1bf` on a shared worktree
with inherited uncommitted edits preserved untouched (notably the
w50-excel-header fifth-module extension of `tests/glm_wave47/
public_header_test.py`, and the w50-apple-audio edits under
`platform/apple/` — registered and run exactly as inherited). Production code
read-only; no boot, no aggregate, no private game input, no git writes, no
installs.

What was registered
-------------------

Five completed focused lanes became public Make targets. Each target runs
exactly one committed focused test through its **owner-published portable
runner**; no source closure is duplicated in the Makefile:

| target | focused test | runner (exact closure source) |
|---|---|---|
| `test-game-media-session` | `tests/astra_wave48/game_media_session_test.c` | `tests/astra_wave48/game_media_session_recipe.py` (W48_AUDIO_COMPOSE real-module closure) |
| `test-dt1-recipe` | `tests/astra_wave46/dt1_shared_test.c` | `tests/glm_wave47/dt1_recipe.py` (W46_DT1_SHARED closure) |
| `test-public-headers` | `tests/glm_wave47/public_header_test.py` | itself (five modules × four toolchains; inherited w50-excel-header state) |
| `test-tbl-portable` | `tests/glm_wave47/tbl_portable_test.py` + `tests/glm_wave45/tbl_real_test.py` | itself (W47_TBL_PORTABLE authored mode) |
| `test-excel-linkers` (+`-sanitize`) | `tests/astra_wave47/excel_linker_test.c` | `tests/glm_wave50/media_recipe.py` — this lane's own recipe for the one lane that had no committed runner, over the **exact W47_EXCEL_LINKERS two-source closure**: `excel_linker_test.c + runtime/src/excel_compile.c + runtime/include/d2r/excel_compile.h`, self-contained C11 stdlib (no SDL3/pkg-config/pthread/libm) |

Design contracts (checked by `tests/glm_wave50/media_registration_test.py`):

- Every committed test file is an explicit prerequisite of its target, so the
  registration census sees direct file references and a vanished fixture
  fails the lane loudly.
- `media_recipe.py` freezes all inputs (test + source + `runtime/include`
  headers, SHA256 `inputs.json`) into a unique
  `build/w50-media-register/run-<time_ns>/` tree and compiles from the frozen
  copy (`nice -n 10`, C11 `-O2 -g -Wall -Wextra -Werror`; sanitizer twin
  `-O1 -g` + ASan/UBSan `-fno-sanitize-recover=all
  -fno-omit-frame-pointer`, `ASAN_OPTIONS=detect_leaks=1`), 180 s compile /
  25 s run bounds, `LIVE_DRIFT=[]` reported per run. A missing compiler is
  `DEPENDENCY_MISSING` exit 2; a missing source is `MISSING_SOURCES` exit 2 —
  never a silent skip, never an install.
- Optional modes stay external and are **not** defaults: the Makefile never
  passes `--real` (TBL real frozen corpus; `--real` without it exits 3) or
  `--sample` (DT1 real assets) — both remain explicit opt-ins of the
  committed runners, satisfying "Real TBL mode explicit optional, not
  default".
- `test-game-media-session`, `test-dt1-recipe` and `test-public-headers` have
  no separate `-sanitize` twin because their recipes already run the clang
  ASan/UBSan variants (and four toolchains for public headers) inside one
  invocation.
- The Makefile change is purely additive (`git diff --numstat` → `57 0`): the
  inherited Wave-46 Excel block (37 content lines, byte-exact) and the whole
  Wave-47 audio block survive; every pre-existing Excel/audio/cine target
  still parses (`make -n` checks). No cine target scope was added. The new
  `test-*` targets are auto-discovered by `tools/check_all.sh` like any
  `test-*:` lane; this lane ran **no aggregate**.

Verification — each registered target run once, sequentially (one nice-10
compiler at a time), unique per-run outputs
------------------------------------------------------------------------

```sh
nice -n 10 make test-excel-linkers
nice -n 10 make test-excel-linkers-sanitize
nice -n 10 make test-dt1-recipe
nice -n 10 make test-tbl-portable
nice -n 10 make test-public-headers
nice -n 10 make test-game-media-session
```

All six rc=0. Key output (abridged; full logs in the cited run dirs):

```text
# test-excel-linkers        run build/w50-media-register/run-1791446278266741096
PASS: string dedupe/count advancement, first-ID lookup, ASCII/31-byte keys, code collision increments, empty/miss/slot isolation and explicit limits
PASS: 18 compiler registration/reference combinations, 90 complete records and absent-header widths
PASS: type 16 size includes NUL and registers truncated output; duplicate truncated keys still consume IDs
PASS: two original-oracle shared-slot tables, source-header registration order, persistent IDs, forward/empty/miss references, independent slots and no rollback
LIVE_DRIFT=[]
# test-excel-linkers-sanitize  run build/w50-media-register/run-1791446278786062467 — same 4 PASS lines, LIVE_DRIFT=[]
# test-dt1-recipe            run build/w47-dt1-recipe/run-20261008-095804-7a406f21
gcc (authored): PASS / clang (authored): PASS / clang-san (authored): PASS
real: NOT RUN by default (explicit --sample only); authored coverage real, real-asset coverage NOT claimed
DRIFT none — worktree inputs match the W46 frozen SHA256
w47-dt1-recipe: PASS (gcc, clang, clang-san)
# test-tbl-portable          run build/w47-tbl-portable/run-20261008-095807-431617
Ran 26 tests ... OK
authored suite : PASS — ran 26, failures 0, errors 0, skipped 0  (gcc + clang: 9/9 focused corpora, 153 harness commands each)
REAL COVERAGE  : NONE (portable mode: real suite not loaded; private corpus untouched)
EXIT 0 (green: authored-only)
# test-public-headers        run build/w47-header-check/run-1791446291-431721-q1m2gcxk
d2pal PASS dt1 PASS dsound_adapters PASS game_audio_binding PASS excel_compile PASS  (each: C11/gcc, C11/clang, C++17/g++, C++17/clang++, C++ link/g++ run, C++ link/clang++ run)
frozen source drift: none — overall: PASS   (fifth module = inherited w50-excel-header state, 30 checks)
# test-game-media-session    run build/w48-audio-compose/verify-mby38c99 (129 inputs frozen)
gcc / clang / asan-ubsan: identical 6 PASS lines ending
game media session: PASS (authored portable composition; no game/device activation)
LIVE_DRIFT=[]
```

Registration gate and census:

```sh
nice -n 10 python3 tests/glm_wave50/media_registration_test.py
```

```text
Ran 10 tests in ~2.4s
OK
```

The gate structurally verifies all six targets (phony/prerequisites/recipe
lines), the exact two-source excel closure (module imported read-only),
asset-free honesty, freeze/bounds, external-optional modes, byte-exact
survival of the Wave-46 + Wave-47 blocks, additive-only Makefile diff; it
re-runs `make test-excel-linkers`, `make test-excel-linkers-sanitize`,
`make test-dt1-recipe` (rc=0, LIVE_DRIFT=[]), a propagation probe
(`make test-excel-linkers CC=false` → `COMPILE_FAILED`) and the census.
Manifest: `build/w50-media-register/gate-1791446461959518186/manifest.json`
(16 input SHA256s; regenerable binaries pruned after runs).

```sh
python3 tools/check_test_registration.py \
  --candidate tests/astra_wave48/game_media_session_test.c \
  --candidate tests/astra_wave46/dt1_shared_test.c \
  --candidate tests/glm_wave47/public_header_test.py \
  --candidate tests/astra_wave47/excel_linker_test.c \
  --candidate tests/glm_wave47/tbl_portable_test.py
```

```text
REGISTERED     tests/astra_wave48/game_media_session_test.c  [targets: test-game-media-session]  ci=no
REGISTERED     tests/astra_wave46/dt1_shared_test.c  [targets: test-dt1-recipe]  ci=no
REGISTERED     tests/glm_wave47/public_header_test.py  [targets: test-public-headers]  ci=no
REGISTERED     tests/astra_wave47/excel_linker_test.c  [targets: test-excel-linkers,test-excel-linkers-sanitize]  ci=no
REGISTERED     tests/glm_wave47/tbl_portable_test.py  [targets: test-tbl-portable]  ci=no
RESULT 5 candidate(s), 0 gap(s)
```

Dependency honesty observed: all required tools present (gcc/clang/g++/
clang++ 16.1.1/22.1.8, pkg-config, SDL3 3.4.16, Python 3.14.7, aarch64
Linux), so no lane needed its missing-dependency path during these runs;
the paths are proven instead — `media_recipe.py --cc nosuchcc` →
`DEPENDENCY_MISSING` rc=2, and the W48/dt1/header/tbl runners fail loudly on
missing tools per their own published contracts (clang absence fails the
variant, never skips).

```sh
python3 tools/repo_guard.py tree
git diff --check -- Makefile tests/glm_wave50/media_recipe.py \
  tests/glm_wave50/media_registration_test.py
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
(no diff-check output; exit 0)
```

Scope limits
------------

This registration proves the five committed focused fixtures only, on this
machine's installed toolchain, in their default/opt-out modes. No hardware
audio, in-game activation, real-corpus TBL coverage, real DT1 samples,
boot, aggregate or whole-project claim is made. `test-tbl-portable` real
coverage stays the runner's explicit `--real` opt-in (exit 3 when the frozen
corpus is absent); DT1 real samples stay `--sample` opt-in. Frozen-input
drift: the gate manifest pins the exact registered input hashes above; the
w50-tbl-portable-review and w50-excel-header lanes may legitimately keep
moving shared runner files — each runner reports its own drift per run, so
re-run before quoting green.

Private evidence: `build/w50-media-register/` (ignored) holds every run dir
(`inputs.json`, `command.json`, compile/run logs, `drift.json`) plus the gate
manifests. The other runners wrote their own lane dirs
(`build/w48-audio-compose/verify-mby38c99/`,
`build/w47-dt1-recipe/run-20261008-095804-7a406f21/`,
`build/w47-header-check/run-1791446291-431721-q1m2gcxk/`,
`build/w47-tbl-portable/run-20261008-095807-431617/`). No Blizzard bytes
outside ignored `build/`.

FILES: Makefile (additive registration block), tests/glm_wave50/
media_recipe.py, tests/glm_wave50/media_registration_test.py, this report,
own status/outbox, ignored lane evidence.
STATUS: DONE for the five-lane registration and single focused runs; no
aggregate, boot or production edits (per brief).
NEXT: root/aggregate owner adopts the registered targets from the frozen
tree; if time is granted for extra cine scope, the wave-31/36/38 media lanes
are the next candidates — they are intentionally untouched this wave.
