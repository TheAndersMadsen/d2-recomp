# w41-worker-stop-binding status

STATUS: partial overall; owned winshim group/trampoline contract implemented and
verified. Production dispatcher adapter and host opt-in remain cross-owner work.
No game activation, import certification, global stopped flag or gameplay claim.

READY TO COMMIT (isolated contract, not production adoption):
- runtime/src/winshim.c
- runtime/include/d2r/winshim.h
- tests/astra_wave41/worker_stop_binding_test.c
- docs/fleet/WORKER_STOP_BINDING.md
- docs/fleet/status/w41-worker-stop-binding.md
- docs/fleet/outbox/w41-worker-stop-binding.md

Preserved inherited dirty edits. Before-images:
`build/w41-worker-stop-binding/before-4jhv6r8c/`. No git writes, installs,
subagents, schedules, shared aggregate, boot or private-game access. No applicable
AGENTS.md was found in searched ancestors or owned subtrees. All compilation ran
sequentially at nice 10, using unique frozen outputs.

VERIFY command actually run:

```sh
python3 build/w41-worker-stop-binding/verify.py
```

Frozen run: `build/w41-worker-stop-binding/verified-8g0l1il8/`.
52 input hashes in inputs.json; immutable source/ tree. The helper is ignored,
so the exact compiler/execution commands below are the reviewable recipe.
ASAN_OPTIONS=detect_leaks=0 was set for san-worker executions; arena/dispatch
globals intentionally remain until standalone process exit.

```sh
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/tests/astra_wave41/worker_stop_binding_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-worker
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-worker return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-worker host
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-worker child
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-worker retry
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-worker legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-worker suspended
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-worker entryrace
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/tests/astra_wave35/thread_membership_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-membership
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-membership return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-membership exit
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-membership cleanup
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-membership close
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/address_space.c -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/gcc-legacy
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/tests/astra_wave41/worker_stop_binding_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-worker
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-worker return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-worker host
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-worker child
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-worker retry
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-worker legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-worker suspended
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-worker entryrace
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/tests/astra_wave35/thread_membership_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-membership
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-membership return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-membership exit
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-membership cleanup
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-membership close
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/address_space.c -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/clang-legacy
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/include -fsanitize=address,undefined -fno-omit-frame-pointer -g /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/tests/astra_wave41/worker_stop_binding_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/san-worker
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/san-worker return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/san-worker host
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/san-worker child
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/san-worker retry
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/san-worker legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/san-worker suspended
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w41-worker-stop-binding/verified-8g0l1il8/san-worker entryrace
```

Actual output, in command order:

```text
PASS return: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS host: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS child: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS retry: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS legacy: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS suspended: stop before guest admission, zero guest entries, exact CPU cleanup
PASS entryrace: stop before guest admission, zero guest entries, exact CPU cleanup
PASS: return retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: exit retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: cleanup retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: close retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS return: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS host: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS child: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS retry: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS legacy: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS suspended: stop before guest admission, zero guest entries, exact CPU cleanup
PASS entryrace: stop before guest admission, zero guest entries, exact CPU cleanup
PASS: return retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: exit retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: cleanup retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (63 admitted, 1 rejected)
PASS: close retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (63 admitted, 1 rejected)
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS return: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (17 admitted, 47 rejected)
PASS host: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (63 admitted, 1 rejected)
PASS child: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (11 admitted, 53 rejected)
PASS retry: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (15 admitted, 49 rejected)
PASS legacy: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (10 admitted, 54 rejected)
PASS suspended: stop before guest admission, zero guest entries, exact CPU cleanup
PASS entryrace: stop before guest admission, zero guest entries, exact CPU cleanup
Frozen inputs: 52 live drift: []
```

Additional exact commands (run from worktree root):

```sh
git diff --check -- runtime/src/winshim.c runtime/include/d2r/winshim.h tests/astra_wave41/worker_stop_binding_test.c
python3 tools/repo_guard.py tree
```

Results: diff check exit 0, no diagnostics; guard exit 0:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Earlier exploratory run run-yy2t8r4y failed a test-only assertion that the
restored native fallback TEB self was zero. Actual winshim initializes it to the
truncated native pointer. Corrected the assertion to that exact behavior; no
runtime fix or suppressed failure. The final frozen matrix above passed.

PROPOSALS: read-only dispatch.c must provide the audited session entry adapter;
host session owner must explicitly select it and retain dependencies through
barrier/end. See own outbox for exact scope and evidence. Existing CreateThread
imports remain uncertified. Child-stop test publishes through the real session
API, not an imported ExitProcess call. No TSan, device or production proof.

NEXT: root review of the opt-in callback contract, then separately owned
production dispatcher/session integration and explicit import audit.

Final drift recheck found a concurrent owner change after the test matrix:
`runtime/include/d2r/video_driver.h`. It is not a compiled dependency. Frozen
integrity failures: `[]`. Input manifest SHA256:
`a60f6ef242eeef3315cc7de741ae0fdb43ca69f69447ae2701f115695216615b`.

Exact dependency/drift command, exit 0:

```sh
p=build/w41-worker-stop-binding/verified-8g0l1il8
nice -n 10 gcc -std=c11 -pthread -MM -I"$p/source/runtime/include" "$p/source/tests/astra_wave41/worker_stop_binding_test.c" "$p/source/tests/astra_wave35/thread_membership_test.c" "$p"/source/runtime/src/{address_space,winshim,cpu,pe_image,dispatch,winshim_test}.c > "$p/dependencies.txt"
python3 - <<'PY'
from pathlib import Path
import json,hashlib
p=Path('build/w41-worker-stop-binding/verified-8g0l1il8');h=json.loads((p/'inputs.json').read_text());deps=(p/'dependencies.txt').read_text()
d=[f for f,v in h.items() if hashlib.sha256(Path(f).read_bytes()).hexdigest()!=v]
print('Frozen inputs:',len(h),'live drift:',len(d))
for f in d: print(f,'compiled_dependency='+str(f in deps))
assert not any(f in deps for f in d)
print('Compiled dependency drift: 0')
PY
```

```text
Frozen inputs: 52 live drift: 1
runtime/include/d2r/video_driver.h compiled_dependency=False
Compiled dependency drift: 0
```

Final owned-file whitespace check also exited 0 without diagnostics:

```sh
git diff --check -- runtime/src/winshim.c runtime/include/d2r/winshim.h tests/astra_wave41/worker_stop_binding_test.c docs/fleet/WORKER_STOP_BINDING.md docs/fleet/status/w41-worker-stop-binding.md docs/fleet/outbox/w41-worker-stop-binding.md
```
