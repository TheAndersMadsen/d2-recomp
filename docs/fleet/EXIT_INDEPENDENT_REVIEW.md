# Independent cooperative-core review — wave 40

Review complete; one P2 concurrency finding was subsequently fixed by root.
Production was read-only during the independent review.
This is a review of bounded core correctness, not gameplay, shutdown, worker
quiescence, or USER32/CRT completion. Root's prior 12 normal/12 stopped acceptance
was background evidence, not rerun or substituted for independent review.

## P2 — late cold-cache binder rewrites a published non-atomic payload

Root follow-up: `bind_thunk` now rechecks the published binding under `g_mu`
and returns its existing payload without rewriting it. A fresh
`python3 tests/astra_wave40/test_exit_independent.py --tsan` run in
`build/w40-exit-independent-review/frozen-irunkt35` exited 0 with 400000 warm
reads, no TSan warning, valid frozen hashes and no live drift. The failing
pre-fix evidence below is retained as history.

`runtime/src/dispatch.c:267-285`, `bind_thunk`: two callers can both load a null
`g_bind[idx]` before acquiring `g_mu`. The first initializes `g_pop[idx]` and
publishes the entry. The second subsequently acquires the mutex but does not
recheck the cache; it rewrites `g_pop[idx]` while another caller can read that
same non-atomic value through the lock-free fast path at line 269. Atomic
publication orders the initial write, not the later rewrite. Writing the same
value still constitutes a C data race. Registry/image/contract mutation is not
required, so the documented frozen-table execution contract does not exclude it.

ThreadSanitizer confirms the write at line 283 versus read at line 269, with
one warning. This affects resolver dispatch shared by cooperative and legacy
callers. No wrong guest result or crash was observed; the demonstrated impact
is undefined behavior in supported concurrent cache use. Inspection of
`git show HEAD:runtime/src/dispatch.c` confirms the pattern predates w38; do not
attribute it to the cooperative changes or the active USER32/CRT owners.

Proposed owner fix: after acquiring `g_mu`, re-read `g_bind[idx]`; if populated,
copy its already-published pop value and return without rewriting it. Keep the
external quiescence rule for registration/reset. An atomic payload is another
possible repair, but should not imply concurrent table mutation is supported.
Root must assign/approve and integrate any production change; this worker did
not edit production or a private patched production copy.

## Targeted evidence

The owned Python probe freezes the actual sources and headers into a unique
ignored directory. It includes the existing authored PE fixture and actual
CPU/PE/dispatch implementations; the inherited legacy test main is renamed and
never executed. Two threads call the real internal binder on one certified
stdcall import. A linker wrapper around `pthread_mutex_lock` holds both callers
at the cold-miss boundary, delays one, and verifies that it acquires the lock
after publication. Both threads then exercise 400000 total warm-cache reads.
No registry mutation, guest bytes, USER32 implementation, or CRT implementation
participates. The wrapper does not change cache reads/writes or lock semantics;
it only schedules lock acquisition. Sleep does not create a happens-before
edge for the unsynchronized payload. The test does not claim resolver RET or
full guest execution acceptance from this internal-path fixture.

Commands run from repository root:

```sh
python3 tests/astra_wave40/test_exit_independent.py
```

Exit 0, final normal run `build/w40-exit-independent-review/frozen-7o6qe0a8`:

```text
gcc EXIT 0
PATH CONFIRMED: two cold misses; one enters slow path after publication; 400000 warm reads
clang EXIT 0
PATH CONFIRMED: two cold misses; one enters slow path after publication; 400000 warm reads
FROZEN_HASH_CHECK PASS []
LIVE_DRIFT []
```

Normal success establishes the path only; it does not mean the race is fixed.
Both compilers run sequentially at nice 10, C11/O1/Wall/Wextra/Werror.

```sh
python3 tests/astra_wave40/test_exit_independent.py --tsan > build/w40-exit-independent-review/tsan-final.log 2>&1
```

Python exit 1, probe exit 66, final TSan run
`build/w40-exit-independent-review/frozen-_r26fw5l`:

```text
gcc EXIT 66
PATH CONFIRMED: two cold misses; one enters slow path after publication; 400000 warm reads
WARNING: ThreadSanitizer: data race
SUMMARY: ThreadSanitizer: data race runtime/src/dispatch.c:283 in bind_thunk
ThreadSanitizer: reported 1 warnings
FROZEN_HASH_CHECK PASS []
LIVE_DRIFT []
```

Exact compiler argv is retained in each run's `commands.json`; full report is
in `gcc.log`. `manifest.json` hashes the frozen input bytes. Recheck with:

```sh
python3 tests/astra_wave40/test_exit_independent.py --check-snapshot build/w40-exit-independent-review/frozen-_r26fw5l
```

The snapshot check verifies source hashes and reports live drift separately;
it does not hash compiler binaries or certify the log contents. Earlier probe
runs are retained and are not the final evidence references above. The TSan
mode is intentionally failing on the current production defect; do not register
its normal-mode exit 0 as a race-freedom or cooperative-completion gate.

## Other reviewed paths — no additional finding

- First-writer publication: `cpu.c:23-71` packs bit 32 and the full 32-bit code
  into one release CAS. Acquire reads cannot observe a stop flag without its
  code. Zero is distinct from running. Losing requests need not acquire the
  winner because their return value only acknowledges a bound CPU; code reads
  use acquire. Binding, lifetime, and membership still require quiescence.
- Nested boundaries: `dispatch.c:400-445` keeps CPU, saved current CPU, and ESP
  in each invocation's cleanup record, restores before STOPPED/sentinel
  handling, and leaves EAX output untouched on STOPPED. Nested different-CPU
  calls restore the saved pointer rather than assuming the same CPU. No new
  cancellation proof or unsupported returning-trap recovery is claimed.
- Resolver RET suppression: `dispatch.c:343-374` rejects uncertified shims
  before argument reads, restores current CPU and counts a returned shim,
  then checks stop before EAX, return-slot read, EIP, or ESP changes. A concurrent
  stop after a checkpoint is allowed by the documented cooperative contract.
- Old-object admission: copied function-pointer allowlist, literal ABI 1
  emitted certificates, checked resolver/shim ABI, and ordinary-registration
  capability clearing agree. Host declarations are trusted; no claim of
  protection against deliberately forged host certificates is made.
- Generated paths: CALL and CALLIND immediately emit post-call guards;
  external/computed calls use checked dispatch, selected calls check admission;
  tails/fallthroughs return immediately; shared bodies guard before alternate
  entry selection. Internal gotos do not promise loop interruption. Cooperative
  emission rejects CRT overrides, all CALLOTHER, and static trap/hook paths.

These are source-review conclusions against the frozen inputs, not additional
executed coverage of each route. No new omitted cooperative guard was found.
The known production callback, worker binding, blocked-worker, certificate
assembly and activation exclusions remain; active USER32/CRT changes are not
classified as new findings here.

## Scope checks

No applicable AGENTS.md was found in the worktree or physical ancestor paths.
Fleet instructions and wave 40 ownership were read. Inherited dirty edits were
preserved. No installs, git writes, nested agents, schedules, canonical builds,
full game builds, shared aggregate tests, or accepted-seal changes occurred.

`python3 tools/repo_guard.py tree` returned:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
