# adapter-tests — status (wave 11, glm)

Current task: DONE — stale sync/files registration-table expectations repaired,
bounds-checked, and verified (normal + ASan/UBSan, GCC + Clang, frozen snapshot).

## What was done

build-steward outbox 2026-10-07T16:22Z reported both owned tests failing after
the (inherited, uncommitted) sync-lane additions of CreateIoCompletionPort and
GetQueuedCompletionStatus to `runtime/src/kernel32_sync_adapters.c` k_table
(27 → 29 rows). Reproduced against a frozen private snapshot, then fixed the
expectations in the two owned test files only:

- `tests/claude_wave4/kernel32_sync_test.c`
  - `k_contracts`: added the two rows after `Sleep` (registration-table order):
    CreateIoCompletionPort 16 stack bytes, GetQueuedCompletionStatus 20 — both
    transcribed from `metadata/win32-import-contracts.json` (status=verified,
    stdcall, evidence sdk:ioapiset.h, 4/5 parameters), NOT copied from the
    implementation dump. A three-way dump comparison (runtime table ↔ catalogue
    ↔ expectations) shows 0 mismatches over all 29 sync rows and all 14 files
    bindings.
  - Count checks now derive from the authored table with an explicit literal:
    `CHECK(n_expected == 29)`, `CHECK(nt == n_expected)`,
    `CHECK(d2r_register_kernel32_sync() == (int)n_expected)`.
  - Positional loop now iterates `min(nt, n_expected)` rows — a count mismatch
    fails loudly but can never index past `k_contracts` (the old code recorded
    the failed bound CHECK and then read `k_contracts[27..28]` out of bounds →
    segfault, matching build-steward's log).
  - Idempotent-registration count in section 10 uses the same table-derived
    count. All previous assertions preserved (positional order, stdcall conv,
    nargs*4==stack_bytes, no-CloseHandle-in-sync-lane, unknown-ABI refusal via
    `expect_increment_trap` with D2R_CONTRACT_UNKNOWN).
- `tests/glm_wave1/files_adapter_test.c`
  - `expected[]` in `test_registration_combined`: added
    {"CreateIoCompletionPort", 4} and {"GetQueuedCompletionStatus", 5} after
    `Sleep`; literal sanity count 27 → 29. Its loop was already bounds-safe by
    construction (per-expected-row search bounded by `ns`; count check catches
    extras/missing). Files-lane expectations (14 bindings) unchanged — still
    match the runtime table and catalogue exactly.

No runtime file was touched; semantics of the new rows agree with the verified
catalogue, so nothing to escalate to adapters (astra).

## Negative proof (bounds fix works)

Private perturbed copies of the runtime source (ignored dir only):
- k_table + 1 appended row (30): clean `FAIL` on the three count checks,
  exit 1, no segfault — the old direction that crashed.
- k_table + 1 row inserted after Sleep: clean `FAIL`s on count AND positional
  name/arity checks (15 FAIL lines), exit 1, no segfault.

## Verification (frozen snapshot: build/adapter-tests-wave11/20261007T-adatest1)

50 dependency files (7 runtime .c + 38 headers + tests + catalogue JSON) copied
and hashed at freeze time; re-hashed after all runs: **no drift**.

All commands run from repo root with `nice -n 10`, one compile at a time:

    RUN=build/adapter-tests-wave11/20261007T-adatest1
    # sync lane (x = gcc|clang): PASS each
    $x -std=c11 -O0 -g -Wall -Wextra -Werror -fno-strict-aliasing \
      -I$RUN/frozen/runtime/include -o $RUN/out/sync_${x}_o0 \
      tests/claude_wave4/kernel32_sync_test.c $RUN/frozen/runtime/src/kernel32_sync_adapters.c \
      $RUN/frozen/runtime/src/winshim.c $RUN/frozen/runtime/src/dispatch.c \
      $RUN/frozen/runtime/src/cpu.c $RUN/frozen/runtime/src/pe_image.c \
      $RUN/frozen/runtime/src/address_space.c -pthread -lm && $RUN/out/sync_${x}_o0
    # files lane (x = gcc|clang): PASS each
    ... same recipe with tests/glm_wave1/files_adapter_test.c +
      kernel32_files_adapters.c first, sandbox arg $RUN/out/files_fixtures_${x}
    # sanitizers: -O1 -fno-omit-frame-pointer -fsanitize=address,undefined
    #   -fno-sanitize-recover=all, ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
    #   UBSAN_OPTIONS=halt_on_error=1 → all 4 PASS

Real outputs:
- sync gcc/clang -O0: `kernel32_sync_test: OK (12215 shim calls, 3 workers x 2000 CS iterations)` exit 0 (both)
- files gcc/clang -O0: `files_adapter_test: 277 checks, 0 failures` exit 0 (both)
- sync gcc/clang ASan+UBSan: same OK line, exit 0
- files gcc/clang ASan+UBSan: `277 checks, 0 failures`, exit 0
- pre-edit reproduction: sync FAIL lines 362-368 then `Segmentation fault (core dumped)`; files `FAIL ...:278`, exit 1
- catalogue three-way check (frozen JSON): sync-table mismatches=0, files-bindings mismatches=0
- `python3 tools/repo_guard.py tree` → clean

## READY TO COMMIT

Files (complete and green as verified above):
- tests/claude_wave4/kernel32_sync_test.c
- tests/glm_wave1/files_adapter_test.c
- docs/fleet/status/adapter-tests.md
- docs/fleet/outbox/adapter-tests.md

Commands for the orchestrator to re-run (live tree, build-steward's runner or):
    make test-kernel32-sync test-kernel32-files
    make test-kernel32-sync-sanitize test-kernel32-files-sanitize
    # (CC=clang for the clang lane), plus python3 tools/repo_guard.py tree

Limitations (honest):
- Verified against the frozen uncommitted runtime snapshot (hashes recorded,
  no drift during the run); if adapters lands further k_table changes before
  integration, the count checks will fail loudly by design — update
  expectations only from the verified catalogue, not the dump.
- The two new IOCP rows are exercised as registration-table facts only; their
  runtime behaviour is covered by winshim_test.c (adapters' lane), not here.
- No claim about Apple device execution; Linux aarch64 host only.

Next concrete step: none for this agent — build-steward's aggregate blocker
"stale sync/files table expectations" is cleared from the test side; remaining
known global blocker is the GCC O1 mixer maybe-uninitialized (media-maintenance).
