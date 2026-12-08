# Astra Winshim semantics repair — 2026-10-07

This repair uses authored inputs and Linux host tests. It does not establish
Windows differential compatibility, original WinMain/menu execution, or Apple
SDK/device/GPU support. Root owns integration and the authoritative shared-tree
gate. No canonical game export/build or private game input was used.

## Changes and contracts

- VirtualAlloc validates the supported flags before mutation, rejects private
  WRITECOPY, refuses explicit unreserved commit with error 487, and separates
  64 KiB placement from page-rounded reservation/commit length. This follows
  [VirtualAlloc](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualalloc)
  and [protection constants](https://learn.microsoft.com/en-us/windows/win32/memory/memory-protection-constants).
  Unsupported flag combinations now fail explicitly. NULL COMMIT-only and
  PAGE_NOACCESS remain unsupported.
- TLS allocation clears the selected slot in every currently bound live TEB,
  including native defaults and arena TEBs. A locked intrusive per-thread list
  and pthread-key destructor cover binding changes and native thread exit;
  accessor operations use the same lock. A parked production guest worker
  verifies zero through both TlsGetValue and a direct FS-relative memory load
  after another thread frees/reallocates its slot. Clearing only the accessor
  would fail this regression. [TlsAlloc](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-tlsalloc)
  specifies zero-initialized slots for the process's threads.
- Stored exception-filter exchange is serialized and quiescent
  `d2r_registry_reset` clears it. A four-thread exchange fixture checks that
  previous values plus the final value form the complete sequence without
  loss/duplication. This is state management only; no SEH delivery is added.
- Raw registry input names/paths are preflighted before mutation; oversized
  local representations fail instead of silently aliasing truncated names.
  Exact import roots and raw create dispositions are corrected. The adapter's
  unmapped query-data check now precedes publishing type. This last change is
  explicit shim failure ordering, not a Windows failed-output guarantee.
  [ADVAPI.md](../adapters/ADVAPI.md) reviews all three earlier candidate hunks
  separately and retains the registry support limitations.
- File handles retain requested read access. Raw ReadFile clears the count
  before checks, refuses reads on write-only handles, and supplies a fresh
  backend-read error on stdio failure. The contract requires read access and
  initialized counts: [ReadFile](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-readfile).
  Exact host-error translation is shim policy, not a measured Windows oracle.
- Raw GetFileSize returns the full high/low size, including a sparse 4 GiB + 7
  fixture, and clears LastError for a successful sentinel low word:
  [GetFileSize](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfilesize).
  The **legacy raw seek ABI is retained** (signed low word plus input-only
  high word); unsupported positions above UINT32_MAX now fail before moving
  instead of returning a truncated success. Its arithmetic is checked without
  signed shifts/overflow. This is explicitly partial support; full Windows
  in/out-high seek needs coordinated raw/adapter ABI work.

The accepted 16-byte SYSTEMTIME, module-path behavior, and system-page boundary
corrections were preserved. The layout test retains all seven known-deviation
pins. Only the raw registry disposition test's reversed expectations changed.
The raw test now honors TMPDIR so private verification does not write shared
scratch directories.

## Ownership and lifecycle limits

Live TEB tracking does not take ownership of TEB memory. The host must call
`d2r_teb_install(NULL)` before destroying an installed main/external arena TEB,
and must clear the corresponding CPU/dispatch binding separately. Guest worker
cleanup already unbinds before unmapping. Arbitrary saved/unbound external TEBs
are not tracked; callers must manage their initialization and lifetime. A
borrowed external TEB must not outlive its storage.

The shim lock serializes TLS API calls, allocation and TEB binding. Direct
guest FS loads/stores do not acquire it: guest code must synchronize TLS slot
free/reuse with users of the old slot. The regression uses a condition-variable
barrier, not unsynchronized racing direct accesses. Native thread exit cleanup
and guest worker normal/ExitThread/cancellation are tested; no TSan or Apple
TLS-destructor execution is claimed. Pthread-key setup failure is fatal because
live binding registration cannot then be maintained safely.

Reset still requires quiescent guest work, including detached workers whose
handles were closed. The main TEB and dispatch teardown fix belongs with their
callers/owners. Worker PEB initialization and the `teb.h` install-return comment
remain proposals. FLS lookup denial/fallback policy is unchanged; no guessed
FLS ABI or CRT fallback execution claim is added.

Heap maximum/logical-size/ownership and HeapReAlloc LastError findings remain
open. Registry writability, enumeration, deletion, access and handle-lifetime
limitations remain. Deep ancestry can still exceed fixed persistence-path
buffers. File adapter seek overflow, drive-relative policy, and search-handle
ownership remain with the file-adapter maker; this lane did not edit that file.
The full-width size fix must be combined with that owner's FILE_END range
checking so a large file cannot still be reduced to its low size in an adapter.

## Verification

The committed build runs the 474-check raw semantics fixture with
`make test-winshim-semantics`, and the registry adapter baseline with
`make test-advapi`; both are part of `make runtime`. Use
`make test-winshim-semantics-sanitize` for the raw fixture with ASan/UBSan
and leak detection. Fixtures write only below their specified build directory.

All artifacts and frozen dependencies are under
`build/astra-fleet-wave2-20261007/winshim_semantics/` (ignored). Starting HEAD:
`7fa836701b8da3228865d5eaca3fef5b3088db84`. No git writes were performed.

Run from repository root:

```sh
python3 build/astra-fleet-wave2-20261007/winshim_semantics/verify.py
python3 build/astra-fleet-wave2-20261007/winshim_semantics/gate.py
PYTHONDONTWRITEBYTECODE=1 python3 tools/repo_guard.py tree
```

`verify.py` freezes owned candidate files atop the original frozen dependencies,
then builds sequentially with C11, -O1, -Wall -Wextra -Werror. Sanitizer runs add
ASan/UBSan, leak checking, and no recovery. Exact compiler/run argv are recorded
in `commands.json`. Outputs:

```text
prior Winshim: winshim semantics: 474 checks, 35 failures (exit 1 expected)
prior adapter: advapi adapters: 1 FAILURE(S) (exit 1 expected)
normal + sanitizer: winshim semantics: 474 checks, 0 failures
normal + sanitizer: advapi adapters: PASS (149 shim calls, 19 imports bound)
normal + sanitizer: kernel32_memory adapters: PASS (113 shim calls, 19 imports)
normal + sanitizer: runtime winshim: PASS
normal + sanitizer: winshim_layout_test: 196 checks (7 pinned known deviations), 0 failures, 0 traps
normal + sanitizer: thread_cleanup_test: PASS (32 normal returns, 32 ExitThread exits, 64 nested callbacks, 8 deferred cancellations)
Private candidate make poc test runtime: exit 0
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The memory adapter intentionally emits its existing read-only-store and ABI
mismatch traps; those are expected negative controls. The prior-code tests fail
because of the reproduced behaviors, not because they cannot compile.
The extreme legacy seek negative control is a prior-code UB input; only the
repaired version is claimed sanitizer-clean.

`gate.py` runs `make -j2 poc test runtime` **inside the private candidate**,
with private TMPDIR and no game files. It hashes the complete gate source inputs
and any supplemental tracked metadata before running. This includes unrelated
frozen runtime code and is not an authoritative test of the changing shared
worktree. `gate.log`, `gate-inputs.json`, `gate-extra.json` and `gate-result.json`
record that distinction. Compiler logs are warning-free for the final run.
`REPORT.md`, `final-inputs.json` and `artifacts.sha256` provide the handoff hashes
and concurrent-change record.
