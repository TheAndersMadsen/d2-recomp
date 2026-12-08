# glm2-process-family-min — wave 44

State: **DONE** (2026-10-08). Minimal HONEST semantics for the KERNEL32
process-family debt (ADAPTER_DEBT top-10 #8/#9/#10 + FatalAppExitA) in a
self-contained NEW module. No boot, no git writes, production sources
read-only (wiring = proposals).

## Delivered

- `runtime/include/d2r/kernel32_process_min.h` — the policy contract:
  `d2r_process_min_config` (create-callback + fatal-hook function pointers,
  default NULL = deny / log-and-continue), request struct with parsed
  command line + STARTUPINFOA summary, stats struct, entries/deferred
  tables, registration function. All contracts cite the ABI catalogue
  (CreateProcessA stdcall/40, FatalAppExitA /8, FlushInstructionCache /12,
  ReadProcessMemory /20).
- `runtime/src/kernel32_process_min.c` — four shims:
  CreateProcessA (deny by default, ERROR_ACCESS_DENIED after the real
  SetLastError; injected callback may adopt TRUE with a zeroed
  PROCESS_INFORMATION), FatalAppExitA (hook; default stderr log + continue),
  FlushInstructionCache (true no-op TRUE — no guest page is ever
  writable+executable), ReadProcessMemory (self pseudo-handle only, bounded
  memmove in the arena, ERROR_PARTIAL_COPY on inaccessible ranges).
  Diagnostics counters; no traps on policy paths.
- `tests/glm_wave2/kernel32_process_min_test.c` — 174 self-verifying
  checks through the REAL dispatcher (synthetic PE + contract table):
  policy matrix (deny default / adopt TRUE / adopt FALSE / guards /
  truncation flag), error codes via the real TEB SetLastError/GetLastError
  path, FatalAppExit hook ordering + default continuity, flush TRUE +
  idempotence + args-ignored, ReadProcessMemory handle/copy/overlap/
  read-only/zero/partial-copy matrix, CreateProcessW still traps unbound,
  reset restores defaults. Kernel32-adapter-lane link set: test +
  kernel32_process_min.c + dispatch.c + cpu.c + pe_image.c +
  address_space.c + winshim.c.
- `docs/fleet/PROCESS_MIN.md` (68 lines) — per-function contract table,
  what "process" means here (there are none), deferred names with reasons,
  boot-lane integration proposal (exact diff, not applied), honesty notes.

## Verify (real runs, 2026-10-08)

- gcc + clang, -O0 and -O1, `-Wall -Wextra -Werror`: all four builds
  `PASS ... (174 checks)`, rc=0 (exact commands in the test header and
  outbox).
- ASan+UBSan (`-fsanitize=address,undefined -fno-sanitize-recover=all`,
  detect_leaks=1): PASS both compilers — after fixing a test-side
  use-after-return the sanitizer caught (callback req is only valid during
  the callback; documented contract).
- `make poc test runtime` tail green (see outbox).
- `python3 tools/repo_guard.py tree` clean.

## Notes for the orchestrator

- Wiring is PROPOSAL-only: add `{"process_min", d2r_register_kernel32_process_min}`
  to the `lanes[]` table in platform/host/game_runtime.c (+ enum entry +
  include + link) — exact diff in docs/fleet/PROCESS_MIN.md.
- Once wired, two gap rows in kernel32_process_adapters.c's
  `d2r_kernel32_process_unavailable()` (CreateProcessA, ReadProcessMemory)
  go stale — follow-up proposal for that lane's owner.
- Single ownership honored: GetCurrentProcess/Id, TerminateProcess,
  GetExitCodeProcess (kernel32_process lane) and IsDebuggerPresent
  (kernel32_boot lane) are NOT registered here; the deferred table states why.
