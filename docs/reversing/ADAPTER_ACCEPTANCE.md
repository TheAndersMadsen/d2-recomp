# Adapter-lane acceptance audit

Status: adapter-integrator review and focused verification completed,
2026-10-07; full integration remains pending peer work. Independent auditor for the
guest-import adapter lanes. It is **not** evidence of CRT→menu, of complete
game boot, or of 1.14d behavior; those remain external criteria for the
original game (see "Scope").

Owned files: `tools/recomp/test_adapter_contracts.py`, this document, and
`tests/claude_wave4/adapter_acceptance_fixtures/**`. The auditor reads, but
never edits, the adapters, `dispatch.c`, the Makefile or the catalogue.

## Commands

```sh
# 37 hermetic tests (36 retained + shared-build-root guard), including three dispatcher mutations
python3 tools/recomp/test_adapter_contracts.py

# Separate protocol/replay regression controls (synthetic source only)
python3 tests/claude_wave4/adapter_acceptance_fixtures/protocol_controls/check_protocol.py

# Separate inventory loss/count/owner controls (synthetic source + bounded boot lane)
python3 tests/claude_wave4/adapter_acceptance_fixtures/inventory_controls/check_inventory.py

# audit what is actually in the tree (runtime/src + platform); exit 1 on defects
python3 tools/recomp/test_adapter_contracts.py audit
python3 tools/recomp/test_adapter_contracts.py audit --strict-pending   # PENDING lanes also fail
python3 tools/recomp/test_adapter_contracts.py audit --source-root some/dir --json
```

Private artifacts (generated harness, synthetic PEs, `report.json`) go under
`build/claude-wave4/adapter_acceptance/` (`selftest/<fixture>/`, `live/`).
`D2R_ADAPTER_ACCEPTANCE_OUT` overrides the default; `confined()` requires
all destinations to resolve inside `build/`. Each run wipes its output
directory (`live/` or `selftest/<fixture>/`); keep your own captures elsewhere. Needs `cc` and `pthread`; if no
compiler is found nothing is executed and the result is a defect, not a skip.

Not wired into `make test`: root decides (takes ~16 s because it compiles a
harness per fixture). Proposed line: `$(PYTHON) tools/recomp/test_adapter_contracts.py`.

## Lanes and PENDING

The registration functions are
`d2r_register_kernel32_{memory,process,files,sync,text,boot}` and
`d2r_register_{advapi,user32,gdi32,misc,audio_stubs,socket_stubs}`.
A lane counts only if a real, non-`static`, `(void)`-taking **definition** is
found (comments and `extern` declarations are ignored). A missing lane is
`PENDING` and is never PASS; `--strict-pending` turns it into a failure. A lane
that exists but cannot be driven (parameters, `static`) or does not build is
`FAIL`, never skipped. The headers/bodies of winshim (`d2r_HeapAlloc`, …) are
C functions, not registered x86 ABI coverage; the coverage report keeps those
tiers apart.

## What is checked

The harness links the real `dispatch.c`, `cpu.c`, `address_space.c`,
`pe_image.c`, `winshim.c` plus the adapter sources with
`-Wl,--wrap=d2r_register_shim -Wl,--wrap=d2r_register_shim_ordinal`, so every
registration an adapter performs is recorded before it is forwarded. Nothing is
inferred from names, tables or headers. Each lane function runs twice (fresh
registry each time). A completed lane registering zero entries remains
`LANE_EMPTY`: there is no approved empty-lane acceptance contract. Missing
modules remain PENDING, nonzero under `--strict-pending`.

Each subprocess must finish with the versioned `DONE` marker for its mode:
version 2 for inventory, version 1 for the other modes. Inventory emits one
`INVENTORY_LANE` completion/count row for every expected inventory lane,
including lanes declaring zero entries. Before dictionary conversion or
semantic analysis, the auditor requires the full ordered lane matrix,
reconciles each count with its emitted declarations, and rejects unexpected
owners and duplicate declaration identities (DLL names case-folded). A final
marker alone cannot establish completeness. Counts concern emitted header/table
inventory facts, independently of registered ABI counts. Fully emitted inventory
omissions still produce `REGISTERED_NOT_DECLARED` / `INVENTORY_EMPTY` warnings;
output loss, duplication and unexpected ownership produce `HARNESS_PROTOCOL`
defects. This is ordinary protocol consistency, not authentication against a
malicious harness.
The auditor validates record shapes, numeric fields and statuses before using
results; requires the exact ordered lane/pass matrix; reconciles registration
counts; and requires one probe per generated import, the concurrent result
with 4 × 25 calls per successful probe, every scheduled layout result, and
the 4-thread/10000-call isolation result. Exit 0 alone is not evidence.
Replay compares ordered registrations including multiplicity, lane, DLL, name,
ordinal kind/value, convention, arity, late/rejection flags and shim body
pointer. Both passes run in one process, so pointer identity is comparable.
An empty second pass is compared unconditionally in the harness audit.
The pure registration analyzer also supports single-pass callers; the harness
explicitly requests the two-pass contract.

| Code | Severity | Meaning |
|---|---|---|
| `DUP_BINDING_SAME_LANE` / `_CROSS_LANE` | defect | same DLL!name (DLL case-folded) registered more than once; the dispatcher silently lets the last win, so the winner depends on lane call order. Notes whether bodies are identical. |
| `NARGS_MISMATCH`, `CONV_MISMATCH`, `CDECL_FIXED_ARGS`, `UNBINDABLE_NO_STACK_BYTES` | defect | mirror of `dispatch.c contract_pop()` plus: cdecl-variadic must register exactly the fixed leading dwords (`wsprintfA` = 2). stdcall nargs×4 must equal catalogue `stack_bytes` (`PtInRect` = **3** dwords: `RECT*` + by-value 8-byte `POINT`). |
| `UNBINDABLE_UNKNOWN_CONV` | defect | registering an import whose convention is `unknown` (for example DSOUND ordinal 1; verified WS2_32 ordinal 9 is a positive control) is a guess; the dispatcher traps at bind. |
| `ANCHOR_REG_MISMATCH`, `ANCHOR_CATALOGUE_CONFLICT` | defect | ~175 independently authored (docs-derived) signatures, **not read from the catalogue**: 128 overlap the catalogue and all agree today. Guards both the adapters and the catalogue. |
| `NEAR_MISS_NAME`, `BAD_DLL_NAME` | defect | registered spelling can never equal a PE import (case, typo ≤2 edits, missing `.dll`); the real import would stay unbound. |
| `UNKNOWN_IMPORT`, `PARTIAL_CONTRACT`, `LANE_DLL` | warn | not an observed import / contract only `partial` / lane binds a DLL outside its remit. |
| `REG_REJECTED`, `REG_LATE`, `REG_UNSTABLE`, `LANE_FAILED`, `LANE_EMPTY`, `LANE_SPAWNED_THREAD`, `LANE_SIGNATURE` | defect | frozen-setup hygiene: refused by the registry, registered from a shim body/other thread while guest code ran, replay after `d2r_shim_reset` differs, negative return, registers nothing, registration starts a thread, cannot be driven. |
| `DECLARED_NOT_REGISTERED`, `DECLARED_NARGS_DIFFER` (defect), `REGISTERED_NOT_DECLARED`, `INVENTORY_UNCHECKED` (warn) | | each lane's own exported inventory table (`d2r_*_table/entries/bindings/inventory/…`, glue in `INVENTORY`) is compared with what it actually registers. |
| `PROBE_TRAP`, `PROBE_MISMATCH` | defect | every registered import with a catalogue contract is driven through the **real dispatcher** from a synthetic PE (own writer, re-parsed with `pe.py`) with canary stack words: args seen == args pushed, EAX, EIP == return address, ESP after == entry + 4 + (stdcall `stack_bytes` \| cdecl **0**), `d2r_shim_arg()` over-read, `d2r_current_cpu() == c`. Probes replace the bodies, so nothing has side effects. |
| `CONCURRENT_FAIL` | defect | the same imports from 4 native threads (own cpu + stack), cold binding cache, 25 rounds each, decorrelated order. |
| `OUT_LAYOUT` | defect | guest-pointer out layouts with the real bodies (35 cases, run once per lane with only that lane registered, so a later duplicate cannot hide a defective body): each guest buffer is placed twice — ending at the last mapped byte (overrun hits an unmapped page) and starting at the first (underrun) — with `0xCC` canaries around it; also field values/offsets (`SYSTEM_INFO` 36, `OSVERSIONINFOA` 148 + size field, `MEMORYSTATUS` 32, `SYSTEMTIME` 16, `MEMORY_BASIC_INFORMATION` 28, `WSADATA` 400, `RECT`/`POINT`, `wsprintfA` exact-fit buffers, `wvsprintfA` va_list, `MultiByteToWideChar`…, `PtInRect` edges). Cases for APIs a lane did not register are listed as pending in the JSON (`out_cases_pending`). |
| `ISOLATION_FAIL` | defect | adapter-independent mock: a callback-calling import (`d2r_call_guest` from a shim, nested 3–5 deep) from 4 threads; callbacks must see their own cpu/stack and `d2r_current_cpu()` must be restored. Proven able to fail by mutating `t_cur` to a process global. |
| `HARNESS_PROTOCOL` | defect | missing/truncated/duplicated/unexpected results, incomplete lane/pass evidence, count disagreement or absent completion marker; repair the reported mode/row before claiming coverage. |
| `CPU_GLOBAL`, `COMPILE_WARNING`, `BUILD_FAILED`, `HARNESS_CRASH` | defect | file-scope `d2r_cpu` in an adapter, any `-Wall -Wextra` warning in adapter sources, no build, crash/timeout. |

PASS for a lane means exactly: none of the above fired for its registrations.

### Mutation proof (self-test)

The self-test mutates a copy of `dispatch.c` and requires detection of:
`t_cur` made process-global (`ISOLATION_FAIL`); cdecl callee pop changed from 0
to `4*nargs` (`wsprintfA` `PROBE_MISMATCH`, "ESP after return"); stdcall pop of
12 bytes reduced by 4 (`PtInRect`/`wvsprintfA` `PROBE_MISMATCH`). It also
requires each of 13 deliberately defective fixture adapters to produce exactly
its authored defect-code set (plus `failing_cases`/`warnings` where listed in
`expect.json`) and the good fixture to produce none.

## Historical initial audit snapshot (superseded; not current acceptance)

The following records the original maker run, before later contract and lane
repairs. Counts and defects here are historical, not findings against the
current tree. No peer package acceptance is inferred.

All 11 lane functions exist. 275 declared inventory rows = 275 actual
registrations (no drift). 7 lanes PASS (kernel32_sync, kernel32_text, advapi,
user32, gdi32, misc, audio_stubs), 4 FAIL (kernel32_memory, kernel32_process,
kernel32_files, socket_stubs). The real-dispatcher ABI probe succeeds for 246 of
270 registered imports; the other 24 are the socket ordinals below. Coverage of
the **static boot slice** (not game boot): 146/176 core imports bound through
the dispatcher, 3 more registered but unbindable, 23 imports with a winshim
body but no registration, 7 with no body at all, 14 without a verified contract
(`build/claude-wave4/adapter_acceptance/live/coverage.txt`). The tree was
still changing while this was written (misc_adapters.c was fixed mid-run), so
re-run `audit` rather than trusting this snapshot.

Defects observed in that historical run:

1. **Cross-lane duplicate bindings, different bodies**: `Sleep`,
   `GetCurrentThread`, `GetCurrentThreadId` (kernel32_process ∩ kernel32_sync);
   `GetSystemInfo` (kernel32_memory ∩ kernel32_process);
   `GetModuleFileNameA` (kernel32_files ∩ misc). Winner = lane call order.
2. **`SYSTEMTIME` overrun in winshim** (`write_systemtime`, `winshim.c`): writes
   16 WORDs (32 bytes) into the 16-byte struct. `GetLocalTime`/`GetSystemTime`
   (kernel32_process) fail `OUT_LAYOUT` with a store to the unmapped page after
   the buffer. Fix: loop to 8.
3. **`GetModuleFileNameA` truncation** (winshim `d2r_GetModuleFileNameA`,
   reached via kernel32_files): nSize=4 returns 3. Microsoft documents
   returning nSize when truncated (string cut to nSize chars including NUL).
   The misc lane's body already does this correctly; because the two lanes
   duplicate the import, which behavior the guest sees depends on call order.
4. **`VirtualQuery` on a non-shim mapping** (the 1 MiB main stack from
   `d2r_thread_setup_main`): `BaseAddress` is `lpAddress & ~0xFFFF`
   (0x2F0000 for 0x2FF123); the documented value is the address rounded down to
   the **page** (0x2FF000). Also reports `AllocationBase = BaseAddress`.
5. **socket_stubs registers 24 WS2_32 ordinals (stdcall, guessed arities)**
   whose catalogue convention is `unknown`: `UNBINDABLE_UNKNOWN_CONV` plus
   `PROBE_TRAP` (the dispatcher refuses to bind them, so they are currently
   dead code). Do not "fix" by editing the arities; resolve the ordinal
   contracts from an authoritative source first.

Warnings: 15 `PARTIAL_CONTRACT` (Bink/Smacker decorated imports, audio_stubs).
`d2r_register_user32_extras()` is not a lane function and is not driven.

## Scope and limits (honest)

* Probes prove binding, argument marshaling and stack cleanup, not that a
  body is correct. Behavior is only checked for the out-layout cases, which
  need `cc` and are limited to the APIs in `OUT_CASES` that a lane registered
  and that have a catalogue contract (an import with no contract can never bind).
* Out cases are written from Microsoft documentation, not from the game.
  Some encode policy (e.g. 64 KiB allocation granularity, XP-era major
  version 4–10); an expectation a lane legitimately disagrees with should be
  argued and edited here, not worked around.
* Imports not in the 1.14b catalogue (e.g. `lstrcpyA`, `WSAStartup` by name)
  cannot be probed and stay `UNKNOWN_IMPORT` warnings.
* Coverage is the static boot slice in `metadata/boot/required_imports.txt`
  ("neither proves runtime use"). Real CRT→menu, 1.14d, GPU/SDK behavior and
  the original game's full boot are external criteria this tool does not
  establish. No Blizzard bytes are involved; the PEs and fixtures are
  independently authored.
* Callback isolation is proven on the dispatcher via a mock; real
  user32/winmm callback bodies (wndproc, timers) are not driven.
* The `--wrap` capture needs adapters to call `d2r_register_shim*` from a
  separate object file; a lane that inlines registration into
  `dispatch.c`-internal code would be invisible (none today).

## Maintenance

* Add a lane inventory getter: extend `INVENTORY` (header, getter, C body).
* Add an out-layout case: extend `OUT_CASES` with an independent source.
* Add an anchor: extend `ANCHORS` with Microsoft-documented bytes only.
* `FixtureAdapters.mutated_audit` anchors on exact `dispatch.c` text; if the
  dispatcher is refactored the anchor assertion fails loudly with the string
  to update.

## Protocol repair verification (2026-10-07)

The earlier independent dependency review blocked this auditor after reproducing
successful early exit and incomplete replay false acceptance. The repairs above
are implementation results awaiting a fresh independent review, not acceptance.

The original 36 test methods are unchanged. Twenty separately runnable controls
cover valid replay, strict PENDING behavior, successful exit before completion,
exit during replay, an empty second pass, swapped bodies at the same count,
registration ordering/multiplicity, missing/truncated registrations and probes,
missing lane/layout/concurrent results, duplicate/unknown probe results, wrong
concurrent counts and missing completion. The negative controls also reject the
frozen old auditor while its valid replay and strict PENDING controls still pass.
These are authored synthetic sources and output-loss controls, not game data.

Evidence is under
`build/astra-fleet-wave5-20261007/adapter_auditor_repairs_round1/`:
36 original tests and 20 controls pass against the prior review's frozen core;
the 20 controls also pass with UBSan and nonrecovering undefined-behavior checks.
The bounded inventory control preserves 12 slots / 14 boot registrations,
inventory rows and ABI probes / 11 absent peers PENDING. DSOUND #1 remains
unknown and unbindable, while verified WS2_32 #9 passes. This does not establish
peer behavioral acceptance, game boot, Apple behavior or actual Unicorn evidence.


## Inventory protocol round 3 (2026-10-07)

Independent review round 2 blocked the previous 45-file package: dropping all
or one inventory declaration, duplicating a declaration, or changing declaration
owners left the bounded boot lane PASS. Prior early-exit/replay repairs passed
that review's exercised controls. The inventory protocol repair above addresses
this remaining class; the auditor dependency is still pending fresh independent
review. Acceptance of the separate three-file driver does not accept this auditor.

Thirteen additional durable inventory tests exercise those four failures,
per-lane matrix/count/version damage, duplicate identities even with a matching
inflated count, missing completion for a zero-declaration lane, valid boot and
multi-lane inventories, fully emitted partial/zero inventories, strict PENDING,
and unknown DSOUND #1 refusal with verified WS2_32 #9 as a positive control.
The exact preceding tool/harness are frozen for assertion-based false-green
controls; valid inventories and legitimate warning cases also run against them.

Round-3 evidence is under
`build/astra-fleet-wave5-20261007/adapter_inventory_repairs_round3/`.
The verification candidate uses 34 dependencies read from committed
`52633121cdf4272c2bafc8d7bb53d0b7420324d9`, including the core Winshim and boot
adapter, with no moving peer adapter bodies. The original 36 methods retain both
literal source bytes and AST; the prior 20 controls are unchanged. Original,
prior-control and inventory suites are checked normally and with UBSan. The
bounded positive remains 12 lanes / 14 boot registrations, declarations and
successful probes / 11 absent peers PENDING. These results do not establish
whole-tree integration, game/menu, Apple or actual loaded-library Unicorn identity.
System headers/libraries are not an immutable toolchain. Root owns integration
and must obtain fresh independent review of the complete new package manifest.

## Adapter-integrator verification and repairs (2026-10-07)

Ready runtime scope: kernel32_memory (19 registrations), kernel32_process
(20), misc (21), and user32 (62 primary registrations, 15 explicit extras).
The live primary-lane audit reports 288 declarations/registrations over 12
lanes, no duplicates and no defects. Fifteen PARTIAL_CONTRACT warnings belong
to the committed audio stubs. Coverage is 165/176 core imports in the static
boot slice; it is not complete Win32 or game-boot coverage.

Repaired guest-boundary wraparound in adapter-owned structures and the
wsprintfA variadic stack start; guest strings use guarded loads. The misc
path scratch transaction is serialized, and long configured image paths are
not silently truncated before applying the caller's capacity. The process
inventory is immutable and QPC keeps winshim's continuous time basis.
HeapAlloc/HeapReAlloc now preserve LastError on failure, matching the
[HeapAlloc](https://learn.microsoft.com/en-us/windows/win32/api/heapapi/nf-heapapi-heapalloc)
and [HeapReAlloc](https://learn.microsoft.com/en-us/windows/win32/api/heapapi/nf-heapapi-heaprealloc)
contracts. HeapSize failure reports ERROR_INVALID_PARAMETER. These corrections
supersede the older LastError policy in the read-only KERNEL32_MEMORY.md.
Heap logical-size zeroing, fixed maxima, moveable Global handles and exception
generation remain raw-shim limitations; no full Win32 fidelity is claimed.

The auditor refuses the shared build/ root because its harness build removes
its output directory. Per-run descendants remain allowed. Its harness now
frees PE staging buffers and layout cases, prepares worker stacks before
starting concurrent arena readers, and checks pthread creation failures.
Fixture source deliberately includes broken C and duplicate/incorrect
registrations: those are negative controls and must remain in the test tree.

### Repeatable owned-test matrix

Run from the repository root. The runner reuses the integration driver's
source lists and generated contracts, builds with -Wall -Wextra -Werror, pins
sanitizer options, hashes inputs, and kills timed-out process groups. It runs
the five owned C tests in plain (-O0), -O2 and ASan+UBSan (-O1) variants. The
optional supplied PE is read only for misc import-table round trips.

```sh
CC=clang python3 tests/claude_wave4/adapter_acceptance_fixtures/check_owned_matrix.py \
  --real-image priv/game/1.14b/PC/Game.exe
```

Observed summary: `Owned adapter matrix: 15/15 PASS; tree STABLE; exit 0`.
Each misc variant also prints `real-image: 334 imports, 334 module handles,
334 GetProcAddress round trips`. Full compile commands and test output are
under build/sol-adapter-check/verify/matrix-final/logs/. This checks a Linux
host with Clang, not Apple hardware.

GCC 16.1.1 passes plain and sanitizer adapter tests, but four -O2 -Werror
builds fail on a pre-existing format-truncation warning at
runtime/src/winshim.c:3398 (key_full_path), outside integrator ownership.
Clang passes all 15 without suppressions. Keep the GCC failure visible;
repair the committed raw shim before requiring that compiler's O2 gate.

### Auditor fixtures and acceptance driver

D2R_ADAPTER_ACCEPTANCE_CFLAGS adds compiler flags after the auditor's default
-O0, so an O2 fixture build really uses O2. Compiler and extra flags are
recorded in each audit report. Use separate output roots for concurrent runs.

```sh
for mode in plain O2 sanitize; do
  case "$mode" in
    plain) flags='' ;;
    O2) flags='-O2' ;;
    sanitize) flags='-O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer' ;;
  esac
  export CC=clang D2R_ADAPTER_ACCEPTANCE_CFLAGS="$flags"
  export D2R_ADAPTER_ACCEPTANCE_OUT="build/sol-adapter-check/verify/fixtures-$mode"
  export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
  export UBSAN_OPTIONS=halt_on_error=1
  python3 tools/recomp/test_adapter_contracts.py || exit
  python3 tests/claude_wave4/adapter_acceptance_fixtures/protocol_controls/check_protocol.py || exit
  python3 tests/claude_wave4/adapter_acceptance_fixtures/inventory_controls/check_inventory.py || exit
done
unset D2R_ADAPTER_ACCEPTANCE_CFLAGS D2R_ADAPTER_ACCEPTANCE_OUT
python3 tests/glm_wave1/integration_driver_test.py
python3 tests/glm_wave1/integration_driver_test.py --round4-mutations
python3 tests/glm_wave1/integration_driver_test.py --round6-mutations
python3 tests/glm_wave1/integration_acceptance.py --negative-control \
  --outdir build/sol-adapter-check/verify/negative
CC=clang python3 tests/glm_wave1/integration_acceptance.py \
  --only audit_strict,auditor_selftest,c_kernel32_memory,c_kernel32_memory_asan,c_kernel32_process,c_kernel32_process_asan,c_misc_adapter,c_misc_adapter_asan,c_user32_adapter,c_user32_adapter_asan,c_glm_process_adapter,c_glm_process_adapter_asan,repo_guard_tree \
  --outdir build/sol-adapter-check/verify/focused
make poc test runtime
python3 tools/repo_guard.py tree
python3 tools/recomp/run_boot.py --plan entry --timeout 120 --out build/sol-adapter-check
```

Boot integration: all lanes link; build reports 0 warnings, 282/334 imports
preflight-bound, then 58 import calls. The first blocker remains the known
shared-tail control transfer 0x0068c9c9 -> 0x0068c9fa. Progress lower bound is
crt_static_init; WinMain/menu are not reached. Raw game-derived boot artifacts
remain under the ignored build/ directory.

### Final handoff caveats (2026-10-07)

The stable results above are retained evidence from before subsequent peer
edits. Two final bounded matrix reruns still pass all 15 individual tests,
but their whole-tree snapshots change and they correctly return exit 5.
The last focused gate returns 12 PASS / 1 FAIL, with unstable platform/runtime
context. Its strict audit cannot compile the peer-owned runtime/src/unitcomp.c:
snprintf lacks a stdio.h declaration. Consequently its zero-registration
summary is not an executed inventory. Do not treat that summary as proof
of missing registrations or change the expected boot count to zero.

The earlier executed inventory has 288 distinct DLL/name-or-ordinal keys,
with no duplicate registrations. A supplemental static cross-check of the
read-only import_gap table finds 22 distinct names and no overlap with those
primary registrations; import_gap is not a thirteenth executed audit lane.

The final make poc test runtime rerun exits 2 in the peer boot-tool suite:
24 tests run with four failures (report-state compile, two late-signal cases,
and the stale-sandbox assertion). The earlier complete make run passed.
These final results require owner fixes and a quiet-window rerun; they do
not establish a current full build/gate pass. Evidence is retained in
build/sol-adapter-check/verify/{matrix-handoff.txt,focused-handoff.txt,
make-handoff.txt,boot-handoff.txt}. The last required boot command still
links with zero warnings and has the same 58-import lifter blocker. Its
runner exits 0 while the probe's blocked result is rc=3; wrapper success
does not mean boot completion.
