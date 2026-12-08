# w41-composition-portable status

STATUS: done — portable source-only exact runner/recipe published for the
completed w40 game_runtime_session composition test. READY TO COMMIT.

No gameplay/boot/activation/Apple-device/cooperative-capability/worker-binding
claim. No aggregate or canonical build. No make target, no Makefile/runner/CI
edit. The ignored w40 verify helper was never executed; no ignored helper is
needed by anything published here. No private game bytes: the only image is the
inert authored PE inside the test. Inherited dirty edits preserved; no git
writes; root alone commits. No applicable AGENTS.md was found in repository
ancestors or owned subtrees.

FILES (complete and green):
- tests/astra_wave41/test_runtime_session_recipe.py
- docs/fleet/RUNTIME_SESSION_RECIPE.md
- docs/fleet/status/w41-composition-portable.md
- docs/fleet/outbox/w41-composition-portable.md

Own ignored evidence: build/w41-composition-portable/ (unique frozen run dirs
20261007T212554Z-8u9l_3kn, 20261007T212614Z-lvcd9e_0, recipe-B87iQThH).

## What was delivered

- docs/fleet/RUNTIME_SESSION_RECIPE.md publishes the exact portable command
  for tests/astra_wave40/game_runtime_session_test.c on the root run-scpflben
  closure: 36 compile inputs (test + 35 sources, exact link order), three
  include dirs, C11 -Wall -Wextra -Werror + ASan/UBSan, real SDL3 through one
  pkg-config sdl3 substitution, exactly the three link wrappers
  (-Wl,--wrap=pthread_create/-pthread_join/munmap), -pthread -lm, nice -n 10,
  unique build/w41-composition-portable/ mktemp dir, timeout 20s.
- The frozen closure is machine-checkable in tracked source:
  FROZEN_SHA256 (72 entries = 36 compile inputs + 36 transitively included
  project headers) embedded from build/w40-session-runtime-compose/
  run-scpflben/inputs.json. Drift is computed and printed as DRIFT lines on
  every test run; the recipe certifies the frozen manifest and never claims
  the worktree is at any branch/label state.
- Explicit dependencies + honest missing-dependency behaviour: pkg-config
  `sdl3` is the single external library; SDL3-MISSING => the lane is
  DEPENDENCY_MISSING with probe evidence, never a fake pass, no installs.
- Opt-in source-only runner (one compiler, bounded): the tracked
  tools/run_fleet_fixture.py engine is imported read-only with an authored
  spec (lane deliberately NOT added to the shared allowlist); it freezes
  inputs, compiles once at nice 10, runs bounded, records inputs-sha256.json/
  logs/results.json/drift per run. The full GCC+Clang matrix is not repeated.
- tests/astra_wave41/test_runtime_session_recipe.py: static regression
  (deterministic, no compiler/SDL needed) — doc command checked token-for-token
  against the frozen closure, all inputs exist, portability negatives (no
  verify.py, no priv/, no make, no foreign build paths), dependency + drift
  label checks, no new C test added by this recipe.

## Drift label (publication 2026-10-07)

Live worktree vs the frozen run-scpflben manifest differs in exactly five
files, all owned/in-flight elsewhere (also printed as DRIFT lines every run):
runtime/src/winshim.c + runtime/include/d2r/winshim.h
(w41-worker-stop-binding), runtime/include/d2r/video_driver.h
(w41-pixel-contract-doc, comment-only per w41-session-independent-review
inspection), runtime/src/dispatch.c + runtime/include/d2r/dispatch.h
(unattributed at publication; dispatch adapter requested in the
w41-worker-stop-binding outbox). Re-checked immediately before this status
write: still exactly these five.

VERIFY (root should rerun):
```sh
python3 -B tests/astra_wave41/test_runtime_session_recipe.py
python3 -B tools/repo_guard.py tree
```
Optional bounded one-compiler freeze/run:
```sh
D2R_RUNTIME_SESSION_RECIPE_LIVE=1 python3 -B tests/astra_wave41/test_runtime_session_recipe.py
```

Actual output (static + guard), 2026-10-07:
```text
SDL3-READY (SDL3 3.4.16)
DRIFT vs run-scpflben frozen manifest (5 file(s)): dispatch.h, video_driver.h,
winshim.h, dispatch.c, winshim.c
Ran 15 tests in 0.006s
OK (skipped=1)            # skipped = opt-in live lane only
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Actual output (live, one compiler, GCC 16.1.1, ASan/UBSan, nice 10, frozen
inputs, run dir build/w41-composition-portable/20261007T212614Z-lvcd9e_0):
```text
LIVE runtime-session gcc asan-ubsan -> PASS (drift 0 file(s))
compile 10.28s, run 0.17s, exit 0
PASS mode 0..3 + PASS runtime-session composition: natural/stop/unstarted/
create-failure; owner/reentry; real child, producer and output joins
LIVE DRIFT vs frozen manifest: 5 file(s)
```

The portable command run verbatim in its own unique dir
build/w41-composition-portable/recipe-B87iQThH: exit=0, same five PASS lines.

Missing-dependency behaviour demonstrated by masking pkg-config:
```text
test_published_recipe_passes_one_frozen_bounded_compiler ... skipped 'DEPENDENCY_MISSING: pkg-config not found (needed for sdl3)'
```

Limits: the live pass certifies the inputs frozen at its own run timestamp
(including the five drifted files as they stood at 21:26Z); it is not a
current-tree, HEAD or integration claim. Root should re-freeze/retest the
integrated closure when the in-flight winshim/dispatch work lands. PROPOSALS:
see own outbox (nonblocking lane registration; review-owner FYI).
NEXT: root reviews/commits the four owned files; registration of the
runtime-session lane in the shared runner stays root's decision.
