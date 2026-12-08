# w42-worker-dispatch

STATUS: done for the owned production opt-in adapter. Host activation and import
audit remain root integration work. READY TO COMMIT (root reviews inherited edits):

- runtime/src/dispatch.c
- runtime/include/d2r/dispatch.h
- tests/astra_wave42/worker_dispatch_test.c
- docs/fleet/WORKER_DISPATCH.md
- docs/fleet/status/w42-worker-dispatch.md
- outbox/w42-worker-dispatch.md

Production API: `d2r_dispatch_worker_binding(session, &binding)`; caller explicitly
passes the result to `d2r_thread_group_begin_stop`. Actual CPU binding, explicit
RETURNED/STOPPED, boundary restoration, CPU unbind/free and atomic exit-code query
are in dispatch.c. Winshim owns TEB restoration. No global CreateThread certificate,
real game entry/retranslation, macOS/iOS release claim or host activation.

Inherited dispatch text preserved: both files have insertion-only differences
against `build/w42-worker-dispatch/before-ysw_va__/`; cold-cache recheck and legacy
hook unchanged. No edits outside owned files and ignored worker build outputs;
no git writes, installs, nested agents, schedules or aggregate builds. User's
focused-verification override applied. Winshim was read-only.

VERIFY (exit 0):

```sh
python3 build/w42-worker-dispatch/verify.py
```

Accepted frozen run: `build/w42-worker-dispatch/verified-z4xunvej/`.
53 SHA256 input hashes in inputs.json. Frozen integrity 53/53; live drift [].
One nice-10 compiler at a time. 21 worker executions (seven modes each GCC,
Clang, ASan/UBSan), eight membership executions, two dispatch executions and two
standalone winshim executions passed. ASAN_OPTIONS=detect_leaks=1 for sanitizer
runs. Full portable-from-repo reproduction driver is embedded in
`docs/fleet/WORKER_DISPATCH.md`; ignored verify.py is only a convenience.

Exact executed commands (san-worker runs additionally set ASAN_OPTIONS above):

```sh
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/tests/astra_wave42/worker_dispatch_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -Wl,--wrap=d2r_cpu_bind_session,--wrap=free -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-worker
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-worker return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-worker host
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-worker child
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-worker retry
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-worker legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-worker suspended
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-worker entryrace
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/tests/astra_wave35/thread_membership_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-membership
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-membership return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-membership exit
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-membership cleanup
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-membership close
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-dispatch
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-dispatch
nice -n 10 gcc -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/gcc-legacy
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/tests/astra_wave42/worker_dispatch_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -Wl,--wrap=d2r_cpu_bind_session,--wrap=free -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-worker
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-worker return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-worker host
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-worker child
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-worker retry
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-worker legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-worker suspended
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-worker entryrace
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/tests/astra_wave35/thread_membership_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-membership
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-membership return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-membership exit
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-membership cleanup
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-membership close
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-dispatch
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-dispatch
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c -lm -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/clang-legacy
nice -n 10 clang -std=c11 -Wall -Wextra -Werror -pthread -I/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/include -fsanitize=address,undefined -fno-omit-frame-pointer -g /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/tests/astra_wave42/worker_dispatch_test.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/address_space.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/winshim.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/cpu.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/pe_image.c /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/source/runtime/src/dispatch.c -Wl,--wrap=pthread_create,--wrap=pthread_join,--wrap=d2r_mem_unmap -lm -Wl,--wrap=d2r_cpu_bind_session,--wrap=free -o /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/san-worker
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/san-worker return
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/san-worker host
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/san-worker child
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/san-worker retry
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/san-worker legacy
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/san-worker suspended
timeout 30 /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w42-worker-dispatch/verified-z4xunvej/san-worker entryrace
```

Actual output in command order:

```text
PASS return: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS host: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS child: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (60 admitted, 4 rejected)
PASS retry: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS legacy: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS suspended: stop before guest admission, zero guest entries, exact CPU cleanup
PASS entryrace: stop before guest admission, zero guest entries, exact CPU cleanup
PASS: return retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: exit retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: cleanup retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: close retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (63 admitted, 1 rejected)
  (expected) trap: import KERNEL32.dll!Sleep (thunk 0xfff00020) has no registered shim; called from f_00401400
  (expected) trap: unresolved control transfer to 0x00401234 (f_00401200+0x34, not an entry) from 0x00401004 (f_00401000+0x4, not an entry)
  (expected) trap: guest call to f_00401500 returned with EIP 0x00000001 (stack imbalance)
  (expected) trap: import WS2_32.dll!#9 (thunk 0xfff00040) has an unverified calling convention (contract unknown); called from f_00401300
  (expected) trap: import KERNEL32.dll!MulDiv (thunk 0xfff00010) contract is stdcall/12 bytes but the shim is registered stdcall/2 dwords; called from 0x00401010 (f_00401000+0x10, not an entry)
runtime dispatch: PASS
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS return: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS host: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (63 admitted, 1 rejected)
PASS child: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS retry: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS legacy: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS suspended: stop before guest admission, zero guest entries, exact CPU cleanup
PASS entryrace: stop before guest admission, zero guest entries, exact CPU cleanup
PASS: return retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: exit retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (63 admitted, 1 rejected)
PASS: cleanup retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
PASS: close retained close/finish, native TLS join, cleanup retry, self/concurrent barrier; 64 admission races (64 admitted, 0 rejected)
  (expected) trap: import KERNEL32.dll!Sleep (thunk 0xfff00020) has no registered shim; called from f_00401400
  (expected) trap: unresolved control transfer to 0x00401234 (f_00401200+0x34, not an entry) from 0x00401004 (f_00401000+0x4, not an entry)
  (expected) trap: guest call to f_00401500 returned with EIP 0x00000001 (stack imbalance)
  (expected) trap: import WS2_32.dll!#9 (thunk 0xfff00040) has an unverified calling convention (contract unknown); called from f_00401300
  (expected) trap: import KERNEL32.dll!MulDiv (thunk 0xfff00010) contract is stdcall/12 bytes but the shim is registered stdcall/2 dwords; called from 0x00401010 (f_00401000+0x10, not an entry)
runtime dispatch: PASS
d2r: UnhandledExceptionFilter hit at 00001234
runtime winshim: PASS
PASS return: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (12 admitted, 52 rejected)
PASS host: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (20 admitted, 44 rejected)
PASS child: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (37 admitted, 27 rejected)
PASS retry: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (42 admitted, 22 rejected)
PASS legacy: real workers, CPU/TEB cleanup, stop binding, retry; 64 races (64 admitted, 0 rejected)
PASS suspended: stop before guest admission, zero guest entries, exact CPU cleanup
PASS entryrace: stop before guest admission, zero guest entries, exact CPU cleanup
Frozen inputs: 53 live drift: []
```

Additional checks, exit 0:

```sh
git diff --check -- runtime/src/dispatch.c runtime/include/d2r/dispatch.h tests/astra_wave42/worker_dispatch_test.c docs/fleet/WORKER_DISPATCH.md docs/fleet/status/w42-worker-dispatch.md outbox/w42-worker-dispatch.md
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Earlier exploratory run verified-gn9bl3vm had an incorrect verification link line
for the existing unity-build dispatch_test.c (duplicate CPU/PE/TEB definitions).
Corrected the command to dispatch_test.c + dispatch.c + address_space.c; no
production workaround. A second exploratory matrix passed before final defensive
return-after-trap checks and invalid-context assertions were added and reverified
in the accepted run above.

PROPOSALS: w40-focused-registration may register the source-only fixture using
its exact wrap flags; root/session owner must choose the production binding and
retain session/arena/dispatch dependencies through barrier COMPLETE and group_end.
The early Linux gameplay frozen closure remains separate and unchanged.

NEXT: root review and explicit host session integration; do not infer import
certification or real-game activation from authored-target worker proof.
