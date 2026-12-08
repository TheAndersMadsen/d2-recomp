# w43-worker-rollback — READY TO COMMIT

STATUS: done. Admitted failed native launches retain cleanup ownership until
all mappings recover; never-created threads are never joined. Inherited edits
preserved. No dispatch edits, git writes, nested agents, installs, schedules,
real boot, or mutable aggregate runs.

FILES (only these six owned deliverables):
- `runtime/src/winshim.c`
- `runtime/include/d2r/winshim.h`
- `tests/astra_wave43/worker_rollback_test.c`
- `docs/fleet/WORKER_ROLLBACK.md`
- `docs/fleet/status/w43-worker-rollback.md`
- `docs/fleet/outbox/w43-worker-rollback.md`

VERIFY: reproduction commands are in ../WORKER_ROLLBACK.md. Exact executed
frozen runner (one nice-10 compiler at a time):

```sh
/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w43-worker-rollback/freeze-bWUyMUHv/verify.sh > /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w43-worker-rollback/freeze-bWUyMUHv/verify.log 2>&1
```

Runner contents:
```sh
#!/bin/sh
set -eu
run_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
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
```

Full output (exit 0):
```text
gcc rollback: PASS both: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
gcc rollback: PASS stack: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
gcc rollback: PASS teb: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
gcc rollback: PASS clean: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
gcc rollback: PASS transient: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
gcc rollback: PASS multiple: failed_launches=3 rollback_joins=0 cleanup=complete; fresh-group-joins=1
gcc rollback: PASS plain-group: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
gcc rollback: PASS standalone: failed_launches=1 rollback_joins=0 cleanup=legacy-arena-teardown
gcc review: PASS close-cancel: copied binding, closed handle retains cleanup retry, one join
gcc review: PASS resume-stop: copied binding, real stop code, zero entry, cleanup retry
gcc review: PASS admission: stop after admission query but before native launch, closed group retains child
gcc review: PASS outcomes: unknown outcome and STOPPED without publication both SIGABRT
clang rollback: PASS both: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
clang rollback: PASS stack: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
clang rollback: PASS teb: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
clang rollback: PASS clean: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
clang rollback: PASS transient: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
clang rollback: PASS multiple: failed_launches=3 rollback_joins=0 cleanup=complete; fresh-group-joins=1
clang rollback: PASS plain-group: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
clang rollback: PASS standalone: failed_launches=1 rollback_joins=0 cleanup=legacy-arena-teardown
clang review: PASS close-cancel: copied binding, closed handle retains cleanup retry, one join
clang review: PASS resume-stop: copied binding, real stop code, zero entry, cleanup retry
clang review: PASS admission: stop after admission query but before native launch, closed group retains child
clang review: PASS outcomes: unknown outcome and STOPPED without publication both SIGABRT
sanitizer rollback: PASS both: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
sanitizer rollback: PASS stack: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
sanitizer rollback: PASS teb: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
sanitizer rollback: PASS clean: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
sanitizer rollback: PASS transient: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
sanitizer rollback: PASS multiple: failed_launches=3 rollback_joins=0 cleanup=complete; fresh-group-joins=1
sanitizer rollback: PASS plain-group: failed_launches=1 rollback_joins=0 cleanup=complete; fresh-group-joins=1
sanitizer rollback: PASS standalone: failed_launches=1 rollback_joins=0 cleanup=legacy-arena-teardown
sanitizer review: PASS close-cancel: copied binding, closed handle retains cleanup retry, one join
sanitizer review: PASS resume-stop: copied binding, real stop code, zero entry, cleanup retry
sanitizer review: PASS admission: stop after admission query but before native launch, closed group retains child
sanitizer review: PASS outcomes: unknown outcome and STOPPED without publication both SIGABRT
```

Negative control used the same final frozen test/cpu/address-space inputs,
GCC command above, substituting build/w43-worker-rollback/inherited-winshim.c
for source/runtime/src/winshim.c and writing the baseline executable.
`nice -n 10 timeout 20 "/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w43-worker-rollback/freeze-bWUyMUHv/baseline" both` output:
```text
FAIL 101: d2r_thread_group_join_barrier(owner) == D2R_THREAD_GROUP_INCOMPLETE
baseline_exit=1 (expected 1)
```
Inherited winshim.c SHA256:
`58d01fa3e51a6007cb38fccfd372fefe60d84435a8430e6635584e52e48b87fc`.

Exact final input manifest: `/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w43-worker-rollback/freeze-bWUyMUHv/inputs.sha256`
SHA256: `298f3f32d03af2b6bd9f2bd86f031b10e64b15707daf1e63f559cbc1fb31c879`.

```sh
run_dir=/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w43-worker-rollback/freeze-bWUyMUHv
(cd "$run_dir/source" && sha256sum -c "$run_dir/inputs.sha256")
sha256sum -c "$run_dir/inputs.sha256"
sha256sum -c build/w43-worker-rollback/historical.sha256
python3 tools/repo_guard.py tree
git diff --check -- runtime/src/winshim.c runtime/include/d2r/winshim.h
```
Results: both frozen and live checks returned exit 0, 49/49 OK each (no drift).
Historical preservation output:
```text
tests/astra_wave42/worker_binding_review_test.c: OK
docs/fleet/WORKER_BINDING_REVIEW.md: OK
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```
Diff whitespace check: exit 0, no output.

Owned compiled input SHA256:
- `runtime/src/winshim.c`: `1dbac3b3545d61051647eb595448c31fa0a335cc82fcbaf8b5837110d9cdbb87`
- `runtime/include/d2r/winshim.h`: `621bd9bddd5fa8f4011669d339bdc29821b8e7b04a4a5ffdcd5699785913c041`
- `tests/astra_wave43/worker_rollback_test.c`: `06a5cd6887a927832a839dc3520b2f8cdf58e6616ec5f2422897098ac6d878bb`

PROPOSALS: historical diagnostic owner should convert/archive its rollback
assertion; root may register this focused fixture in the appropriate lane.
No edits made to historical review, dispatch, Makefile, or aggregate records.

NEXT: root review and independent fault-path verification of this exact frozen
patch before integration. Commit only the owned deliverables above while
preserving inherited changes. No blanket certification claim.
