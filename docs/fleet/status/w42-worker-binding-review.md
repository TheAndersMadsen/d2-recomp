# w42-worker-binding-review status

STATUS: partial integration; focused independent review evidence is available.
One inherited failed-launch cleanup limitation remains for root disposition.
No production adapter, global shutdown, game, or blanket completion claim.

READY TO COMMIT (review artifacts only; root decides integration):
- tests/astra_wave42/worker_binding_review_test.c
- docs/fleet/WORKER_BINDING_REVIEW.md
- docs/fleet/status/w42-worker-binding-review.md
- docs/fleet/outbox/w42-worker-binding-review.md

FILES: only the four files above plus ignored build/w42-worker-binding-review/.
No git writes, nested agents, installs, schedules, boot, or production changes.
Inherited edits preserved. No applicable AGENTS.md found in searched ancestors
or owned subtrees. Focused frozen tests replace the routine global make rule,
as explicitly directed. No aggregate or inherited giant suite rerun.

VERIFY: exact executed commands and output below. All commands ran serially;
compiler invocations use nice 10. For sanitizer executions environment included
ASAN_OPTIONS=detect_leaks=1:handle_abort=0. Deliberate abort children disable core
dumps. The five modes are bounded by timeout 20 and internal alarms.
The `rollback` mode is an expected-current-behavior diagnostic; its exit 0
means the cleanup gap was reproduced, not repaired.

Frozen run: build/w42-worker-binding-review/frozen-7tplvvsz/.
The documentation includes a tracked-source recipe independent of this run.

```text
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/tests/astra_wave42/worker_binding_review_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/address_space.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/gcc-review
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/gcc-review close-cancel
PASS close-cancel: copied binding, closed handle retains cleanup retry, one join
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/gcc-review resume-stop
PASS resume-stop: copied binding, real stop code, zero entry, cleanup retry
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/gcc-review admission
PASS admission: stop after admission query but before native launch, closed group retains child
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/gcc-review outcomes
PASS outcomes: unknown outcome and STOPPED without publication both SIGABRT
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/gcc-review rollback
OBSERVED rollback: barrier_before=0 barrier_after=0 retained_mappings=2 joins=0
FINDING: failed native launch loses group cleanup retry for stack and TEB (inherited policy)
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/tests/astra_wave42/worker_binding_review_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/address_space.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/clang-review
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/clang-review close-cancel
PASS close-cancel: copied binding, closed handle retains cleanup retry, one join
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/clang-review resume-stop
PASS resume-stop: copied binding, real stop code, zero entry, cleanup retry
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/clang-review admission
PASS admission: stop after admission query but before native launch, closed group retains child
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/clang-review outcomes
PASS outcomes: unknown outcome and STOPPED without publication both SIGABRT
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/clang-review rollback
OBSERVED rollback: barrier_before=0 barrier_after=0 retained_mappings=2 joins=0
FINDING: failed native launch loses group cleanup retry for stack and TEB (inherited policy)
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/include -fsanitize=address,undefined -fno-omit-frame-pointer -g /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/tests/astra_wave42/worker_binding_review_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/source/runtime/src/address_space.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/san-review
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/san-review close-cancel
PASS close-cancel: copied binding, closed handle retains cleanup retry, one join
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/san-review resume-stop
PASS resume-stop: copied binding, real stop code, zero entry, cleanup retry
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/san-review admission
PASS admission: stop after admission query but before native launch, closed group retains child
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/san-review outcomes
PASS outcomes: unknown outcome and STOPPED without publication both SIGABRT
timeout 20 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-binding-review/frozen-7tplvvsz/san-review rollback
OBSERVED rollback: barrier_before=0 barrier_after=0 retained_mappings=2 joins=0
FINDING: failed native launch loses group cleanup retry for stack and TEB (inherited policy)
```

Hash/drift verification (executed after promoting the tested file):

```sh
python3 - <<'CHECK_INPUTS'
from pathlib import Path
import hashlib,json
r=Path('build/w42-worker-binding-review/frozen-7tplvvsz')
h=json.loads((r/'inputs.json').read_text())
frozen=[p for p,v in h.items() if hashlib.sha256((r/'source'/p).read_bytes()).hexdigest()!=v]
drift=[p for p,v in h.items() if hashlib.sha256(Path(p).read_bytes()).hexdigest()!=v]
print(f'Frozen inputs: {len(h)}; frozen integrity failures: {frozen}; live drift: {drift}')
print('Manifest SHA256:',hashlib.sha256((r/'inputs.json').read_bytes()).hexdigest())
assert not frozen and not drift
CHECK_INPUTS
```

```text
Frozen inputs: 48; frozen integrity failures: []; live drift: []
Manifest SHA256: 235888d8f9f206433a591d43c8dd95c8d1370ff90f4e177f2666eac064a21ac6
runtime/src/winshim.c 58d01fa3e51a6007cb38fccfd372fefe60d84435a8430e6635584e52e48b87fc
runtime/include/d2r/winshim.h 8be41f706385151938dea94bee3fec4000a4fe7e9e755f0147b5ceb09280caed
tests/astra_wave42/worker_binding_review_test.c 2d7b7578702c55c679a08348adeab5790968b559f191c404eb4b31f64d167a2f
```

PROPOSALS: retain retry authority for failed-launch stack/TEB rollback when
unmap persistently fails; distinguish this inherited limitation from worker
join guarantees. See own outbox for exact location, evidence and fix shape.

NEXT: root disposition of the failed-launch limitation; dispatch owner
continues its separately tested production adapter integration. After a core
fix, invert rollback expectations to INCOMPLETE/recovery/zero retained mappings.

Additional executed checks:

```sh
git diff --check -- tests/astra_wave42/worker_binding_review_test.c docs/fleet/WORKER_BINDING_REVIEW.md docs/fleet/status/w42-worker-binding-review.md docs/fleet/outbox/w42-worker-binding-review.md
python3 tools/repo_guard.py tree
```

Diff check exit 0, no diagnostics. Guard exit 0:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

An explicit whitespace scan of these four new files also found zero trailing
whitespace (git diff does not inspect untracked file contents).
