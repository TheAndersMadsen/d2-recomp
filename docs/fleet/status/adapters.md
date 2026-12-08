# adapters — wave11 completed bounded handoff

Base inspected: 80c922e. Preserved inherited uncommitted work. No git writes,
peer-source edits, extra agents, game boot/rebuild, or metadata modifications.

Status: DONE for the bounded IOCP event-loss fix and inherited batch review.
Broader Win32/Apple correctness is partial; limits are listed below. This agent
is terminal, not waiting for peers.

## Deliverable

Reviewed inherited batch A: NULL-address MEM_COMMIT, directory-already-exists
error 183, non-clobbering destination check in MoveFileA, qualified default
module path and basename lookup, plus raw/thunk tests. Reviewed inherited IOCP
engine and files/sync bindings. Preserved those changes.

Fixed an additional confirmed defect: the progress and cancellation paths
used 64-entry event arrays, silently discarding later signals. Completed
operations now form an allocation-free list for event delivery after unlocking.
Added 160-pending-read cancellation and EOF-completion regressions, including
low-bit packet suppression and caller LastError preservation. Compiled privately
under both GCC and Clang C11 -Wall -Wextra -Werror before publishing.

Updated sync/files documentation and added IOCP.md with socket lifetime rules,
verification scope and known limits. Native socket resolver/cancel signatures
are unchanged. All cross-owner requests/replies are in outbox/adapters.md.

## Verification actually run

Frozen review: `build/adapters-wave11/review-4lw193mt` (R).
Frozen final closure: `build/adapters-wave11/final-taeux8aj` (S).
All compiler jobs were sequential, nice -n 10, with private outputs.

1. `python3 "$S/verify.py"` — 13 adapter lanes, GCC and Clang:
   **26/26 PASS**, exit0 (`results.json`, `verify.log`). Includes Winshim,
   advapi, files/memory/process/sync/text, misc, import smoke, thread cleanup,
   combined files/process, and layout. The earlier R run was 22/26: old
   sync/files fixtures caused four failures. S includes adapter-tests' fixes:
   `kernel32_sync_test: OK (12215 shim calls, 3 workers x 2000 CS iterations)`;
   `files_adapter_test: 277 checks, 0 failures` under both compilers.
2. `nice -n 10 make -C "$S" -j1 CC=gcc BUILD_DIR=build/closure-gcc
   CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Werror'
   test-winshim-semantics test-virtualalloc-reserve test-winshim-layout
   test-threads test-winsock test-owned-adapters` — exit0 (`closure-gcc.log`):
   `winshim semantics: 474 checks, 0 failures`;
   reserve `16810` and `16816 checks, 0 failures`;
   layout `196 checks (7 pinned known deviations), 0 failures, 0 traps`;
   thread cleanup PASS (32 returns, 32 ExitThread, 64 callbacks, 8 cancellations);
   `Owned adapter matrix: 15/15 PASS; tree STABLE; exit 0`.
3. `nice -n 10 make -C "$S" -j1 CC=clang BUILD_DIR=build/closure-clang
   CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Werror' test-winsock` — exit0.
   Both compiler runs: `winsock_test: all checks passed (two processes,
   30 ordinals, exact guest stdcall frames)` (`closure-{gcc,clang}.log`).
4. R: `nice -n 10 make -C "$R" -j1 CC=gcc
   CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Werror'
   test-owned-adapters test-adapter-contracts test-winsock-sanitize` — exit0
   (`closure-final.log`). Matrix 15/15; contract and controls 37+20+13 tests OK;
   native Winsock ASan/UBSan PASS. Raw Winshim separately compiled with
   `gcc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined
   -fno-omit-frame-pointer -Iruntime/include runtime/src/winshim_test.c
   runtime/src/winshim.c runtime/src/address_space.c -pthread` under nice -n 10,
   then run with ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 and
   UBSAN_OPTIONS=halt_on_error=1: `runtime winshim: PASS` (`winshim-san.log`).
5. Negative control: R new test + `build/inherited-winshim.c` built with GCC
   C11/O1/Wall/Wextra/Werror and address_space.c, -pthread. Run exit1:
   `FAIL ...:2377: atomic_load(&g_t_event_hits) == count`;
   `FAIL ...:2398: atomic_load(&g_t_event_hits) == count`;
   `runtime winshim: FAIL (2 check(s))` (`negative-control.log`).
6. `python3 tools/repo_guard.py tree`:
   `repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.
   Owned `git diff --check` exit0.

Snapshot input hashes: S/frozen-sha256.json; S/drift.json reports no snapshot
changes. Live non-document drift at final check: Makefile, tools/check_all.sh,
tools/recomp/run_boot.py, tests/claude_wave4/boot_runner_test.py. No captured
runtime/header or adapter-fixture drift. The snapshot-only verify.py harness
is not a live repository input. R/inherited-sha256.json preserves pre-edit
hashes and R/drift.json records the earlier broader peer drift.

## Limitations and next step

No broad live-tree make poc/test/runtime was run during peer edits. Root must
run the fresh aggregate acceptance gate. No Apple SDK/device, game input,
gameplay, multiplayer session or determinism claim follows from these tests.

Inherited IOCP limits remain: token validation at association, advisory-only
concurrency, completion-packet allocation failure, event reset at submission,
full NTSTATUS mapping, writable-page preflight, port generation protection.
Reset requires quiescent submission and discards pending work. Raw MoveFileA's
existence check is not atomic against external filesystem mutation. Native
thread-stack sizing, pointer/TLS portability and share-mode enforcement remain
open; see IOCP.md and preserved outbox findings. Registry missing-value/default
and case-folding behavior needed no new seeding or metadata ABI guesses.

NEXT: root integrates the atomic adapter package with adapter-tests' two
fixtures, then performs final frozen aggregate checks. The next adapter
correctness task should reserve completion packets before accepting I/O so
allocation failure cannot silently lose an accepted completion; follow with
handle validation and measured Apple thread-stack policy.

## READY TO COMMIT

Group 1 — atomic runtime/documentation package (old A and IOCP changes share
winshim files; do not stage the entire files as an independent old-A-only batch):

- runtime/include/d2r/winshim.h
- runtime/src/winshim.c
- runtime/src/winshim_test.c
- runtime/src/kernel32_files_adapters.c
- runtime/src/kernel32_sync_adapters.c
- tests/claude_wave4/kernel32_memory_test.c
- docs/reversing/adapters/IOCP.md
- docs/reversing/adapters/KERNEL32_FILES.md
- docs/reversing/adapters/KERNEL32_SYNC.md

Dependency, separate owner package: tests/claude_wave4/kernel32_sync_test.c and
 tests/glm_wave1/files_adapter_test.c. Both tested in S; root coordinates staging.
Native Winsock integration depends on net-winsock's package; raw engine tests
also run independently through a socketpair resolver.

Group 2 — handoff records:

- docs/fleet/status/adapters.md
- docs/fleet/outbox/adapters.md

Exact rerun commands (from repository root; these rerun the frozen deliverable,
not later live build changes):

```sh
S=build/adapters-wave11/final-taeux8aj
R=build/adapters-wave11/review-4lw193mt
python3 "$S/verify.py"
nice -n 10 make -C "$S" -j1 CC=gcc BUILD_DIR=build/closure-gcc CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Werror' test-winshim-semantics test-virtualalloc-reserve test-winshim-layout test-threads test-winsock test-owned-adapters
nice -n 10 make -C "$S" -j1 CC=clang BUILD_DIR=build/closure-clang CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Werror' test-winsock
nice -n 10 make -C "$R" -j1 CC=gcc CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Werror' test-adapter-contracts test-winsock-sanitize
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$R/build/winshim-san"
python3 tools/repo_guard.py tree
```
