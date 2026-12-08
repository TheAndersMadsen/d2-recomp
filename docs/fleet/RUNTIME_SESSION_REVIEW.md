# Independent runtime/session review

2026-10-07 — w41-session-independent-review. **No implementation defect found
in the reviewed pre-worker-binding composition.** Production files were read-only.
The new focused test verifies ownership-transfer rejection and partially completed
media cleanup; it supplements, rather than reruns, the existing composition suite.
This is authored portable host-lifetime evidence, not gameplay, Apple-device,
production cooperative-entry, or audio activation acceptance.

## Findings

- Adoption is transactional. Runtime inspection rejects the wrong owner/phase
  before transfer. Allocation failure and the real session setter's rejection
  also retain both caller handles. The new test reaches the setter with a valid
  same-thread PREPARED runtime but a foreign-thread session, then separately with
  an already-started session. All three missing mandatory hooks are rejected.
  An existing completion fence survives failed adoption and executes once on
  subsequent normal session completion. Successful adoption clears both handles
  and copies the hook aggregate.
- A media hook may close the real game-audio binding and then fail. The adapter
  retains the session/runtime and retries the hook without repeating the already
  successful producer fence or session output close. The test implements the
  required hook-owned progress using the cleared binding pointer, returns FAILED,
  then PENDING, then READY, and observes one binding close, one output close,
  three media invocations, and one resource release. Runtime dispatch remains
  live until media success. Wrong-thread polling/abort/destruction between retries
  does not advance any stage or change the caller's result.
- Failed pthread startup immediately rolls back attached output and input in
  `apple_session_start`; it does not invoke the completion fence. Subsequent
  `abort_unstarted` safely completes the same partial-media sequence. This does
  **not** retroactively protect already-admitted external producers: the public
  contract prohibits admitting them before a failed start. The new fixture has
  none. That precondition is not reported as an implementation bug.
- READY is latched at each adapter stage. A hook that has partly succeeded but
  returns PENDING/FAILED must retain its own substage progress. The adapter cannot
  infer which caller resources were released. Destination/lifecycle/input and
  callback contexts must still survive their documented destruction boundaries.
- `game_runtime_quiesce` closes and drains the child group, then ends it before
  invoking the external producer hook. `d2r_thread_group_end` restores legacy
  admission; it is not a permanent process-wide admission fence. No new guest
  admission after teardown and a native/input producer gate excluding future
  callbacks are explicit caller responsibilities. READY from a hook is an
  assertion backed by that caller's protocol, not independent proof. A caller
  that launches new native/guest work afterward violates the contract.

The review traced `game_runtime_session.{c,h}`, `apple_session.{c,h}`,
`game_session.c`, `game_runtime.{c,h}`, `game_audio_binding.c`, input attachment,
and the frozen winshim group lifecycle. Existing wave40 evidence already covers
real child/native-producer/output joins, primary/child join failures, invalid
hook status, resource-release failure, recursion, stop, and unstarted rollback;
those were not duplicated for activity. Real gfx/cine cleanup, a production
native callback admission implementation, and new worker-stop binding remain
outside this review's tested closure.

## New test and limits

`tests/astra_wave41/runtime_session_review_test.c` links the actual runtime
registrars, session coordinator, audio binding, DirectSound and mixer. Its small
inert PE is authored and never executed. Linker wrappers fail precisely the next
armed `calloc` or `pthread_create`; no production function is replaced.

The output hooks are synchronous counters with no output callback thread; this
fixture checks session output-close ordering, not callback joining or audible
playback. Its producer hook validly fences an empty set. Actual native/output
joining evidence belongs to wave40's existing fixture. Successful binding cleanup
is real; the following FAILED/PENDING responses are deliberate caller-hook fault
injection. Failure of an actual gfx/cine cleanup API is not claimed.

## Frozen verification

Run directory: `build/w41-session-independent-review/run-9wdwsxwi/`.
All production sources/headers were copied before the worker-binding edit. Every
shared input hash matches root's `build/w40-session-runtime-compose/run-scpflben/`
manifest, including the dispatcher race fix. Root's recorded `drift.json` is `[]`;
its GCC/Clang logs were inspected, not freshly rerun by this reviewer.

Commands actually executed from repository root:

```sh
nice -n 10 python3 -B build/w41-session-independent-review/verify.py
python3 -B tools/repo_guard.py tree
```

One nice-10 compiler ran at a time, GCC then Clang, C11, `-O1 -g`,
`-Wall -Wextra -Werror -fno-strict-aliasing`, ASan/UBSan,
`-fno-sanitize-recover=all -fno-omit-frame-pointer`; existing SDL3 pkg-config
flags, pthread and math; wrappers `pthread_create` and `calloc`.
Both compiler exits and both test exits were 0. Each test printed:

```text
PASS adoption: missing hooks/allocation/foreign session/started/phase; handles and prior fence retained
PASS partial media mode 0: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation
PASS partial media mode 1: binding close then FAILED/PENDING/READY; retry and wrong-thread isolation
PASS independent runtime/session review (authored host lifetimes only)
```

Additional actual output:

```text
Source drift: ['runtime/include/d2r/winshim.h', 'runtime/src/winshim.c']
Root baseline recorded drift: []
Shared inputs differing from root run-scpflben: []
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`inputs.json` records the original closure; `review-inputs.json` adds the new
review test. `gcc-command.json`, `clang-command.json`, version files and logs
retain exact argv/results; `baseline-comparison.json` records the baseline
comparison. The helper now allocates a unique `replay-*` directory for reruns,
copying the preserved pre-binding closure and current review test; it never
silently substitutes current production or overwrites the original evidence.

To replay an individual recorded command into fresh output without that helper:

```sh
python3 - <<'PY'
from pathlib import Path
import json, os, subprocess, tempfile
run = Path('build/w41-session-independent-review/run-9wdwsxwi').resolve()
for cc in ('gcc', 'clang'):
    out = Path(tempfile.mkdtemp(prefix='recheck-', dir=run.parent))
    cmd = json.loads((run / (cc + '-command.json')).read_text())
    cmd[cmd.index('-o') + 1] = str(out / 'test')
    subprocess.run(cmd, cwd=run / 'source', check=True)
    env = os.environ | {'ASAN_OPTIONS': 'detect_leaks=1:halt_on_error=1',
                        'UBSAN_OPTIONS': 'halt_on_error=1', 'TMPDIR': str(out)}
    subprocess.run(['timeout', '15s', str(out / 'test')], cwd=out,
                   env=env, check=True)
PY
```

For fresh integration, use the source list in [GAME_RUNTIME_SESSION.md](GAME_RUNTIME_SESSION.md),
replace the wave40 test with this test, and use only the two wrappers above.
Freeze a new complete closure first. The evidence here does not certify current
winshim changes. No aggregate builds, installations, git writes, private assets,
nested agents, or production edits were performed.

Final handoff check also detected `runtime/include/d2r/video_driver.h` drift.
The assertion expecting only the two winshim files exited 1; inspection with
`diff -u` found a pixel-contract comment-only edit (diff's expected exit 1).
No runtime/session source or review-test drift occurred. `handoff-drift.json`
records the complete final list: video_driver.h, winshim.h and winshim.c.
This concurrent documentation edit does not turn the frozen run into current-tree
acceptance; no compiler rerun was needed for the unchanged review deliverable.
