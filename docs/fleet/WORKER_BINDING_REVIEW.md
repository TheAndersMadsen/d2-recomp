# Independent worker binding review — wave 42

Review scope: frozen winshim group/stop contract, not the active production
adapter in dispatch.c. No production files changed, guest bytes, game boot,
aggregate suite, or CreateThread certification. Prior w41 seven-mode results
are background evidence, not rerun results for this review.

## Actionable finding: failed-launch rollback loses cleanup retry

In frozen `runtime/src/winshim.c:2241–2263`, native launch failure removes the
new member before rollback unmaps. If both attempts to unmap each allocation
fail, stack/TEB mappings remain but the control block is freed. A closed group
then returns COMPLETE, and a later barrier after the backend recovers does not
retry these mappings. This is an **inherited failure-path limitation**, not a
new stop-binding regression: THREAD_MEMBERSHIP explicitly says failed-create
unmap policy is unchanged, and no native worker was admitted successfully.
Do not interpret this result as a failure to join an executing worker.

The `rollback` diagnostic uses real group begin/CreateThread/close/barrier/end,
a real arena and real session. Linker wrappers return EAGAIN at native launch
and persistent failure at unmap; they record the actual allocation addresses.
It observes exactly two still-mapped allocations after backend recovery and
another barrier, with zero native joins:

```text
OBSERVED rollback: barrier_before=0 barrier_after=0 retained_mappings=2 joins=0
FINDING: failed native launch loses group cleanup retry for stack and TEB (inherited policy)
```

Impact: a host retaining/reusing this arena cannot use group barrier success as
proof that *failed creation attempts* released their allocations. Whole-arena
teardown eventually disposes of them, but group cleanup cannot reclaim them.
This test's zero exit status means the diagnostic reproduced the current gap;
it is intentionally not a regression assertion that a fix has passed.

Proposal to root/winshim owner: retain rollback cleanup authority when either
stack or TEB unmap fails. For a grouped failed launch, a cleanup-only member
could be marked exited with no native join required, holding only its group
reference. Keep the existing successful-release bookkeeping precise; barrier
should return INCOMPLETE while cleanup fails, then COMPLETE after recovery.
Also decide an explicit policy for ungrouped failed launch. Do not insert this
fix into the dispatcher adapter. After a fix, invert the rollback test to
require INCOMPLETE then COMPLETE with both allocations free and zero joins.

## New focused evidence

`tests/astra_wave42/worker_binding_review_test.c` links only winshim.c, cpu.c,
and address_space.c. Its session creation/publication/query and all groups,
threads, handles, arenas, joins and cleanup are real. The entry callback is a
**deliberately invalid capability** used solely in negative death tests; no
CPU/guest adapter implementation is duplicated. All valid-path scenarios must
skip it at a cancelled or stopped trampoline boundary. The legacy hook fails
if called. Wrappers inject host failures or pause native launch; group logic
is never substituted.

- `close-cancel`: destroy the heap binding descriptor before worker creation;
  close a stopped, suspended worker's handle without resume. Persistent unmap
  failures survive handle closure. Two INCOMPLETE barriers retain ownership;
  recovery releases both mappings without a second join. Session stays alive
  until successful end.
- `resume-stop`: same lifetime and retry path, but resume causes the copied
  callback to query the original real session. Exact `0x87654321` exit code,
  zero entry calls, one join. Post-publication creation rejects with
  ACCESS_DENIED.
- `admission`: pause native launch after CreateThread's admission query while
  it holds the shim lock. Publish real stop and start admission closure, then
  permit native launch. This forces a successful create whose earlier query
  did not see stop. The closed group retains the suspended member (BUSY),
  resumed trampoline skips entry, and one native join completes the group.
  Creation after closure rejects. The closer's scheduling relative to native
  launch is not claimed; the stop-between-query-and-launch ordering is forced.
- `outcomes`: isolated child processes with core dumps disabled verify SIGABRT
  for an unknown entry outcome and STOPPED without session stop publication.
  A returned/signaled worker or timeout would fail the test.
- `rollback`: diagnostic finding above, not a fixed-behavior success claim.

GCC and Clang C11 `-Wall -Wextra -Werror`, plus Clang ASan/UBSan, ran all five
modes serially at nice 10. Sanitizers used
`ASAN_OPTIONS=detect_leaks=1:handle_abort=0`; deliberate death cases terminate
before leak reporting. Other modes unbind/destroy the session and destroy the
arena. Sanitizer success does not negate the mapped-resource rollback finding.

## Reviewed obligations and limits

Descriptor storage is copied; session and callback code remain borrowed.
Callers must keep them, the arena, and dispatch dependencies alive through
successful group end, including every BUSY/INCOMPLETE retry. The tests destroy
only descriptor storage early; prematurely freeing the borrowed session would
violate the API contract and is not a discovered runtime bug.

Stop is neither wakeup nor admission closure. A suspended member remains BUSY
until resume or pre-start handle close; native blocking and TLS teardown may
still delay completion. Those are explicit documented obligations. The forced
admission race likewise conforms to the documented contract.

Read-only inspection confirms callback queries during creation run under the
shim lock, requiring nonblocking, non-reentrant callbacks. Running-handle
membership uses the existing retained group list; prior w41 testing covers
that path. This focused test adds suspended-handle closure, not another full
running guest-body fixture. No TSan, exhaustive schedule exploration, arbitrary
adapter safety, production adapter verification, or blanket certification.

## Reproduction from tracked sources

From repository root, the following creates unique frozen inputs and builds
one compiler at a time. No ignored helper, dispatch.c, private assets, or
aggregate targets are required. `rollback` is a diagnostic of the current gap.
The snapshot copies all public headers for self-contained includes; not every
copied header is a compiled dependency.

```sh
set -eu
mkdir -p build/w42-worker-binding-review
review_dir=$(mktemp -d "$PWD/build/w42-worker-binding-review/replay-XXXXXXXX")
mkdir -p "$review_dir/source/runtime/src" "$review_dir/source/runtime/include" "$review_dir/source/tests/astra_wave42"
cp -R runtime/include/d2r "$review_dir/source/runtime/include/"
cp runtime/src/winshim.c runtime/src/cpu.c runtime/src/address_space.c "$review_dir/source/runtime/src/"
cp tests/astra_wave42/worker_binding_review_test.c "$review_dir/source/tests/astra_wave42/"
(cd "$review_dir/source" && sha256sum runtime/include/d2r/*.h runtime/src/*.c tests/astra_wave42/*.c) > "$review_dir/inputs.sha256"
for compiler in gcc clang; do
  nice -n 10 "$compiler" -std=c11 -Wall -Wextra -Werror -pthread \
    -I"$review_dir/source/runtime/include" \
    "$review_dir/source/tests/astra_wave42/worker_binding_review_test.c" \
    "$review_dir/source/runtime/src/winshim.c" \
    "$review_dir/source/runtime/src/cpu.c" \
    "$review_dir/source/runtime/src/address_space.c" \
    -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm \
    -o "$review_dir/$compiler-review"
  for mode in close-cancel resume-stop admission outcomes rollback; do
    timeout 20 "$review_dir/$compiler-review" "$mode"
  done
done
(cd "$review_dir/source" && sha256sum -c "$review_dir/inputs.sha256")
# Check live drift separately; a mismatch means these results cover the snapshot.
sha256sum -c "$review_dir/inputs.sha256"
```

For the sanitizer lane use the same Clang command with
`-fsanitize=address,undefined -fno-omit-frame-pointer -g`, a distinct output
name, and the ASAN_OPTIONS above. Exact executed commands, output, final
manifest hash and drift check are in
[status/w42-worker-binding-review.md](status/w42-worker-binding-review.md).
