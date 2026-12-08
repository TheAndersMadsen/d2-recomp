# Worker native-launch rollback ownership — wave 43

The wave-42 diagnostic reproduced a closed group reporting COMPLETE while two
failed-launch mappings remained. This repair retains an already-admitted
failed native launch as a cleanup-only group member until both allocations
are released. CreateThread still returns zero / NOT_ENOUGH_MEMORY and publishes
no handle. Its control block has one group reference, exited=true, and
native_valid=false. The existing barrier therefore retries resources without
joining a nonexistent thread. Successful rollback releases the control block
immediately; successful individual unmaps clear their fields before any retry.
All state publication occurs under the existing shim lock.

INCOMPLETE retains the group, arena and borrowed session lifetime obligation;
end remains BUSY. Registry reset remains refused, and a new group cannot begin.
After recovery, COMPLETE permits end; only then may the host free its session
and arena. Cleanup never calls the borrowed callback. No session destruction or
ownership transfer is introduced. A new unbound group cannot inherit the old
binding, and old generation tokens cannot end or drain it.

Scope is deliberately admitted native-launch failures. The existing rollback
policy for allocation failures before membership and ungrouped failed creation
is unchanged. Persistent ungrouped rollback failures still require whole-arena
teardown; this patch does not promise otherwise. Plain groups (without stop
bindings) receive the same admitted-launch cleanup guarantee. No dispatcher,
certification, activation, game boot, or aggregate build changes are included.
Inherited edits to winshim.c and winshim.h were preserved.

## Focused regression

`tests/astra_wave43/worker_rollback_test.c` uses real winshim, cpu session and
address-space implementations. Linker wrappers inject EAGAIN at pthread_create
and deterministic stack/TEB unmap failures, and count actual native joins.
No group/barrier logic or adapter is substituted. Eight modes cover both
mappings, stack only, TEB only, clean rollback, one transient failure per
mapping, three retained failed launches, a plain group, and standalone legacy
failure. The persistent grouped modes require repeated INCOMPLETE barriers,
BUSY end, reset/rebind refusal, staged recovery, and COMPLETE only after cleanup.
Released addresses are remapped with a sentinel before the next retry; both
wrapper assertions and sentinel checks reject repeat unmaps of released memory.
Every grouped mode verifies zero rollback joins and a fresh cancelled native
worker in a new group after the old session has been destroyed (one real join).
The standalone mode explicitly asserts the inherited retained mappings.

The final regression against the inherited winshim.c fails at line 101:
`d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_INCOMPLETE` (exit 1).
With the repair, all eight modes and the historical review's four ordinary
modes pass on GCC, Clang and Clang ASan/UBSan: 36 mode runs. The historical
`rollback` mode intentionally asserts the old bug and is not a fixed-behavior
test; its source and report remain unchanged. Propose that its owner replace
that assertion or mark it explicitly as an archived diagnostic.

Compilers were run serially at nice 10 on aarch64: GCC 16.1.1 and Clang 22.1.8,
C11 with -Wall -Wextra -Werror. Sanitizers use detect_leaks=1:handle_abort=0;
historical deliberate SIGABRT cases exit before leak reporting. This is focused
fixture evidence, not exhaustive scheduling, TSan, adapter validation, or global
certification. Mutable aggregate targets were not run per task scope.

## Reproduce using only repository sources

Run from the repository root; each compiler and fixture is built serially.
All public headers are copied for self-contained includes; not all are direct
compiled dependencies. A live hash mismatch limits evidence to the snapshot.

```sh
set -eu
mkdir -p build/w43-worker-rollback
run_dir=$(mktemp -d "$PWD/build/w43-worker-rollback/replay-XXXXXXXX")
mkdir -p "$run_dir/source/runtime/src" "$run_dir/source/runtime/include" "$run_dir/source/tests/astra_wave43" "$run_dir/source/tests/astra_wave42"
cp -R runtime/include/d2r "$run_dir/source/runtime/include/"
cp runtime/src/winshim.c runtime/src/cpu.c runtime/src/address_space.c "$run_dir/source/runtime/src/"
cp tests/astra_wave43/worker_rollback_test.c "$run_dir/source/tests/astra_wave43/"
cp tests/astra_wave42/worker_binding_review_test.c "$run_dir/source/tests/astra_wave42/"
(cd "$run_dir/source" && sha256sum runtime/include/d2r/*.h runtime/src/*.c tests/astra_wave4*/*.c) > "$run_dir/inputs.sha256"
for lane in gcc clang sanitizer; do
  compiler=$lane
  extra=''
  if [ "$lane" = sanitizer ]; then
    compiler=clang
    extra='-fsanitize=address,undefined -fno-omit-frame-pointer -g'
  fi
  for fixture in rollback review; do
    if [ "$fixture" = rollback ]; then
      test_file=tests/astra_wave43/worker_rollback_test.c
      modes='both stack teb clean transient multiple plain-group standalone'
    else
      test_file=tests/astra_wave42/worker_binding_review_test.c
      modes='close-cancel resume-stop admission outcomes'
    fi
    nice -n 10 "$compiler" -std=c11 -Wall -Wextra -Werror -pthread $extra \
      -I"$run_dir/source/runtime/include" "$run_dir/source/$test_file" \
      "$run_dir/source/runtime/src/winshim.c" "$run_dir/source/runtime/src/cpu.c" \
      "$run_dir/source/runtime/src/address_space.c" \
      -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm \
      -o "$run_dir/$lane-$fixture"
    for mode in $modes; do
      printf '%s %s: ' "$lane" "$fixture"
      ASAN_OPTIONS=detect_leaks=1:handle_abort=0 nice -n 10 timeout 20 "$run_dir/$lane-$fixture" "$mode"
    done
  done
done
(cd "$run_dir/source" && sha256sum -c "$run_dir/inputs.sha256")
sha256sum -c "$run_dir/inputs.sha256"
python3 tools/repo_guard.py tree
```

Exact executed artifacts, hashes and full output are recorded in
[status/w43-worker-rollback.md](status/w43-worker-rollback.md).
