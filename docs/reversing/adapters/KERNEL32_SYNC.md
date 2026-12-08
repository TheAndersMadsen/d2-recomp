# KERNEL32 synchronization adapters

`runtime/src/kernel32_sync_adapters.c` (header
`runtime/include/d2r/kernel32_sync_adapters.h`) is the guest-ABI layer for
KERNEL32's critical sections, events, waits, thread APIs, TLS, `Sleep` and completion ports.
Each adapter is a `d2r_shim_fn`. It reads guest dwords, checks guest
handles and addresses, and calls the native winshim body
(`d2r/winshim.h`). The adapters keep host-side state for objects that guest
memory cannot hold.

`d2r_register_kernel32_sync()` registers 29 imports for `KERNEL32.dll`.
Call it once during process setup, after `d2r_dispatch_init` and before any
guest thread runs. The dispatcher's registry is frozen while guest code is
executing.

## Registered imports

Every entry is a **verified stdcall** contract in
`metadata/win32-import-contracts.json`. The dword count is `stack_bytes / 4`.
A script checks this mechanically (see Verification).

| Import | dwords | Notes |
|---|---|---|
| InitializeCriticalSection / DeleteCriticalSection / EnterCriticalSection / LeaveCriticalSection | 1 | side-table model below |
| CreateEventA | 4 | anonymous + named |
| OpenEventA | 3 | named lookup; missing → 0 + `ERROR_FILE_NOT_FOUND` (2) |
| SetEvent / ResetEvent | 1 | invalid handle → 0 + `ERROR_INVALID_HANDLE` (6) |
| WaitForSingleObject | 2 | registered events + thread handles only |
| WaitForMultipleObjects | 4 | see deviations |
| CreateThread | 6 | winshim pthread + arena stack/TEB, entered through the dispatcher's `d2r_thread_entry_hook` |
| ExitThread | 1 | never returns |
| ResumeThread / SuspendThread | 1 | winshim counts; invalid → `0xFFFFFFFF` + error 6 |
| SetThreadPriority | 2 | validated (−15, −2..2, 15), recorded, never enforced |
| GetThreadPriority | 1 | recorded value, else 0; invalid → `0x7FFFFFFF` |
| GetCurrentThread / GetCurrentThreadId | 0 | pseudo handle `0xFFFFFFFE` / winshim ids |
| TlsAlloc / TlsFree / TlsGetValue / TlsSetValue | 0/1/1/2 | 64 TEB slots of the calling thread's installed TEB |
| Sleep | 1 | `Sleep(0)` → `sched_yield()` |
| CreateIoCompletionPort / GetQueuedCompletionStatus | 4/5 | native engine; see [IOCP.md](IOCP.md) for lifetime and limits |
| InterlockedIncrement / InterlockedDecrement / InterlockedExchange / InterlockedCompareExchange | 1/1/2/3 | shared CPU LOCK bracket |

The sync lane is the sole registration owner of `GetCurrentThread`,
`GetCurrentThreadId` and `Sleep`. The process lane no longer duplicates them.

InterlockedIncrement/Decrement take one dword (4 callee-popped bytes),
Exchange two (8), and CompareExchange three (12). All four use the
verified legacy x86 export contracts accepted in catalogue commit 743631c.
Their bodies share `d2r_lock_begin/end` with lifted LOCK instructions.
This registration repair does not establish any new game boot milestone.

### Not registered here, by design

- **CloseHandle** belongs to `kernel32_files`. That adapter must call
  `d2r_kernel32_sync_close_handle(h)` first. A return of `1` means the
  handle was closed here. A return of `-1` means the handle is not owned
  here, so the adapter falls back to winshim's `d2r_CloseHandle`, which
  handles files, find handles, threads and completion ports.
- **GetThreadContext** (diag; Fog crash helper / stack-walk thread) needs
  the dispatcher's CPU-context layout, so a sync adapter can't own it.
- **DuplicateHandle**, **GetCurrentProcess(Id)**, **Get/SetLastError**
  belong to generic-handle and process owners. A `DuplicateHandle` of an
  event must bump the event's open count; that hook doesn't exist yet.
- **FLS**: `FlsAlloc`, `FlsGetValue` and the rest are not static imports
  of 1.14b, and the catalogue has no entries for them. If the CRT looks
  them up with `GetProcAddress`, that owner must return NULL so the CRT
  falls back to `Tls*`. This hasn't been checked against the actual CRT
  startup path.

## Object models

### CRITICAL_SECTION: guest struct plus a host side table

The guest owns a 24-byte x86 `RTL_CRITICAL_SECTION` in the arena. Winshim's
`d2r_critical_section` is 112 bytes with an embedded pthread mutex, so it
can't be placed there. The adapter maps each `(arena, guest address)` to a
host-allocated entry that wraps a winshim critical section.

- Before any access, the adapter checks that the 24 guest bytes are
  mapped. An unmapped or NULL pointer gives a descriptive `d2r_trap` (where
  Win32 would fault). The adapter never casts a guest address to a host
  pointer.
- The guest fields are kept up to date for code that reads them, using
  XP semantics without the waiter count:
  - Free: `LockCount = -1`, `RecursionCount = 0`, `OwningThread = 0`.
  - Owned: `LockCount = depth − 1`, `RecursionCount = depth`,
    `OwningThread = GetCurrentThreadId()`.
  - Initialize sets `DebugInfo`, `LockSemaphore` and `SpinCount` to 0.
- Lifetime: each entry is reference-counted. The table holds one
  reference, and each in-flight `Enter` holds one until its matching
  `Leave`. `Leave` finds the entry through a thread-local held list, not
  the table. So `Delete` or re-`Initialize` while another thread holds or
  waits on the section can't free a mutex that is still in use.
- Win32-undefined usage is tolerated and counted in
  `d2r_kernel32_sync_get_stats()`:
  - Enter on a section that was never initialized: a section is created
    lazily (`cs_lazy_inits`).
  - Leave by a thread that doesn't own the section: ignored
    (`cs_leave_unowned`).
  - Re-Initialize while the section is held: the old entry is detached
    (`cs_reinit_held`).

### Events: arena-resident, handle = linear address

This follows winshim's contract: `d2r_WaitForObject` recognizes an
arena-resident `d2r_event` by its magic value.

- Storage is `sizeof(d2r_event)` bytes from the process heap (16-byte
  aligned payload).
- A host registry of live handles is checked before any handle becomes a
  host pointer. A value that isn't registered (a file handle, garbage)
  returns `WAIT_FAILED` + error 6 and is never dereferenced.
- Each event has an open count (Create, Open, same-name Create, minus
  Close) and a reference count (registry plus in-flight Set/Reset/Wait).
  After the last Close, the object leaves the namespace. It is destroyed,
  and its storage returned to the heap, when the last in-flight wait
  finishes.
- Named events form one session namespace, compared case-sensitively.
  `Global\` and `Local\` prefixes are stripped. Creating an existing name
  returns the existing object with `ERROR_ALREADY_EXISTS` (183); other
  successful Creates set LastError to 0. Name reads are bounded by
  `MAX_PATH`; an unmapped name gives `ERROR_NOACCESS` (998).

### Threads

The adapters marshal arguments to winshim's `d2r_CreateThread`. That
creates a pthread, a 64 KiB-rounded arena stack and an arena TEB page. The
pthread trampoline calls the dispatcher's production
`d2r_thread_entry_hook`, which gives the thread its own `d2r_cpu`, sets ESP
under the TEB stack base and FS_OFFSET to the TEB, and calls the ThreadProc
as stdcall. The test covers both exit paths, returning from the ThreadProc
and `ExitThread`, plus `CREATE_SUSPENDED` with Suspend/Resume nesting,
waits with timeouts on the worker and main threads, and stack release
after exit.

## Deviations (documented, deliberate)

- **WaitForMultipleObjects** with one handle blocks natively. With several
  handles it polls every 1 ms:
  - Wait-any returns the lowest signaled index and consumes only that one
    object.
  - Wait-all's scan refreshes event mirrors from real states under their
    mutexes. Its acquisition holds `g_mu`, then all event mutexes in
    ascending handle order, and rechecks both manual and auto events.
    Only if every event is still ready does it consume the auto events.
    A failed attempt changes no real state, so no rollback can resurrect
    a concurrent ResetEvent. Mutexes are released in reverse order.
  - Raw single waits release the event mutex before post-wait bookkeeping
    takes `g_mu` and the event mutex to refresh the mirror. A concurrent
    SetEvent between consumption and bookkeeping is therefore preserved.
    The mirror alone is advisory, never authoritative for readiness.
  - This coordinates the registered event subset, not full Windows
    atomic WaitAll behavior: thread readiness is polled separately,
    mutexes/semaphores are unsupported, fairness is not guaranteed, and
    closing/recycling a handle during a wait has no compatibility contract.
    Callers must not modify the arena-resident host event representation.
  - Duplicate handles in wait-all → `ERROR_INVALID_PARAMETER`.
  - No `WAIT_ABANDONED`, because there are no mutexes.
- **Thread priorities** are a side record that's never enforced. A real
  handle and the pseudo handle for the same thread have separate records.
  `SetThreadPriority(GetCurrentThread())` succeeds on threads winshim
  didn't create, such as the main thread; winshim alone rejects it there.
- **Named-event handle values**: every open of one named event returns the
  same handle value, the object's address. Win32 returns distinct handles.
  Opens are counted, so the Close accounting is still correct.
- **TlsGetValue** sets LastError to 0 on success, as Win32 does.
  TLS allocation/reuse is owned by winshim; its current implementation
  clears reused slots across live TEBs.
- **Self-wait** on the current-thread pseudo handle returns `WAIT_TIMEOUT`
  immediately (winshim behavior). Win32 would deadlock.

## Verification

The independently reviewable repair package is under
`build/astra-fleet-wave3-20261007/sync_repairs_round2/`. From the repository:

```sh
bash build/astra-fleet-wave3-20261007/sync_repairs_round2/verify.sh
python3 tools/repo_guard.py tree
```

The script builds frozen sources with C11, `-Wall -Wextra -Werror`, runs
normal and ASan/UBSan builds with leak detection enabled and no leak
suppressions, and attempts targeted TSan. See its logs for actual outcomes
and host limitations. It compares both the adapter table and dispatcher
test's fixture contracts to the frozen JSON catalogue, including verified
status, convention and stack bytes. The catalogue is not generated from
the adapter registration table.

`tests/claude_wave4/kernel32_sync_test.c` loads an authored synthetic PE,
then uses the real dispatcher and IAT resolver. Every returning import call
checks ESP and EIP. It retains critical-section recursion and contention,
TLS/thread isolation, suspended thread, return and ExitThread coverage.
Interlocked tests cover every arity, wraparound, Exchange's old value and
both CompareExchange outcomes, plus native contention.

`tests/glm_wave1/sync_adapter_test.c` includes the sync implementation for
white-box scheduling; do not also link that source into this test. It
forces 1000 consume / concurrent SetEvent / bookkeeping interleavings,
checks a manual ResetEvent between scan and acquisition, a later auto event
stolen after scan, reversed event order, 1000 competing single/all waits,
and interoperability with the CPU LOCK bracket. These are synthetic host
fixtures, not game code or an Apple/Windows runtime oracle.

Primary semantic references, checked 2026-10-07:
[Microsoft WaitForMultipleObjects](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-waitformultipleobjects)
requires all requested objects to be ready before wait-all changes their
states, and leaves closing a pending handle undefined.
[Microsoft SetEvent](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-setevent)
distinguishes manual reset from consumption by one auto-reset waiter.
The catalogue carries the separately verified legacy export ABI evidence;
compiler intrinsic declarations alone are not used to infer export cleanup.

## Integration proposals and completed dependencies

- Root/files owner: the combined `tests/glm_wave1/files_adapter_test.c`
  still pins the old sync count at 23 in two places. Change those to 27
  alongside this package, preferably also checking the table against the
  catalogue and requiring CloseHandle's absence. No files-owned code was
  edited by this repair.
- The files CloseHandle bridge is already implemented and must remain the
  sole registered owner. Sync retains its refcounted close hook.
- Dispatcher ExitThread CPU cleanup was fixed in ec4d012; no LSan
  suppression is required or authorized by this package.
- Event mutex access currently depends on winshim's exposed pthread
  representation. A future winshim transaction/peek API could encapsulate
  this; changing winshim is outside this lane.
- Root owns combined build integration and the final repository gate.
  No canonical exports/libraries, game execution, Apple SDK or device
  acceptance is implied by these focused tests.
