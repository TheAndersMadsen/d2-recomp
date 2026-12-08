# w37-runtime-thread-adoption

FILES — READY TO COMMIT:

- platform/host/game_runtime.c
- platform/host/game_runtime.h
- tests/astra_wave33/game_runtime_prepare_test.c
- docs/fleet/GAME_RUNTIME_PREPARE.md
- docs/fleet/status/w37-runtime-thread-adoption.md
- outbox/w37-runtime-thread-adoption.md

STATUS: DONE for owned module adoption and authored tests. Product execution and
boot integration remain outside this change. No Winshim edits, git writes,
installation, nested agent, schedule, canonical/global build or Apple changes.
Only authorized source/docs/report files and task-local ignored build evidence
were written. No applicable AGENTS.md exists in these paths or their ancestors.

Prepare binds the real w35 child group before dispatch/configuration mutation.
Retire closes admission and completes native joins/group end before resetting
adapters. BUSY/INCOMPLETE retain all dependencies and both ownership tokens;
RETIRED alone allows caller release then destroy. Group end, native join and
successful retirement are exactly once under repeated calls. Configuration and
all fourteen registrar behaviors remain unchanged. No run/start API or fake
quiescence boolean was introduced.

VERIFY — exact commands, repository-root working directory:

```sh
python3 build/w37-runtime-thread-adoption/verify.py
timeout 25 build/w37-runtime-thread-adoption/verify-p27adph9/gcc
timeout 25 build/w37-runtime-thread-adoption/verify-p27adph9/clang
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 timeout 25 build/w37-runtime-thread-adoption/verify-p27adph9/sanitize
python3 build/w37-runtime-thread-adoption/audit.py build/w37-runtime-thread-adoption/verify-p27adph9
python3 tools/repo_guard.py tree
```

The verifier creates a unique frozen snapshot and runs one nice-10 compiler at
a time. Expanded compiler commands, source/header hashes, build and test logs
are in `build/w37-runtime-thread-adoption/verify-p27adph9/`:
`gcc.command`, `clang.command`, `sanitize.command`, `inputs.json` and
`*.build.log` / `*.test.log`. Compiler working directory is that run's `source/`.
Sanitizer is Clang ASan/UBSan, leak detection enabled, C11 -Wall -Wextra -Werror.
No game archive or derived game bytes are involved. Prior root baseline
`verify-unw0q_yo` is context supplied by the task, not newly executed evidence.

Observed build results:

```text
RUN /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w37-runtime-thread-adoption/verify-p27adph9
gcc compile rc 0
gcc test rc 0
clang compile rc 0
clang test rc 0
DRIFT []
sanitize compile rc 0
sanitize test rc 0
```

Each binary prints:

```text
d2r-user32-adapters: registering USER32.dll!ChangeDisplaySettingsA failed
PASS validation, legacy exclusion, partially installed image rollback
PASS second-seed failure removes imported registry and persistence
PASS all 14 actual registrars fail after partial registration and retire
PASS post-registration cwd mutation rollback
PASS 3 sequential prepare/retire cycles, copied config, input, persistence,
     owner-thread/token exclusion and retry after actual arena release failure
PASS actual group binding refusal, closed-handle child BUSY retention,
     INCOMPLETE cleanup retry, no early unmap/reset, exactly-once join/end
```

The USER32 stderr line is expected injected failure. No compiler warnings or
sanitizer findings. Final comparison before reports: `FINAL DRIFT []` in
`final-drift.json`; handoff audit is recorded separately in `handoff-drift.json`.
All claims are tied to these sealed inputs; future concurrent drift needs a new
freeze, not an assertion that the moving tree remains tested.

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Tests use real CreateThread, CloseHandle and membership functions. Condition
handshakes, including a TLS-destructor signal after real trampoline cleanup,
establish ordering. Two BUSY attempts retain a live closed-handle child; two
INCOMPLETE attempts retain failed stack/TEB cleanup while joining natively only
once. Retry clears the fault and ends once; existing caller-arena release failure
also retains the runtime process token. Wrappers observe begin/end/join and
inject cleanup failures; they do not fabricate membership or barrier results.

Limits: group completion covers admitted children, not the primary execution
thread, nonmember native workers, callbacks or process exit. Host control must
establish those preconditions. Native join can wait for TLS destruction, and a
running child may stay BUSY indefinitely. Adapter reset APIs remain void and
cannot prove resource release. The runtime cannot verify the external caller's
arena-release obligation. No Apple/boot/gameplay/TSan acceptance is claimed.

PROPOSALS: w36buildframe may register the test's four additional linker wrappers
(`d2r_thread_group_begin`, `d2r_thread_group_end`, `pthread_join`, `d2r_mem_unmap`)
and runtime dependency; w36headers may review the extended ledger/phase enum.
No adoption by w36combatreload should bypass primary-thread exit/callback gates.

NEXT: owning reviewers integrate build/header checks, then separately design and
prove the host primary-thread completion boundary before live boot adoption.
