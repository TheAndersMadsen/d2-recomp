# Wave 47 audio test registration

2026-10-08, lane `w47-audio-registration` (sole Makefile owner, succeeding
terminal `w46-excel_register` per FLEET_WAVE47). Starting HEAD
`de8b89917c4edb2aad727c2b52b19caefdbf2ea6`. Production code read-only; no
boot, no aggregate, no private game input, no git writes.

What was registered
-------------------

The two authored audio regression tests committed in de8b899 are now
registered Make lanes. Each target runs exactly one focused test, with the
accepted W46_AUDIO_REVIEW portable provenance:

- `make test-audio-cleanup-retry` —
  `tests/astra_wave45/audio_cleanup_retry_test.c` (repair fault matrix:
  15 PASS checks across rollback integration, media FAILED, media recovery,
  resource PENDING, the 3-allocation-kind × early-release × output-failure
  matrix, creation rollback and direct legacy shutdown). Link wraps are the
  test's own published fault contract
  `-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap,--wrap=malloc`.
- `make test-audio-runtime-integration` —
  `tests/astra_wave45/runtime_integration_test.c` (the W46-inverted
  integration closure: 6 PASS checks, worker rollback/barrier/staged-owner
  plus the extra media PENDING stage). Wraps:
  `-Wl,--wrap=pthread_create,--wrap=d2r_mem_unmap`.
- `…-sanitize` twins for both, carrying the repo ASan/UBSan convention
  (`-fno-omit-frame-pointer -fsanitize=address,undefined
  -fno-sanitize-recover=all`, `ASAN_OPTIONS=detect_leaks=1`).

Recipe design (`tests/glm_wave47/audio_recipe.py`):

- The link closure is **not duplicated**: it is the portable `SOURCES` list
  AST-read (parsed, never executed) from
  `tests/astra_wave41/test_runtime_session_recipe.py` — exactly the
  provenance chain the accepted W46_AUDIO_REVIEW reruns used. That closure
  links the **real** runtime/session/worker/binding/adapter modules
  (35 sources + test: `dsound_adapters.c`, `mixer.c`, `winshim.c`,
  `dispatch.c`, `cpu.c`, `pe_image.c`, `address_space.c`,
  `game_audio_binding.c`, `game_runtime.c`, `game_runtime_session.c`,
  `game_session.c`, SDL/Apple backends, the kernel32/user32/gdi32 adapter
  set). No mock replaces any tested component; the only fault injection is
  the two `-Wl,--wrap` contracts published inside the committed tests
  themselves.
- SDL3 via pkg-config is the single external dependency and is probed
  honestly: missing pkg-config/SDL3 prints `DEPENDENCY_MISSING` and exits 2 —
  never a silent skip, never an install.
- Every run freezes all inputs (test + SOURCES + every project header under
  `runtime/include`, `platform/host`, `platform/apple`) into a unique
  `build/w47-audio-registration/run-<time_ns>/` tree with a SHA256
  `inputs.json` manifest and compiles from that frozen copy
  (`nice -n 10`, C11 `-O1 -g -Wall -Wextra -Werror -fno-strict-aliasing`,
  three include dirs, `-pthread -lm`), so concurrent fleet edits cannot mix
  revisions. Compile bounded at 180 s, each binary at `timeout 25` (the
  tests' own `alarm(20)` bounds them further). Post-run drift against the
  frozen manifest is reported as `LIVE_DRIFT=[]`.
- One nice-10 compiler at a time; all runs were executed sequentially.

Preservation and coordination
-----------------------------

The Makefile change is purely additive: `78 insertions(+), 0 deletions(-)`
against HEAD — the inherited Wave-46 Excel registration block survives
byte-exact (37 content lines + its blank separator = the inherited 38-line
insertion), and every pre-existing target is untouched. Each phony lane
names its committed test file and the recipe as explicit prerequisites, so
a vanished fixture fails the lane loudly and
`tools/check_test_registration.py --candidate` classifies both de8b899
tests **REGISTERED** (`RESULT 2 candidate(s), 0 gap(s)`), closing the
census gap w47-media-next reported. `make -n` parse checks of `test`,
`runtime`, `test-excel-compile` and the four new lanes pass. The new
`test-audio-*` targets are auto-discovered by `tools/check_all.sh` (regex
over `test-*:` targets); this lane did **not** run any aggregate.

Both tests are the exact bytes committed in de8b899 — no fixture was
modified. The lane touched no file outside its OWNED set plus the two new
tests-own files allowed by the brief.

Scope limits
------------

This registration proves the two committed focused fixtures only, on the
machine's installed toolchain. It adds no hardware-audio, in-game audio,
boot, 36-table, whole-project or aggregate claim. As in W46_AUDIO_REVIEW:
neither run certifies a physical audio device; the SDL backend links real
code but the tests drive authored inert hooks.

Verification
------------

All five recipe lanes, executed sequentially (one nice-10 compiler at a
time), each rc=0 with `LIVE_DRIFT=[]`:

```sh
python3 tests/glm_wave47/audio_recipe.py --test runtime-integration --cc gcc
python3 tests/glm_wave47/audio_recipe.py --test cleanup-retry --cc gcc
python3 tests/glm_wave47/audio_recipe.py --test cleanup-retry --cc clang --sanitize
python3 tests/glm_wave47/audio_recipe.py --test runtime-integration --cc clang
python3 tests/glm_wave47/audio_recipe.py --test runtime-integration --cc clang --sanitize
nice -n 10 make test-audio-runtime-integration
```

Observed (2026-10-08): the cleanup-retry matrix prints its 15 PASS lines and
the integration closure its 6 PASS lines under gcc, clang and clang
ASan/UBSan identically (matching the W46_AUDIO_REVIEW frozen evidence), e.g.:

```text
PASS resource PENDING: owner retained after granular audio cleanup; final arena release completes once
LIVE_DRIFT=[]
OK runtime-integration cc=clang sanitize=True run=…/build/w47-audio-registration/run-1791444606595551686
```

Registration gate:

```sh
python3 tools/check_test_registration.py \
  --candidate tests/astra_wave45/audio_cleanup_retry_test.c \
  --candidate tests/astra_wave45/runtime_integration_test.c
python3 tests/glm_wave47/audio_registration_test.py
```

```text
REGISTERED     tests/astra_wave45/audio_cleanup_retry_test.c  [targets: test-audio-cleanup-retry,test-audio-cleanup-retry-sanitize]  ci=no
REGISTERED     tests/astra_wave45/runtime_integration_test.c  [targets: test-audio-runtime-integration,test-audio-runtime-integration-sanitize]  ci=no
RESULT 2 candidate(s), 0 gap(s)
test_0_targets_declared ... ok
test_1_provenance_is_the_portable_wave41_closure ... ok
test_2_asset_free_and_honest_dependencies ... ok
test_3_sanitizer_twin_and_bounds ... ok
test_4_excel_block_preserved_and_change_additive ... ok
test_5_focused_run_default_compiler ... ok
test_6_focused_run_clang ... ok
test_7_sanitizer_twin_run ... ok
test_8_failure_propagates_from_lane_recipe ... ok
test_9_registration_census_sees_both_lanes ... ok
Ran 10 tests in ~21s
OK
```

The gate re-runs `make test-audio-cleanup-retry` (default cc),
`make test-audio-runtime-integration CC=clang`,
`make test-audio-cleanup-retry-sanitize` (each rc=0, key PASS lines and
`LIVE_DRIFT=[]` asserted) and a propagation probe
(`make test-audio-runtime-integration CC=false` → make fails with
`COMPILE_FAILED`). Its frozen input manifest lands in
`build/w47-audio-registration/gate-<ns>/manifest.json`; regenerable binaries
are pruned after each gate run.

```sh
python3 tools/repo_guard.py tree
git diff --check Makefile tests/glm_wave47/audio_recipe.py tests/glm_wave47/audio_registration_test.py
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
(no diff-check output; exit 0)
```

Private evidence: `build/w47-audio-registration/` (ignored) holds every run
dir with `inputs.json`, `command.json`, compile/run logs, `drift.json` and
the gate manifests. No Blizzard bytes outside ignored `build/`.
