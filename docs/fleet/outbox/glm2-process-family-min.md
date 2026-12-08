# outbox — glm2-process-family-min (wave 44)

FILES:
- runtime/include/d2r/kernel32_process_min.h — policy contract:
  `d2r_process_min_config` (create-callback / fatal-hook fn pointers, NULL =
  deny / log+continue), parsed command-line + STARTUPINFOA request struct,
  stats, entries/deferred tables, `d2r_register_kernel32_process_min()`.
- runtime/src/kernel32_process_min.c — four stdcall shims, sibling style of
  kernel32_process_adapters.c, registered under the ABI-catalogue widths
  (CreateProcessA 10 dwords, FatalAppExitA 2, FlushInstructionCache 3,
  ReadProcessMemory 5). CreateProcessA: default FALSE + ERROR_ACCESS_DENIED
  after the real SetLastError; injected boot callback may adopt the BOOL
  (TRUE => zeroed PROCESS_INFORMATION, last error untouched). FatalAppExitA:
  settable hook, default stderr log + RETURN (guest continues). FlushInstructionCache:
  genuine no-op TRUE (no guest page is ever writable+executable). ReadProcessMemory:
  self pseudo-handle only, all-or-nothing memmove, ERROR_PARTIAL_COPY otherwise.
  12 deferred names documented with reasons (single ownership / no ABI row /
  no honest model). No traps on policy paths; diagnostics counters.
- tests/glm_wave2/kernel32_process_min_test.c — 174 self-verifying checks
  through the REAL dispatcher (synthetic PE + hand-authored contract table,
  real TEB SetLastError/GetLastError path, stdcall ESP balance proven).
- docs/fleet/PROCESS_MIN.md (68 lines) — contract table, "what process
  means" (there are none), deferred list, boot-lane integration proposal
  (exact diff, NOT applied), honesty notes.
- docs/fleet/status/glm2-process-family-min.md, this outbox.
- Artifacts (gitignored): build/glm2-process-min/{run-44a,run-44b,run-44c,
  run-44d,final}/.

VERIFY:
- gcc + clang standalone, -O0 and -O1, both at -Wall -Wextra -Werror
  (command shape, repository root; full text in the test header):
  `$cc -std=c11 -O1 -g -Wall -Wextra -Werror -Iruntime/include -o $out/$cc
   tests/glm_wave2/kernel32_process_min_test.c runtime/src/kernel32_process_min.c
   runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c
   runtime/src/address_space.c runtime/src/winshim.c -pthread -lm`
  → both compilers, both opt levels:
  "kernel32 process-min: PASS deny-default/adopt/hook policy matrix, real
   SetLastError path, flush TRUE idempotence, self-only ReadProcessMemory,
   W-twin traps unbound (174 checks)" rc=0.
  (The one stderr line "d2r-process-min: FatalAppExitA(action=9): boom" is
  the expected default-hook log emitted by the fatal-default test.)
- ASan+UBSan twins (gcc+clang, -fno-sanitize-recover=all, detect_leaks=1):
  same PASS, rc=0. The sanitizer pass caught a real test-side
  stack-use-after-return (saved `req` string pointers dereferenced after the
  shim returned — the documented callback-scoped contract); fixed in the
  test, module contract unchanged.
- `make poc` → "PASS: recompiled x86 matched expectation", rc=0.
- `make test` → "Ran 24 tests in 54.918s / OK".
- `make runtime` → rc=0, tail "PASS runtime/winshim" (all runtime tests PASS).
- `python3 tools/repo_guard.py tree` → "repo_guard: clean — no Blizzard
  binaries/assets tracked (0 violations)".

STATUS: done. All brief items 1–6 delivered; no boot/gameplay run; no git
writes; production sources untouched (verified: only the six OWNED paths
written).

PROPOSALS (files not owned; exact diffs in docs/fleet/PROCESS_MIN.md):
1. platform/host/game_runtime.{h,c}: append a `process_min` lane —
   `D2R_GAME_LANE_PROCESS_MIN` enum entry (before COUNT; appended, so ledger
   bits stay stable) + `{"process_min", d2r_register_kernel32_process_min}`
   row + `#include "d2r/kernel32_process_min.h"`; link
   runtime/src/kernel32_process_min.c into the runtime adapter lane set
   (Makefile GAME_RUNTIME_ADAPTERS_SRC or the build owner's equivalent).
2. Optional frozen-setup policy: `d2r_process_min_set_config()` with a
   boot-lane create-callback that logs attempted launches (snippet in doc);
   with no config the default deny is already the ADAPTER_DEBT sketch
   ("honest failure first").
3. kernel32_process_adapters.c (owner glm2/boot-lane): once wired, the
   CreateProcessA + ReadProcessMemory rows of
   `d2r_kernel32_process_unavailable()` are stale — reword to defer here.

NEXT: after the boot lane adopts the registration, the acceptance that
matters is dispatcher truth, not the static census: the boot preflight
should show the four names binding with contract-exact widths (the live
census run of 2026-10-08 already counts them BOUND via sibling lanes'
static layers — 314/371 overall, KERNEL32 193/193 — and the census itself
warns "a BOUND name may still trap"; no other runtime/src file registers
these four, verified by grep). Optionally propose that the census tool's
adapter-literal glob also accept kernel32_process_min.c-style registrar
tables so registration-bearing new modules are visible to it by name.
