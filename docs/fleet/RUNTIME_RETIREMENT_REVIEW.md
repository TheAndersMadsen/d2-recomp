# Runtime retirement review

2026-10-07 — w38-runtime-review. Independent review of w37 adoption in
`platform/host/game_runtime.c` and `.h`, real group/child/CloseHandle/reset paths
in `runtime/src/winshim.c`, dispatcher child entry and CPU cleanup, and the
authored w33 prepare and w35 membership tests. No applicable AGENTS.md was found.
Production files and prior accepted seals were read-only.

Result: no correctness defect found within the documented externally serialized,
owner-thread lifecycle. This is a bounded source review and fixture result, not
new shutdown, boot, gameplay, or game-completion acceptance.

## Reviewed invariants

- `d2r_game_runtime_prepare` copies configuration and acquires the process token,
  checks legacy dispatch, then begins the child group before dispatch/config
  mutation. Binding refusal releases only the new owner's allocations/token;
  an unrelated group remains bound. The existing fixture exercises this with a
  real external group, not an injected group return.
- Once begin succeeds, `*out` retains the owner even on failure. Attempt bits
  precede mutations and each registrar call; completed bits follow success.
  Therefore the partially installed failing lane participates in rollback.
  Existing tests fail the second registration in each of all fourteen real
  registrars and verify attempt/completion masks, group end, registry removal,
  dispatcher removal and retained process-token exclusion.
- Rollback calls the same retire path and deliberately keeps the original
  preparation error. Callers must inspect the returned owner's phase, rather
  than interpret prepare failure as permission to release memory. Under normal
  pre-entry preparation there are no admitted children; an empty closed group
  completes and ends. The baseline tests prove this for image, registry,
  registrar and cwd failures; they do not model a registrar launching children.
- `retire`, `destroy`, `spec`, and `inspect` check `pthread_equal` against the
  creating host thread before accessing mutable lifecycle state. The test
  exercises wrong-thread retire/destroy/spec and token exclusion. Inspect's
  equivalent guard was reviewed in source, not separately behavior-tested.
  This discipline does not make concurrent legacy mutation safe.
- Retirement records RETIRING, closes admission, then runs the real join barrier
  and group end before any adapter reset/config free/dispatch shutdown. Nonzero
  group ownership is retained on any failed step. Destroy refuses RETIRING;
  spec remains accessible there. Admission and membership insertion share the
  shim lock, so a successful create before close belongs to the group, while a
  later create is rejected. Public-handle closure does not discard membership.
- The barrier reserves members with `joining`, drops the shim lock for native
  joins, and retains the entire list if a join or allocation cleanup fails.
  A failed join leaves `native_valid` set; a successful join clears it even if
  unmapping failed. This distinguishes retrying a join from retrying cleanup.
  Existing tests cover BUSY and cleanup-only retries; the new case covers the
  missing native-join-error branch through the actual runtime.
- End requires the same token, closed admission and an empty member list.
  Under the valid serialized contract, successful barrier completion satisfies
  these conditions and no new admission can intervene. There is no legitimate
  end-failure sequence here to manufacture: runtime retention on end failure
  was reviewed in source only. External token manipulation can make it invalid
  permanently and is outside the ownership contract.
- Successful end clears the runtime's group token once. Successful retirement
  is idempotent; the process token remains held until destroy. Caller arena
  release failure is already tested and cannot enable another runtime owner.

## Narrow new behavioral case

`tests/astra_wave38/runtime_retirement_review.c` includes the existing authored
fixture with its main and counted join wrapper renamed, avoiding a copied PE,
registrar harness or duplicated suite. Its own main runs only the new case.
It requires the w33 fixture in the source closure and the same linker wraps.

A real dispatched child enters, its running public handle closes, and a condition
handshake releases it. An unmap fault preserves its stack/TEB at actual trampoline
completion. The TLS destructor signals that ordering; the fault is then removed.
Two injected `pthread_join` EINVAL returns consume no native join. Both real
barrier calls produce INCOMPLETE and runtime retention: stack/TEB, copied config,
registry/cwd, dispatcher, arena and tokens remain; destroy/new admission fail.
Removing the join fault permits exactly one real join, allocation cleanup and
group end. Repeated retirement does not join/end again. This is a controlled
error-return test, not a claim that a genuine EINVAL condition is recoverable.
No group/barrier results are replaced. The original baseline runs separately.

## Verification and evidence

Frozen run: `build/w38-runtime-review/verify-0swkozg1/`. All source files and
runtime headers were copied before compiling; `inputs.json` records SHA-256.
One nice-10 compiler ran at a time, C11 `-Wall -Wextra -Werror`, no game archive.
Exact expanded commands are `baseline-gcc.command`, `baseline-clang.command`,
`review-gcc.command`, `review-clang.command`, `review-sanitize.command`; compiler
working directory is the run's `source/`. Matching build/test logs are retained.

Commands run from repository root:

```sh
python3 build/w38-runtime-review/verify.py
```

Observed summary (full test output is in the logs):

```text
baseline-gcc compile rc 0
baseline-gcc test rc 0
baseline-clang compile rc 0
baseline-clang test rc 0
review-gcc compile rc 0
review-gcc test rc 0
review-clang compile rc 0
review-clang test rc 0
DRIFT []
```

Both baseline binaries print the six existing PASS groups, including all fourteen
partial registrars and actual child retention. The USER32 registration failure
diagnostic is the expected injected failure. Both review binaries print:

```text
PASS two native join failures retain group, allocations, config and token;
     retry performs one real join, cleanup and group end; retire is idempotent
```

Clang ASan/UBSan with leak detection also compiled and ran the same frozen review
case (no diagnostics): `review-sanitize compile rc 0`, `review-sanitize test rc 0`,
and the same two PASS lines. Retained binaries can be rerun with:

```sh
timeout 25 build/w38-runtime-review/verify-0swkozg1/baseline-gcc
timeout 25 build/w38-runtime-review/verify-0swkozg1/baseline-clang
timeout 25 build/w38-runtime-review/verify-0swkozg1/review-gcc
timeout 25 build/w38-runtime-review/verify-0swkozg1/review-clang
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 timeout 25 build/w38-runtime-review/verify-0swkozg1/review-sanitize
python3 tools/repo_guard.py tree
```

Guard output: `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
Separate post-sanitizer comparison: `HANDOFF DRIFT []`, retained in
`handoff-drift.json`. This does not assert future moving sources remain tested.
Root's earlier verify-wuxaz9ip is supplied context, not this review's evidence.

## Remaining risks and integration boundary

The group covers admitted children, not primary execution, unmanaged/detached
legacy workers, native I/O workers or callbacks. A live child may remain BUSY
indefinitely. Native joins can block in TLS destruction; the host must not hold
cleanup-dependent locks or cancel its joining thread. Thread identity checks
assume the original owner remains alive; ownership cannot transfer via pthread
identifier reuse. Barrier completion does not certify void adapter-reset resource
release or the caller's later arena/image release. Borrowed target/contract and
callback storage must survive retirement. These remain host integration duties.

No live boot activation, new shutdown acceptance, global aggregate, Apple check
or TSan claim. CPU/dispatch/process sources are actively owned by
w38-exit-propagation: future adoption requires another frozen closure and review
of primary-thread/callback completion. Review itself has no blocker. Build target
registration for this optional regression is a cross-owner proposal, not done.

Final comparison after retained-binary reruns detected concurrent drift (recorded
separately in `build/w38-runtime-review/verify-0swkozg1/final-drift.json`):

- `runtime/src/dispatch.c`
- `runtime/src/cpu.c`
- `runtime/src/kernel32_process_adapters.c`
- `runtime/include/d2r/cpu.h`
- `runtime/include/d2r/dispatch.h`
- `runtime/include/d2r/kernel32_process_adapters.h`

All retained binaries still pass against the frozen closure. These newer source
versions are unverified by this review; root must freeze and verify them before
claiming current-tree acceptance. Earlier DRIFT [] and HANDOFF DRIFT [] remain
accurate historical observations and have not been overwritten.
