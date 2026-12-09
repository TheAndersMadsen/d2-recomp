/* d2r/winshim.h — Win32 shim surface for recompiled Diablo II code.
 *
 * Every implementation symbol is prefixed d2r_ (no fake Win32 names are ever
 * declared). The lifter binds PE imports by original name; the alias section
 * at the bottom of this header maps those names onto d2r_ symbols so emitted
 * C reads like the source module. Aliases are thin #defines — they introduce
 * no symbols and can be disabled with D2R_NO_WIN32_ALIASES.
 *
 * Marshaling note: heap functions take the emulated address space
 * (d2r_memory*) as their first argument — Storm's heap lives INSIDE emulated
 * RAM — so the lifter's import thunks insert the current address-space
 * pointer before the original arguments. Signatures below are the canonical
 * shim signatures; Win32 prototypes are given in comments for reference.
 *
 * Portability: no windows.h, no platform headers in this file. pthreads is
 * used only by winshim.c and only on __unix__/__APPLE__.
 */
#ifndef D2R_WINSHIM_H
#define D2R_WINSHIM_H

#include <stddef.h>
#include <stdint.h>

#include "d2r/address_space.h"
#include "d2r/teb.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Uniform machine tag for deliberately-unimplemented takeovers
 * (HLE_AUDIT P2#4): emits one "UN_IMPL <DLL>!<name>" line to stderr the
 * first time a given import fires (deduped per DLL!name so runs stay
 * diffable on WHICH takeovers fired, not how often). The dispatcher logs
 * every dispatch of a non-full-level entry (d2r_register_shim_ex level);
 * refusal paths inside otherwise-implemented bodies call this directly,
 * alongside their documented return/LastError contract. `name` NULL or ""
 * prints "UN_IMPL <DLL> (by ordinal)". */
void d2r_stub_notice(const char *dll, const char *name);

/* ------------------------------------------------------------------ */
/* Win32 constants used by the shim (D2R_-prefixed, real values).      */
/* ------------------------------------------------------------------ */

/* kernel32/HeapAlloc flags */
#define D2R_HEAP_NO_SERIALIZE 0x00000001u
#define D2R_HEAP_ZERO_MEMORY  0x00000008u

/* GlobalAlloc flags */
#define D2R_GMEM_FIXED        0x00000000u
#define D2R_GMEM_MOVEABLE     0x00000002u /* treated as fixed: see SHIMS.md */
#define D2R_GMEM_ZEROINIT     0x00000040u
#define D2R_GPTR              (D2R_GMEM_FIXED | D2R_GMEM_ZEROINIT)
#define D2R_GHND              (D2R_GMEM_MOVEABLE | D2R_GMEM_ZEROINIT)

/* WaitForSingleObject */
#define D2R_WAIT_OBJECT_0     0x00000000u
#define D2R_WAIT_TIMEOUT      0x00000102u
#define D2R_WAIT_INFINITE     0xFFFFFFFFu

/* CreateFile */
#define D2R_GENERIC_READ      0x80000000u
#define D2R_GENERIC_WRITE     0x40000000u
#define D2R_CREATE_NEW        1u
#define D2R_CREATE_ALWAYS     2u
#define D2R_OPEN_EXISTING     3u
#define D2R_OPEN_ALWAYS       4u
#define D2R_TRUNCATE_EXISTING 5u

/* SetFilePointer */
#define D2R_FILE_BEGIN        0u
#define D2R_FILE_CURRENT      1u
#define D2R_FILE_END          2u

#define D2R_INVALID_HANDLE    0xFFFFFFFFu

/* Win32 error codes surfaced through GetLastError */
#define D2R_ERROR_SUCCESS            0u
#define D2R_ERROR_PATH_NOT_FOUND     3u
#define D2R_ERROR_FILE_NOT_FOUND     2u
#define D2R_ERROR_INVALID_HANDLE     6u
#define D2R_ERROR_ACCESS_DENIED      5u
#define D2R_ERROR_NO_MORE_FILES      18u
#define D2R_ERROR_NOT_ENOUGH_MEMORY  8u
#define D2R_ERROR_FILE_EXISTS        80u
#define D2R_ERROR_ALREADY_EXISTS     183u /* CreateDirectory/MoveFile target exists */
#define D2R_ERROR_INVALID_ADDRESS    487u
#define D2R_ERROR_READ_FAULT         30u
#define D2R_ERROR_INVALID_PARAMETER  87u
#define D2R_ERROR_TOO_MANY_OPEN_FILES 110u
#define D2R_ERROR_INSUFFICIENT_BUFFER 122u
#define D2R_ERROR_MOD_NOT_FOUND      126u
#define D2R_ERROR_MORE_DATA          234u

/* Registry value types */
#define D2R_REG_NONE       0u
#define D2R_REG_SZ         1u
#define D2R_REG_EXPAND_SZ  2u
#define D2R_REG_BINARY     3u
#define D2R_REG_DWORD      4u
#define D2R_REG_QWORD      11u

/* Predefined registry roots (real Win32 HKEY values). */
#define D2R_HKEY_CLASSES_ROOT   0x80000000u
#define D2R_HKEY_CURRENT_USER   0x80000001u
#define D2R_HKEY_LOCAL_MACHINE  0x80000002u
#define D2R_HKEY_USERS          0x80000003u
#define D2R_HKEY_CURRENT_CONFIG 0x80000005u

typedef uint32_t d2r_HANDLE; /* opaque small-integer handle (files) or      */
                             /* emulated address (heaps); never a raw ptr   */

/* ------------------------------------------------------------------ */
/* Synchronization: CRITICAL_SECTION / EVENT as static-storage structs  */
/*                                                                      */
/* D2 static-allocates both (module .data), so these must be plain      */
/* structs with trivial placement, not heap-returned pointers. The      */
/* native primitive is embedded opaquely so the header stays pthread-   */
/* free. Fallback (no pthreads): single-threaded no-ops that still      */
/* track recursion depth, good enough for -O0 lifter bring-up.          */
/* ------------------------------------------------------------------ */

typedef struct d2r_critical_section {
    uint32_t magic;   /* D2R_CS_MAGIC once initialized, else 0          */
    uint32_t depth;   /* recursion depth on the owning thread (diag)    */
    uint32_t owner;   /* owning thread id, 0 when free (diag)           */
    union {
        uint64_t      align_;
        unsigned char raw[88]; /* >= sizeof(pthread_mutex_t) everywhere  */
    } nat;
} d2r_critical_section;

typedef struct d2r_event {
    uint32_t magic;        /* D2R_EVENT_MAGIC once initialized           */
    uint32_t manual_reset; /* Win32 bManualReset                         */
    uint32_t signaled;     /* current state                              */
    uint32_t waiters;      /* threads blocked in d2r_WaitForSingleObject */
    uint32_t monotonic;    /* condvar clock, 0 = CLOCK_REALTIME fallback */
    union {
        uint64_t      align_;
        unsigned char raw[96]; /* >= sizeof(pthread_mutex_t)             */
    } mtx;
    union {
        uint64_t      align_;
        unsigned char raw[128]; /* >= sizeof(pthread_cond_t)              */
    } cv;
} d2r_event;

/* ------------------------------------------------------------------ */
/* Process / heaps (backed by the d2r_memory arena)                    */
/* ------------------------------------------------------------------ */

/* HeapCreate(flOptions, dwInitialSize, dwReserve) — the shim pins the heap
 * to [base, base+reserve) of the emulated address space; handle = base.
 * base 0: the shim carves a 64 KiB-aligned sub-range from LOADER.md's
 * extra-heap band [0x01000000, 0x10000000) and the heap grows into that
 * band on demand (so does the process heap); an explicit base pins the
 * span exactly as given. The whole span is committed (d2r_mem_map) before
 * any metadata is written, so heaps over the mmap arena never trap. */
uint32_t d2r_HeapCreate(d2r_memory *mem, uint32_t base, uint32_t reserve);
/* HeapDestroy(hHeap) — releases the whole region back to "unused". */
int      d2r_HeapDestroy(d2r_memory *mem, uint32_t heap);
/* GetProcessHeap(void) — lazily created default heap at D2R_HEAP_DEFAULT_BASE
 * inside the current address space (single-space model; see SHIMS.md). */
uint32_t d2r_GetProcessHeap(d2r_memory *mem);
/* HeapAlloc(hHeap, dwFlags, dwBytes) → linear address, 0 on failure. */
uint32_t d2r_HeapAlloc(d2r_memory *mem, uint32_t heap, uint32_t flags,
                       uint32_t bytes);
/* HeapReAlloc(hHeap, dwFlags, lpMem, dwBytes). Grows move the block and
 * preserve min(old,new) bytes; HEAP_ZERO_MEMORY zeroes the growth. */
uint32_t d2r_HeapReAlloc(d2r_memory *mem, uint32_t heap, uint32_t flags,
                         uint32_t ptr, uint32_t bytes);
/* HeapFree(hHeap, dwFlags, lpMem) → nonzero on success. */
int      d2r_HeapFree(d2r_memory *mem, uint32_t heap, uint32_t flags,
                      uint32_t ptr);
/* HeapSize(hHeap, dwFlags, lpMem) → logical size in bytes, ~0 on error. */
uint32_t d2r_HeapSize(d2r_memory *mem, uint32_t heap, uint32_t flags,
                      uint32_t ptr);

/* GlobalAlloc(uFlags, dwBytes) → GlobalLock GlobalAlloc/Free family on the
 * process heap; every block behaves as GMEM_FIXED (handles == pointers). */
uint32_t d2r_GlobalAlloc(d2r_memory *mem, uint32_t flags, uint32_t bytes);
uint32_t d2r_GlobalReAlloc(d2r_memory *mem, uint32_t hmem, uint32_t bytes,
                           uint32_t flags);
uint32_t d2r_GlobalFree(d2r_memory *mem, uint32_t hmem);
uint32_t d2r_GlobalLock(d2r_memory *mem, uint32_t hmem);   /* identity */
int      d2r_GlobalUnlock(d2r_memory *mem, uint32_t hmem); /* returns 1  */
uint32_t d2r_GlobalSize(d2r_memory *mem, uint32_t hmem);

/* Process identity (Storm uses these to key per-process heap state). */
uint32_t d2r_GetCurrentProcessId(void);
uint32_t d2r_GetCurrentThreadId(void);
uint32_t d2r_GetVersion(void); /* deliberately stubbed: claims XP — SHIMS.md */

/* ------------------------------------------------------------------ */
/* Synchronization: critical sections and events                       */
/* ------------------------------------------------------------------ */

/* InitializeCriticalSection / DeleteCriticalSection / Enter / Leave / Try */
void d2r_InitializeCriticalSection(d2r_critical_section *cs);
void d2r_DeleteCriticalSection(d2r_critical_section *cs);
void d2r_EnterCriticalSection(d2r_critical_section *cs);
void d2r_LeaveCriticalSection(d2r_critical_section *cs);
int  d2r_TryEnterCriticalSection(d2r_critical_section *cs);

/* CreateEventW(lpEventAttributes, bManualReset, bInitialState, lpName).
 * The caller provides storage (static or stack); the returned handle is the
 * pointer itself. Named events are not supported: a non-NULL name is
 * rejected with NULL. (D2 creates anonymous events.) */
d2r_event *d2r_CreateEventW(d2r_event *ev, int manual_reset, int initial_state,
                            const uint16_t *name);
d2r_event *d2r_CreateEventA(d2r_event *ev, int manual_reset, int initial_state,
                            const char *name);
int        d2r_SetEvent(d2r_event *ev);
int        d2r_ResetEvent(d2r_event *ev);
/* WaitForSingleObject(hHandle, dwMilliseconds) → D2R_WAIT_* .
 * timeout_ms of D2R_WAIT_INFINITE blocks; 0 polls. */
uint32_t   d2r_WaitForSingleObject(d2r_event *ev, uint32_t timeout_ms);
/* CloseHandle for static events is a state reset (events live for the
 * process lifetime in D2); file handles use the table-based version below. */
int        d2r_CloseEvent(d2r_event *ev);

/* ------------------------------------------------------------------ */
/* Threads: one native pthread per guest thread                         */
/*                                                                      */
/* Handles are 32-bit tags (D2R_THREAD_HANDLE_BASE | slot); the guest   */
/* stack is a committed region in the free arena, and every thread gets */
/* an arena-resident TEB per d2r/teb.h (mode 2) installed on entry.     */
/* Guest start routines run through d2r_thread_entry_hook, which the    */
/* dispatcher provides (see SHIMS.md §Threads for the contract).        */
/* ------------------------------------------------------------------ */

#define D2R_CREATE_SUSPENDED  0x00000004u
#define D2R_STILL_ACTIVE      0x00000103u /* STATUS_PENDING exit code     */
#define D2R_THREAD_HANDLE_BASE 0x54480000u /* handle = base | slot ("TH") */
#define D2R_WAIT_FAILED       0xFFFFFFFFu

/* Optional host execution group, independent of guest handle ownership.
 * begin requires host-proven quiescence (including previously detached native
 * workers), before guest entry. A nonzero generation token validates all calls.
 * Only one process group exists; CreateThread for another arena is rejected.
 * close_admission serializes with CreateThread and does not stop any child.
 * join_barrier returns BUSY while admission is open, a child is running, or
 * another caller owns a join. Once exited, pthread_join may wait for native TLS
 * destructors: this is NOT a timed/nonblocking API. Never call with locks that
 * native cleanup needs. INCOMPLETE retains members for cleanup/join retry.
 * COMPLETE after closure proves all admitted native joins and stack/TEB cleanup;
 * it does not cover the primary thread, other native workers, or other arenas.
 * Admitted native-launch failures retain cleanup-only membership if rollback
 * unmaps fail. Barriers retry those mappings without a native join or handle,
 * and end remains BUSY until cleanup completes. Pre-admission allocation
 * failures and ungrouped creation retain their legacy rollback policy.
 * Keep arena/dispatch alive until COMPLETE. end requires that state and restores
 * default admission; serialize end/reset/re-entry with the host process owner.
 * Registry reset is refused while a group is bound. No stop/cancel is implied.
 */
#define D2R_THREAD_GROUP_COMPLETE   0
#define D2R_THREAD_GROUP_BUSY       1
#define D2R_THREAD_GROUP_INCOMPLETE  2
#define D2R_THREAD_GROUP_INVALID   -1
int d2r_thread_group_begin(d2r_memory *mem, uint64_t *owner);
int d2r_thread_group_close_admission(uint64_t owner);
int d2r_thread_group_join_barrier(uint64_t owner);
int d2r_thread_group_end(uint64_t owner);

/* Explicit cooperative entry capability, supplied by an audited host adapter.
 * This ABI does not certify CreateThread imports or the legacy dispatcher hook.
 * session is the shared d2r_guest_session (opaque here to keep winshim standalone).
 * stopped must acquire the session stop/code atomically; it runs under the shim
 * lock and must not block, reenter winshim, or invoke guest code. entry must bind
 * its fresh CPU to session BEFORE guest entry, use d2r_call_guest_ex, restore/free
 * the CPU on ordinary unwind, and return one of the outcomes below. STOPPED must
 * not use ExitThread/pthread_exit. Only RETURNED writes the EAX output.
 * Callbacks and session are borrowed through successful group_end, including
 * BUSY/INCOMPLETE retries; the descriptor itself is copied. No rebinding/reset.
 * begin_stop requires the same external quiescence as group_begin. All primary
 * CPUs/callbacks must independently bind the same session. Version validation is
 * a trusted host declaration, not proof that arbitrary callbacks are safe.
 * Stop racing admission may admit a child that observes stop at its boundary;
 * already-observed stop refuses creation. Suspended children still need resume
 * or handle close; blocked native children retain the group and its resources.
 */
#define D2R_THREAD_STOP_ABI 1u
#define D2R_THREAD_ENTRY_RETURNED 0
#define D2R_THREAD_ENTRY_STOPPED  1
typedef struct d2r_thread_stop_binding {
    uint32_t abi;
    void *session;
    int (*stopped)(void *session, uint32_t *code);
    int (*entry)(void *session, d2r_memory *mem, uint32_t start,
                 uint32_t parameter, uint32_t *eax);
} d2r_thread_stop_binding;
int d2r_thread_group_begin_stop(d2r_memory *mem,
    const d2r_thread_stop_binding *binding, uint64_t *owner);

/* CreateThread(lpThreadAttributes dropped, dwStackSize, lpStartAddress
 * (guest VA), lpParameter (guest value), dwCreationFlags, lpThreadId
 * (guest DWORD out, may be 0)) → thread handle, 0 on failure. */
uint32_t d2r_CreateThread(d2r_memory *mem, uint32_t thread_attributes,
                          uint32_t stack_size, uint32_t start_address,
                          uint32_t parameter, uint32_t creation_flags,
                          uint32_t thread_id_addr);
/* ExitThread(dwExitCode): releases the guest stack + TEB, marks the
 * handle exited/signaled, then terminates the native thread. Never returns. */
void     d2r_ExitThread(uint32_t exit_code);
/* GetExitCodeThread(hThread, lpExitCode guest): D2R_STILL_ACTIVE until
 * the thread ends. Returns nonzero on success. */
int      d2r_GetExitCodeThread(d2r_memory *mem, uint32_t thread,
                               uint32_t exit_code_addr);
/* SuspendThread/ResumeThread(hThread) → previous suspend count,
 * 0xFFFFFFFF on error. The CREATE_SUSPENDED gate is exact; suspending an
 * already-running thread only counts (cooperative — see SHIMS.md). */
uint32_t d2r_SuspendThread(uint32_t thread);
uint32_t d2r_ResumeThread(uint32_t thread);
/* SetThreadPriority: accepted, recorded, never enforced (single-tasking
 * host scheduler; D2 only nudges its workers). */
int      d2r_SetThreadPriority(uint32_t thread, int priority);
/* WaitForSingleObject over any guest handle: thread handles wait for
 * thread exit, arena-resident events (magic-checked) delegate to
 * d2r_WaitForSingleObject, anything else is D2R_WAIT_FAILED. The
 * dispatcher routes the imported WaitForSingleObject here. */
uint32_t d2r_WaitForObject(d2r_memory *mem, uint32_t handle,
                           uint32_t timeout_ms);

/* Provided by the dispatcher (runtime/src/dispatch.c): run lifted guest
 * code at `start_address` on the calling thread with a fresh CPU context
 * whose stack is the calling thread's guest stack (TEB FS:[4]/[8]); the
 * ThreadProc `parameter` is passed per the Win32 __stdcall convention.
 * Returns the guest exit code (EAX at ThreadProc return). Tests define a
 * native replacement; see SHIMS.md §Threads. */
uint32_t d2r_thread_entry_hook(uint32_t start_address, uint32_t parameter);

/* ------------------------------------------------------------------ */
/* File enumeration: FindFirstFileA / FindNextFileA / FindClose         */
/*                                                                      */
/* Patterns support '*' and '?' and compare case-insensitively; the     */
/* directory part resolves through the same sandboxed root as files.    */
/* The 320-byte WIN32_FIND_DATAA is written to guest memory.            */
/* ------------------------------------------------------------------ */

#define D2R_FIND_DATA_SIZE 320u
#define D2R_FILE_ATTRIBUTE_ARCHIVE 0x00000020u

/* FindFirstFileA(lpFileName, lpFindFileData guest) → search handle
 * (D2R_INVALID_HANDLE_VALUE-style 0xFFFFFFFF on failure). */
uint32_t d2r_FindFirstFileA(d2r_memory *mem, const char *pattern,
                            uint32_t find_data);
/* FindNextFileA(hFindFile, lpFindFileData guest): nonzero while another
 * entry matched; 0 sets ERROR_NO_MORE_FILES. */
int      d2r_FindNextFileA(d2r_memory *mem, uint32_t handle,
                            uint32_t find_data);
int      d2r_FindClose(uint32_t handle);


/* ------------------------------------------------------------------ */
/* Virtual memory (kernel32 VirtualAlloc family) over d2r_mem_map       */
/*                                                                      */
/* Regions live in LOADER.md's free arena, allocated top-down from      */
/* 0x7F000000 in 64 KiB-granular spans (Win32 allocation granularity).  */
/* Commit/decommit is 4 KiB-granular. The process-global region table   */
/* behind these calls also backs the thread stacks (below) and          */
/* VirtualQuery's MEMORY_BASIC_INFORMATION.                             */
/* ------------------------------------------------------------------ */

#define D2R_MEM_COMMIT     0x00001000u
#define D2R_MEM_RESERVE    0x00002000u
#define D2R_MEM_DECOMMIT   0x00004000u
#define D2R_MEM_RELEASE    0x00008000u
#define D2R_MEM_FREE       0x00010000u
#define D2R_MEM_PRIVATE    0x00020000u
#define D2R_MEM_MAPPED     0x00040000u
#define D2R_MEM_IMAGE      0x01000000u

#define D2R_PAGE_NOACCESS          0x01u
#define D2R_PAGE_READONLY          0x02u
#define D2R_PAGE_READWRITE         0x04u
#define D2R_PAGE_WRITECOPY         0x08u
#define D2R_PAGE_EXECUTE           0x10u
#define D2R_PAGE_EXECUTE_READ      0x20u
#define D2R_PAGE_EXECUTE_READWRITE 0x40u
#define D2R_PAGE_EXECUTE_WRITECOPY 0x80u

/* x86 MEMORY_BASIC_INFORMATION size (28 bytes). VirtualQuery writes this
 * layout to the guest buffer and returns 28 on success, 0 on failure. */
#define D2R_MBI_SIZE 28u

/* VirtualAlloc(lpAddress, dwSize, MEM_* type, PAGE_* protect) → base
 * linear address of the allocation, 0 on failure. lpAddress 0 lets the
 * shim pick a region; committing into an existing reservation is 4 KiB
 * granular. Win32 deviations are documented in SHIMS.md. */
uint32_t d2r_VirtualAlloc(d2r_memory *mem, uint32_t address, uint32_t size,
                          uint32_t type, uint32_t protect);
/* VirtualFree(lpAddress, dwSize, MEM_DECOMMIT|MEM_RELEASE) → nonzero on
 * success. MEM_RELEASE requires lpAddress == AllocationBase and size 0. */
int      d2r_VirtualFree(d2r_memory *mem, uint32_t address, uint32_t size,
                          uint32_t type);
/* VirtualProtect(lpAddress, dwSize, flNewProtect, lpflOldProtect guest):
 * re-protects committed pages; the old PAGE_* value is stored to guest
 * memory when lpflOldProtect is nonzero. */
int      d2r_VirtualProtect(d2r_memory *mem, uint32_t address, uint32_t size,
                             uint32_t new_protect, uint32_t old_protect_addr);
/* VirtualQuery(lpAddress, lpBuffer guest, dwLength) → bytes written into
 * the guest MBI (D2R_MBI_SIZE) or 0. Shim-managed regions answer from the
 * shim's allocation records (BaseAddress is the committed piece start, a
 * known deviation). Foreign mapped ranges (image, stacks, TEB/PEB, thunks)
 * answer BaseAddress = the 4 KiB page, committed PAGE_READWRITE/MEM_PRIVATE
 * whatever the real page protection; their AllocationBase is inferred, not
 * recorded (see docs/reversing/glm/WINSHIM_FIXES.md). */
int      d2r_VirtualQuery(d2r_memory *mem, uint32_t address,
                           uint32_t mbi_buffer, uint32_t buffer_length);
/* Return the VirtualAlloc allocation bounds [start, start + size) containing
 * `addr` in `mem`. Returns 0 on success, -1 if `addr` is not in a live VM
 * allocation (outputs untouched). */
int      d2r_vm_allocation_bounds(d2r_memory *mem, uint32_t addr,
                                  uint32_t *out_base, uint32_t *out_size);

/* ------------------------------------------------------------------ */
/* Time                                                                */
/* ------------------------------------------------------------------ */

/* GetTickCount(void): monotonic, wraps at 2^32 ms like Win32; measured from
 * shim init rather than boot — relative deltas match Windows. */
uint32_t d2r_GetTickCount(void);
/* timeGetTime(void) (winmm): same millisecond monotonic clock. */
uint32_t d2r_timeGetTime(void);
/* QueryPerformanceCounter/QueryPerformanceFrequency(lpFrequency). */
int      d2r_QueryPerformanceCounter(int64_t *counter);
int      d2r_QueryPerformanceFrequency(int64_t *frequency);
/* Sleep(dwMilliseconds). */
void     d2r_Sleep(uint32_t milliseconds);

/* Cooperative runtime lifecycle control for pause/resume (iOS backgrounding),
 * monotonic clock freeze (Single Player suspend), open-file flushing, and
 * clean worker teardown before 4 GiB arena release. */
void     d2r_runtime_lifecycle_reset(void);
void     d2r_runtime_set_holds_cs_hook(int (*fn)(void));
void     d2r_runtime_set_clock_freeze(int enabled);
void     d2r_runtime_set_paused(int paused);
int      d2r_runtime_is_paused(void);
void     d2r_runtime_set_stopping(int stopping);
int      d2r_runtime_is_stopping(void);
int      d2r_runtime_is_worker_thread(void);
void     d2r_runtime_worker_exit_if_stopping(void);
int      d2r_runtime_worker_checkpoint(void);
int      d2r_runtime_wait_workers_parked(uint32_t timeout_ms);
uint32_t d2r_runtime_active_workers(void);
int      d2r_runtime_join_workers(uint32_t timeout_ms);
void     d2r_file_flush_all(void);
/* GetSystemTimeAsFileTime(lpSystemTimeAsFileTime) — 100 ns units since
 * 1601-01-01 UTC, written to the guest buffer. */
void     d2r_GetSystemTimeAsFileTime(d2r_memory *mem, uint32_t ft_addr);

/* ------------------------------------------------------------------ */
/* Files: sandbox root                                                  */
/* ------------------------------------------------------------------ */

/* d2r_file_set_root(dir): map every guest file path under the host
 * directory `dir` (the sandbox). Guest paths are normalized ('\\'→'/',
 * drive prefixes dropped, "//" folded, "." dropped, ".." rejected), then
 * resolved component-by-component with CASE-INSENSITIVE matching against
 * the sandbox, so "Data\Global\foo" finds data/global/foo on a
 * case-sensitive host FS. Missing tail components keep the requested case
 * (they are about to be created). NULL clears the root: paths pass through
 * relative to the host CWD (tests/dev only — no case folding there). */
void d2r_file_set_root(const char *root);

/* ------------------------------------------------------------------ */
/* Files: minimal handle table over stdio (D2 reads MPQs through Storm;
 * this surface is for configuration/logs/Save+Error files).             */
/* ------------------------------------------------------------------ */

/* CreateFileW(lpFileName UTF-16LE, dwDesiredAccess, dwShareMode,
 *             dwCreationDisposition, dwFlagsAndAttributes)
 * (security attributes + hTemplateFile dropped at the marshal boundary). */
uint32_t d2r_CreateFileW(const uint16_t *name, uint32_t desired_access,
                         uint32_t share_mode, uint32_t creation_disposition,
                         uint32_t flags_and_attributes);
uint32_t d2r_CreateFileA(const char *name, uint32_t desired_access,
                         uint32_t share_mode, uint32_t creation_disposition,
                         uint32_t flags_and_attributes);
/* ReadFile(hFile, lpBuffer, nNumberOfBytesToRead, lpNumberOfBytesRead)
 * (overlapped dropped). Returns nonzero on success; EOF reports success
 * with *bytes_read == 0, matching Win32. */
/* Host-only borrowed source capability. Copy [current position, EOF) under
 * the file-table lock, bounded by max_bytes. Never reopen/close the handle.
 * Requires read access. Success advances cursor to EOF; failure may advance
 * it on a short read (no restoration promise). Outputs cleared on failure.
 * Caller frees *bytes. No native file/pointer is exported to guest memory.
 * Existing integer file handles have no generation: do not reuse a closed
 * handle value as authority after another CreateFile. */
int d2r_file_copy_borrowed_tail(uint32_t handle, size_t max_bytes,
                                uint8_t **bytes, size_t *length);

/* Host-only zero-copy streaming slice for a guest read handle (e.g. a .bik
 * subfile inside an open MPQ). Duplicates the underlying OS file descriptor
 * (FD_CLOEXEC) and captures the current file cursor and remaining extent under
 * the file-table lock. Reads through *fd_out must use pread() only and never
 * touch the guest handle. Caller must close(*fd_out). Returns 1 on success. */
int d2r_file_dup_slice(uint32_t handle, int *fd_out,
                       int64_t *offset_out, int64_t *size_out);

int      d2r_ReadFile(uint32_t handle, void *buffer, uint32_t bytes,
                      uint32_t *bytes_read);
int      d2r_WriteFile(uint32_t handle, const void *buffer, uint32_t bytes,
                       uint32_t *bytes_written);
/* SetFilePointer(hFile, lDistanceToMove, lpDistanceToMoveHigh, method)
 * Legacy raw ABI: signed low half + (high * 2^32); high is input-only.
 * Returns position or D2R_INVALID_HANDLE on failure. Positions above
 * UINT32_MAX fail before movement; adapters must not treat this as the
 * full Win32 in/out-high API. Successful sentinel positions clear LastError. */
uint32_t d2r_SetFilePointer(uint32_t handle, int32_t distance_lo,
                            const int32_t *distance_hi, uint32_t method);
/* GetFileSize: full high/low size; successful sentinel low clears LastError. */
uint32_t d2r_GetFileSize(uint32_t handle, uint32_t *size_high);
/* GetFileTime/SetFileTime over the file table. Timestamps are FILETIME
 * {low, high} dword pairs by host address; NULL skips that stamp.
 * GetFileTime derives access/write from fstat() and reports the write
 * time for creation (POSIX has no birth time). SetFileTime validates the
 * handle and does NOT persist stamps (documented deviation). */
int      d2r_GetFileTime(uint32_t handle, uint32_t creation[2],
                         uint32_t access[2], uint32_t write_[2]);
int      d2r_SetFileTime(uint32_t handle, const uint32_t creation[2],
                         const uint32_t access[2], const uint32_t write_[2]);
/* CloseHandle(hFile) — file-handle variant; static events use CloseEvent. */
int      d2r_CloseHandle(uint32_t handle);
int      d2r_FlushFileBuffers(uint32_t handle);

/* ------------------------------------------------------------------ */
/* Registry: in-memory tree with persistence hooks                     */
/* ------------------------------------------------------------------ */

/* Persistence: save() fires after every mutation with the full dotted key
 * path and value; load() is invoked by d2r_registry_load() at boot and is
 * expected to replay stored values through d2r_registry_import().
 * Production backends: NSUserDefaults (Apple), INI file (Linux). */
typedef void (*d2r_reg_save_fn)(const char *path, uint32_t type,
                                const uint8_t *data, uint32_t len,
                                void *user);
typedef void (*d2r_reg_load_fn)(void *user);
void d2r_registry_set_persist(d2r_reg_save_fn save, d2r_reg_load_fn load,
                              void *user);
void d2r_registry_load(void);
/* Helper for load() implementations: create-or-update, bypasses save(). */
int  d2r_registry_import(const char *path, uint32_t type,
                         const uint8_t *data, uint32_t len);
/* Host/test teardown: join tracked guest workers before wiping global
 * shim state. Call after guest work is done, before destroying its arena.
 * Running threads whose handles were closed must already have finished. */
void d2r_registry_reset(void);

/* RegOpenKeyExA(hKey, lpSubKey, ulOptions, samDesired, phkResult)
 * → D2R_ERROR_*; fails if the key does not exist (use RegCreateKeyExA). */
int32_t d2r_RegOpenKeyExA(uint32_t key, const char *subkey, uint32_t options,
                          uint32_t sam_desired, uint32_t *result);
/* RegCreateKeyExA(hKey, lpSubKey, reserved_0, lpClass_0, dwOptions,
 *                 samDesired, lpSecurityAttributes_0, phkResult,
 *                 lpdwDisposition) — creates missing path elements. */
int32_t d2r_RegCreateKeyExA(uint32_t key, const char *subkey,
                            uint32_t reserved, const char *class_,
                            uint32_t options, uint32_t sam_desired,
                            const void *security_attributes,
                            uint32_t *result, uint32_t *disposition);
/* RegQueryValueExA(hKey, lpValueName, lpReserved_0, lpType, lpData,
 *                  lpcbData) — *len is buffer capacity in/out; a too-small
 * *buffer returns D2R_ERROR_MORE_DATA with the needed size in *len. */
int32_t d2r_RegQueryValueExA(uint32_t key, const char *name, uint32_t *reserved,
                             uint32_t *type, void *buffer, uint32_t *len);
/* RegSetValueExA(hKey, lpValueName, Reserved, dwType, lpData, cbData). */
int32_t d2r_RegSetValueExA(uint32_t key, const char *name, uint32_t reserved,
                           uint32_t type, const uint8_t *data, uint32_t len);
int32_t d2r_RegCloseKey(uint32_t key); /* no-op on predefined roots */

/* ------------------------------------------------------------------ */
/* Process identity, module, command line, environment (CRT startup)    */
/*                                                                      */
/* Marshaling rule for this section (see SHIMS.md §marshaling):          */
/*   * LPCSTR inputs arrive as plain `const char *` — the import thunk   */
/*     marshals the guest bytes to a host copy.                          */
/*   * Caller-supplied OUTPUT buffers (LPSTR/LPVOID) stay in the arena:  */
/*     they are `uint32_t` linear addresses written through the guarded  */
/*     store/seed API.                                                   */
/*   * APIs that RETURN a pointer the guest will read directly           */
/*     (GetCommandLineA, GetEnvironmentStringsA) return a linear address */
/*     of a block the shim allocated in the arena (process heap).        */
/* ------------------------------------------------------------------ */

/* Shell/test setup: register the emulated command line (full Win32 style,
 * argv[0] included) and the module image path before startup code runs. */
void d2r_shim_set_command_line(d2r_memory *mem, const char *cmdline);
void d2r_shim_set_module_path(const char *path);
size_t d2r_shim_get_module_path(char *out, size_t cap);

/* GetCommandLineA(void) → linear address of an arena-resident string. */
uint32_t d2r_GetCommandLineA(d2r_memory *mem);
/* GetModuleHandleA(lpModuleName): NULL / "Game.exe" (any case) → the
 * pseudo handle D2R_MODULE_HANDLE; anything else → 0 + MOD_NOT_FOUND. */
#define D2R_MODULE_HANDLE 0x00400000u /* matches the classic image base */
uint32_t d2r_GetModuleHandleA(d2r_memory *mem, const char *name);
/* GetModuleFileNameA(hModule, lpFilename, nSize) — writes into the guest
 * buffer. Success: length without the NUL. Truncated: copies nSize-1 chars
 * + NUL, returns nSize, last error ERROR_INSUFFICIENT_BUFFER (122) — the
 * current documented policy; XP left the copy unterminated and the error at
 * ERROR_SUCCESS, so callers key off the return value. nSize 0 → 0. */
uint32_t d2r_GetModuleFileNameA(d2r_memory *mem, uint32_t module,
                                uint32_t filename, uint32_t size);
/* GetStartupInfoA(lpStartupInfo) — 68-byte STARTUPINFOA, cb=68, rest 0. */
void     d2r_GetStartupInfoA(d2r_memory *mem, uint32_t startup_info);
/* GetVersionExA(lpVersionInfo) — OSVERSIONINFOA (148 bytes): 5.1.2600
 * NT. Returns 0 + INVALID_PARAMETER when dwOSVersionInfoSize < 148. */
int      d2r_GetVersionExA(d2r_memory *mem, uint32_t version_info);
/* GetSystemInfo(lpSystemInfo) — 36-byte x86 SYSTEM_INFO: 4096-byte pages,
 * [0x00010000, 0x7FFEFFFF], 1 processor, granularity 64 KiB, i586.
 * Known deferred gap: wProcessorLevel 5 / wProcessorRevision 0 disagree
 * with cpu.c CPUID leaf 1 (family 6, model 3, stepping 3); left unchanged
 * until the SYSTEM_INFO processor-field encoding is cited from primary
 * documentation (WINSHIM_FIXES.md). */
void     d2r_GetSystemInfo(d2r_memory *mem, uint32_t system_info);
/* GetCurrentProcess()/GetCurrentThread() — pseudo-handles. */
#define D2R_CURRENT_PROCESS 0xFFFFFFFFu
#define D2R_CURRENT_THREAD  0xFFFFFFFEu
uint32_t d2r_GetCurrentProcess(void);
uint32_t d2r_GetCurrentThread(void);
/* GetFileType(hFile) — FILE_TYPE_DISK(1) for shim file handles, else 0. */
uint32_t d2r_GetFileType(uint32_t handle);
/* SetHandleCount(n) → n (CRT startup bookkeeping; no real limit). */
uint32_t d2r_SetHandleCount(uint32_t count);
/* OutputDebugStringA(lpOutputString) — copied to stderr. */
void     d2r_OutputDebugStringA(const char *text);

/* Environment block: "NAME=VALUE\0NAME=VALUE\0\0" allocated in the arena
 * on the process heap; FreeEnvironmentStringsA releases that exact block.
 * The environment starts EMPTY (deterministic); the shell seeds it with
 * d2r_shim_setenv(). */
uint32_t d2r_GetEnvironmentStringsA(d2r_memory *mem);
int      d2r_FreeEnvironmentStringsA(d2r_memory *mem, uint32_t block);
/* GetEnvironmentVariableA(lpName, lpBuffer, nSize) → chars copied excl
 * NUL; 0 when unset; the FULL required size (incl NUL) when too small. */
uint32_t d2r_GetEnvironmentVariableA(d2r_memory *mem, const char *name,
                                     uint32_t buffer, uint32_t size);
/* SetEnvironmentVariableA(lpName, lpValue): value NULL deletes. */
int      d2r_SetEnvironmentVariableA(d2r_memory *mem, const char *name,
                                     const char *value);
/* Host-side seeding (never touches the guest); value NULL deletes. */
void     d2r_shim_setenv(const char *name, const char *value);

/* Interlocked* on a 32-bit guest word; atomic under the shim lock (Win32
 * contract: the target is only ever touched through Interlocked*). */
uint32_t d2r_InterlockedIncrement(d2r_memory *mem, uint32_t target);
uint32_t d2r_InterlockedDecrement(d2r_memory *mem, uint32_t target);
uint32_t d2r_InterlockedExchange(d2r_memory *mem, uint32_t target,
                                 uint32_t value);
uint32_t d2r_InterlockedExchangeAdd(d2r_memory *mem, uint32_t target,
                                    uint32_t value);
uint32_t d2r_InterlockedCompareExchange(d2r_memory *mem, uint32_t target,
                                        uint32_t exchange, uint32_t comperand);

/* Critical-section family completion. Spin count is accepted and ignored
 * (documented); InitializeCriticalSectionAndSpinCount → 1 on success. */
int      d2r_InitializeCriticalSectionAndSpinCount(d2r_critical_section *cs,
                                                   uint32_t spin_count);
uint32_t d2r_SetCriticalSectionSpinCount(d2r_critical_section *cs,
                                         uint32_t spin_count);

/* IsBad*Ptr: 0 = good. Good = fully inside the arena (no per-page
 * permission model at M1 — see SHIMS.md). IsBadStringPtrA also requires
 * a NUL within `max` bytes. */
int      d2r_IsBadReadPtr(d2r_memory *mem, uint32_t ptr, uint32_t bytes);
int      d2r_IsBadWritePtr(d2r_memory *mem, uint32_t ptr, uint32_t bytes);
int      d2r_IsBadCodePtr(d2r_memory *mem, uint32_t ptr);
int      d2r_IsBadStringPtrA(d2r_memory *mem, uint32_t ptr, uint32_t max);

/* SetUnhandledExceptionFilter — accepted, never invoked; returns the
 * previous (guest) filter address. Exchange is serialized; quiescent
 * d2r_registry_reset clears this process state. */
uint32_t d2r_SetUnhandledExceptionFilter(uint32_t filter);

/* Console / diagnostics / debugger surface (mostly accepted no-ops that
 * keep CRT startup and crash paths happy; see SHIMS.md). */
#define D2R_STD_INPUT_HANDLE   0xFFFFFFF6u /* (HANDLE)-10 */
#define D2R_STD_OUTPUT_HANDLE  0xFFFFFFF5u /* (HANDLE)-11 */
#define D2R_STD_ERROR_HANDLE   0xFFFFFFF4u /* (HANDLE)-12 */
int      d2r_IsDebuggerPresent(void);
uint32_t d2r_GetConsoleCP(void);
uint32_t d2r_GetConsoleOutputCP(void);
int      d2r_GetConsoleMode(d2r_memory *mem, uint32_t handle,
                             uint32_t mode_addr);
int      d2r_WriteConsoleA(uint32_t handle, const void *buffer,
                           uint32_t chars, uint32_t *written, void *reserved);
int      d2r_WriteConsoleW(uint32_t handle, const uint16_t *buffer,
                           uint32_t chars, uint32_t *written, void *reserved);
uint32_t d2r_GetStdHandle(int32_t which);
int      d2r_SetStdHandle(int32_t which, uint32_t handle);
int      d2r_SetConsoleCtrlHandler(void *handler, int add);
void     d2r_FatalAppExitA(uint32_t action, const char *message);
int      d2r_FlushInstructionCache(uint32_t process, const void *base,
                                   uint32_t size);
/* The CRT crash path calls the real one; we log and continue-search. */
uint32_t d2r_UnhandledExceptionFilter(uint32_t exception_pointers);
void     d2r_RtlUnwind(uint32_t target_frame, uint32_t unwind_ip,
                       uint32_t exception_record, uint32_t retval);
uint32_t d2r_SetErrorMode(uint32_t mode);

/* Time of day: SYSTEMTIME (8 WORDs = 16 bytes, minwinbase.h) written to
 * the guest buffer — exactly 16 bytes, nothing past the struct. */
void     d2r_GetSystemTime(d2r_memory *mem, uint32_t systemtime);
void     d2r_GetLocalTime(d2r_memory *mem, uint32_t systemtime);

/* Locale / code pages (minimal, ASCII/Latin-1). */
uint32_t d2r_GetOEMCP(void);
int      d2r_IsValidCodePage(uint32_t code_page);
/* CompareStringA → CSTR_LESS_THAN(1)/EQUAL(2)/GREATER_THAN(3). */
#define D2R_NORM_IGNORECASE 0x00000001u
int32_t  d2r_CompareStringA(uint32_t locale, uint32_t flags, const char *s1,
                             int32_t len1, const char *s2, int32_t len2);

/* System-ish queries with fixed, deterministic answers. */
#define D2R_DRIVE_UNKNOWN     0u
#define D2R_DRIVE_FIXED       3u
#define D2R_DRIVE_CDROM       5u
uint32_t d2r_GetDriveTypeA(const char *root);
/* GetDiskFreeSpaceA: guest DWORD outputs (0 = NULL); reports ~2 GiB free. */
int      d2r_GetDiskFreeSpaceA(d2r_memory *mem, const char *root,
                               uint32_t sectors_per_cluster,
                               uint32_t bytes_per_sector,
                               uint32_t free_clusters,
                               uint32_t total_clusters);
/* GetComputerNameA(lpBuffer, lpnSize guest): fixed name "D2RECOMP". */
uint32_t d2r_GetComputerNameA(d2r_memory *mem, uint32_t buffer,
                              uint32_t size_addr);
uint32_t d2r_GetWindowsDirectoryA(d2r_memory *mem, uint32_t buffer,
                                  uint32_t size);
uint32_t d2r_GetTempPathA(d2r_memory *mem, uint32_t buffer, uint32_t size);
/* GetTempFileNameA: creates the file under the sandbox root. */
uint32_t d2r_GetTempFileNameA(d2r_memory *mem, const char *path,
                              const char *prefix, uint32_t unique,
                              uint32_t buffer);

/* GetProfileInt/String = GetPrivateProfile* against "win.ini". */
uint32_t d2r_GetProfileIntA(d2r_memory *mem, const char *section,
                            const char *key, int32_t default_value);
uint32_t d2r_GetProfileStringA(d2r_memory *mem, const char *section,
                               const char *key, const char *default_value,
                               uint32_t buffer, uint32_t size);

/* File management under the same sandbox + case-insensitive resolution. */
int      d2r_DeleteFileA(const char *name);
int      d2r_SetEndOfFile(uint32_t handle);
int      d2r_CreateDirectoryA(const char *name);
int      d2r_RemoveDirectoryA(const char *name);
int      d2r_MoveFileA(const char *from, const char *to);
#define D2R_FILE_ATTRIBUTE_NORMAL    0x00000080u
#define D2R_FILE_ATTRIBUTE_DIRECTORY 0x00000010u
uint32_t d2r_GetFileAttributesA(const char *name);

/* NLS: ASCII / Latin-1 (CP 1252 / 28591; 0 = ACP, 1 = OEM → 1252). */
uint32_t d2r_GetACP(void);
/* GetCPInfo(CodePage, lpCPInfo) — 20-byte x86 CPINFO, single byte. */
int      d2r_GetCPInfo(d2r_memory *mem, uint32_t code_page, uint32_t cpinfo);
/* MultiByteToWideChar: source bytes are a HOST buffer (thunk-marshaled),
 * destination is the guest buffer. cb/cch of -1 means "NUL-terminated".
 * cch 0 → returns the required length. Byte↔wchar via Latin-1 plus the
 * printable CP1252 0x80-0x9F glyphs (€‚ƒ…), documented in SHIMS.md. */
int      d2r_MultiByteToWideChar(d2r_memory *mem, uint32_t code_page,
                                 uint32_t flags, const uint8_t *mbs,
                                 int32_t cb_mbs, uint32_t wcs, int32_t cch_wcs);
int      d2r_WideCharToMultiByte(d2r_memory *mem, uint32_t code_page,
                                 uint32_t flags, const uint16_t *wcs,
                                 int32_t cch_wcs, uint32_t mbs, int32_t cb_mbs,
                                 const uint8_t *default_char,
                                 int *used_default_char);
/* LCMapStringA: LCMAP_LOWERCASE/UPPERCASE only (ASCII case folding);
 * sort keys and locale-aware folds are not supported at M1. */
#define D2R_LCMAP_LOWERCASE 0x00000100u
#define D2R_LCMAP_UPPERCASE 0x00000200u
#define D2R_LCMAP_SORTKEY   0x00000400u /* unsupported → 0 */
int      d2r_LCMapStringA(d2r_memory *mem, uint32_t locale, uint32_t flags,
                          const char *src, int32_t src_len, uint32_t dst,
                          int32_t dst_len);
/* GetStringTypeA: fills 16-bit CT_CTYPE1 words (C1_* bit mask) into the
 * guest buffer. src_len -1 includes the NUL, typed 0 like Win32. */
int      d2r_GetStringTypeA(d2r_memory *mem, uint32_t locale, const char *src,
                            int32_t src_len, uint32_t wtypes);

/* GetPrivateProfileInt/String + WritePrivateProfileString: real INI files
 * under the sandbox root (section/key/values case-insensitive, surrounding
 * double quotes stripped, ';'/'#' comment lines skipped). Writing NULL
 * value deletes the key; NULL key deletes the section. */
uint32_t d2r_GetPrivateProfileIntA(d2r_memory *mem, const char *section,
                                   const char *key, int32_t default_value,
                                   const char *filename);
uint32_t d2r_GetPrivateProfileStringA(d2r_memory *mem, const char *section,
                                      const char *key,
                                      const char *default_value,
                                      uint32_t buffer, uint32_t size,
                                      const char *filename);
int      d2r_WritePrivateProfileStringA(d2r_memory *mem, const char *section,
                                        const char *key, const char *value,
                                        const char *filename);

/* ------------------------------------------------------------------ */
/* I/O completion ports + overlapped socket I/O                        */
/*                                                                     */
/* 1.14b's TCP/IP game server (QServerNT) associates accepted SOCKETs  */
/* with a completion port, issues ReadFile/WriteFile with an           */
/* OVERLAPPED on them (expects FALSE + ERROR_IO_PENDING) and reaps     */
/* completions with GetQueuedCompletionStatus. The engine below runs   */
/* one host I/O thread (poll + non-blocking recv/send) that writes the */
/* guest buffer and OVERLAPPED.Internal/InternalHigh, signals hEvent   */
/* through the event hook, and posts a packet to the associated port.  */
/* The socket lane maps SOCKET -> host fd through the resolver; with   */
/* no resolver every handle is "not a socket" (ERROR_NOT_SUPPORTED     */
/* stays the files lane's answer). Ports are D2R_IOCP_HANDLE_BASE|slot. */
/* ------------------------------------------------------------------ */

#define D2R_IOCP_HANDLE_BASE        0x494F0000u /* "IO" | slot */
#define D2R_ERROR_IO_PENDING        997u
#define D2R_ERROR_OPERATION_ABORTED 995u
#define D2R_ERROR_NETNAME_DELETED   64u   /* connection reset/aborted */
#define D2R_ERROR_ABANDONED_WAIT_0  735u  /* port closed under a waiter */
#define D2R_ERROR_NOT_SUPPORTED_IO  50u   /* ERROR_NOT_SUPPORTED */
/* NTSTATUS values stored in OVERLAPPED.Internal */
#define D2R_STATUS_SUCCESS           0x00000000u
#define D2R_STATUS_PENDING           0x00000103u
#define D2R_STATUS_CANCELLED         0xC0000120u
#define D2R_STATUS_CONNECTION_RESET  0xC000020Du

/* CreateIoCompletionPort(FileHandle, ExistingCompletionPort,
 * CompletionKey, NumberOfConcurrentThreads). FileHandle
 * INVALID_HANDLE_VALUE with port 0 creates a port; a file/socket handle
 * with port 0 creates one and associates; with an existing port it
 * associates and returns that port. A handle may be associated once
 * (ERROR_INVALID_PARAMETER after); an unknown port is
 * ERROR_INVALID_PARAMETER; INVALID_HANDLE_VALUE with a port is
 * ERROR_INVALID_PARAMETER. Returns 0 on failure. */
uint32_t d2r_CreateIoCompletionPort(uint32_t file, uint32_t existing_port,
                                    uint32_t key, uint32_t threads);
/* GetQueuedCompletionStatus with host outputs. Dequeued success: 1 and
 * all outputs set. Dequeued failed I/O: 0, outputs set (*ov != 0),
 * LastError = the I/O error. Timeout: 0, *ov = 0, WAIT_TIMEOUT (258).
 * Bad port: 0, *ov = 0, ERROR_INVALID_HANDLE. Port closed while
 * waiting: 0, *ov = 0, ERROR_ABANDONED_WAIT_0. */
int      d2r_GetQueuedCompletionStatus(uint32_t port, uint32_t *bytes,
                                       uint32_t *key, uint32_t *ov,
                                       uint32_t timeout_ms);
/* PostQueuedCompletionStatus (not a 1.14b import; tests + host use). */
int      d2r_PostQueuedCompletionStatus(uint32_t port, uint32_t bytes,
                                        uint32_t key, uint32_t ov);
int      d2r_iocp_is_port(uint32_t handle);
/* CloseHandle path for ports: wakes waiters (ABANDONED_WAIT_0) and drops
 * queued packets. Returns 1 closed, 0 not a port. */
int      d2r_iocp_close_port(uint32_t handle);

/* Overlapped ReadFile/WriteFile on a socket handle. Always asynchronous:
 * returns ERROR_IO_PENDING after writing OVERLAPPED.Internal =
 * STATUS_PENDING, InternalHigh = 0 (Win32 may also complete inline; the
 * pending answer is always legal and the game handles it). A write
 * copies the guest buffer now and completes after every byte is sent; a
 * read completes with whatever recv returns (0 = orderly close).
 * Returns ERROR_NOT_SUPPORTED_IO when `handle` is not a socket, else
 * ERROR_IO_PENDING or a Win32 error (INVALID_PARAMETER for an unmapped
 * buffer/OVERLAPPED, a non-writable nonempty read destination, or a
 * non-readable nonempty write source). Buffer permission rejection precedes
 * allocation, source copying, pending status and socket I/O;
 * it leaves OVERLAPPED, events and completion queues untouched. The files
 * adapter translates INVALID_PARAMETER to ERROR_NOACCESS. Empty reads/writes do
 * not require a buffer. This submission check does not pin guest storage:
 * callers must retain the arena and stable mappings/permissions until all
 * completion/cancellation guest accesses finish. OVERLAPPED permissions
 * are not preflighted here.
 * A completion packet is reserved before acceptance;
 * allocation failure returns NOT_ENOUGH_MEMORY without modifying OVERLAPPED
 * or issuing socket I/O. Completion/cancellation never allocates a packet. */
uint32_t d2r_overlapped_start(d2r_memory *mem, uint32_t handle, int write,
                              uint32_t buffer, uint32_t length, uint32_t ov);
/* The socket lane: SOCKET -> host fd (-1 = not a socket). NULL clears. */
void     d2r_overlapped_set_socket_resolver(int (*host_fd)(uint32_t handle));
/* The sync lane: signal a guest event handle (OVERLAPPED.hEvent). */
void     d2r_overlapped_set_event_hook(int (*set_event)(uint32_t handle));
/* Called by the socket lane BEFORE it closes the fd behind `handle`:
 * every pending op completes with ERROR_OPERATION_ABORTED, the port
 * association is dropped, and on return the I/O thread no longer uses
 * the fd. Safe to call for handles with nothing pending. */
void     d2r_overlapped_cancel_handle(uint32_t handle);
/* Pending overlapped ops (diagnostics/tests). */
uint32_t d2r_overlapped_pending(void);
/* Tests/teardown: cancel everything, close every port, stop the thread. */
void     d2r_iocp_reset(void);

/* ------------------------------------------------------------------ */
/* Error state (TEB.LastErrorValue)                                    */
/* ------------------------------------------------------------------ */

uint32_t d2r_GetLastError(void);
void     d2r_SetLastError(uint32_t error);

/* ================================================================== */
/* WIN32 IMPORT-BINDING ALIASES                                        */
/*                                                                     */
/* Thin #defines mapping the names the lifted modules actually import  */
/* onto d2r_ symbols. Nothing here declares new storage or functions.  */
/* Set D2R_NO_WIN32_ALIASES to compile this header against real        */
/* Windows SDK headers (side-by-side check builds).                    */
/* ================================================================== */
#ifndef D2R_NO_WIN32_ALIASES

/* --- kernel32: heap / process --- */
#define HeapCreate               d2r_HeapCreate
#define HeapDestroy              d2r_HeapDestroy
#define GetProcessHeap           d2r_GetProcessHeap
#define HeapAlloc                d2r_HeapAlloc
#define HeapReAlloc              d2r_HeapReAlloc
#define HeapFree                 d2r_HeapFree
#define HeapSize                 d2r_HeapSize
#define GlobalAlloc              d2r_GlobalAlloc
#define GlobalReAlloc            d2r_GlobalReAlloc
#define GlobalFree               d2r_GlobalFree
#define GlobalLock               d2r_GlobalLock
#define GlobalUnlock             d2r_GlobalUnlock
#define GlobalSize               d2r_GlobalSize
#define LocalAlloc               d2r_LocalAlloc
#define LocalFree                d2r_LocalFree
#define LocalReAlloc             d2r_LocalReAlloc
#define LocalSize                d2r_LocalSize
#define LocalLock                d2r_LocalLock
#define LocalUnlock              d2r_LocalUnlock
#define GetCurrentProcessId      d2r_GetCurrentProcessId
#define GetCurrentThreadId       d2r_GetCurrentThreadId
#define GetCurrentProcess        d2r_GetCurrentProcess
#define GetCurrentThread         d2r_GetCurrentThread
#define GetVersion               d2r_GetVersion

/* --- kernel32: synchronization / error state --- */
#define CRITICAL_SECTION         d2r_critical_section
#define InitializeCriticalSection d2r_InitializeCriticalSection
#define InitializeCriticalSectionAndSpinCount \
                                 d2r_InitializeCriticalSectionAndSpinCount
#define SetCriticalSectionSpinCount d2r_SetCriticalSectionSpinCount
#define DeleteCriticalSection    d2r_DeleteCriticalSection
#define EnterCriticalSection     d2r_EnterCriticalSection
#define LeaveCriticalSection     d2r_LeaveCriticalSection
#define TryEnterCriticalSection  d2r_TryEnterCriticalSection
#define CreateEventW             d2r_CreateEventW
#define CreateEventA             d2r_CreateEventA
#define SetEvent                 d2r_SetEvent
#define ResetEvent               d2r_ResetEvent
#define WaitForSingleObject      d2r_WaitForSingleObject
#define SetLastError             d2r_SetLastError
#define GetLastError             d2r_GetLastError
#define VirtualAlloc             d2r_VirtualAlloc
#define VirtualFree              d2r_VirtualFree
#define VirtualProtect           d2r_VirtualProtect
#define VirtualQuery             d2r_VirtualQuery
#define MEM_COMMIT               D2R_MEM_COMMIT
#define MEM_RESERVE              D2R_MEM_RESERVE
#define MEM_DECOMMIT             D2R_MEM_DECOMMIT
#define MEM_RELEASE              D2R_MEM_RELEASE
#define MEM_FREE                 D2R_MEM_FREE
#define MEM_PRIVATE              D2R_MEM_PRIVATE
#define MEM_MAPPED               D2R_MEM_MAPPED
#define MEM_IMAGE                D2R_MEM_IMAGE
#define PAGE_NOACCESS            D2R_PAGE_NOACCESS
#define PAGE_READONLY            D2R_PAGE_READONLY
#define PAGE_READWRITE           D2R_PAGE_READWRITE
#define PAGE_WRITECOPY           D2R_PAGE_WRITECOPY
#define PAGE_EXECUTE             D2R_PAGE_EXECUTE
#define PAGE_EXECUTE_READ        D2R_PAGE_EXECUTE_READ
#define PAGE_EXECUTE_READWRITE   D2R_PAGE_EXECUTE_READWRITE
#define PAGE_EXECUTE_WRITECOPY   D2R_PAGE_EXECUTE_WRITECOPY

/* --- kernel32: threads --- */
#define CREATE_SUSPENDED         D2R_CREATE_SUSPENDED
#define STILL_ACTIVE             D2R_STILL_ACTIVE
#define CreateThread             d2r_CreateThread
#define ExitThread               d2r_ExitThread
#define GetExitCodeThread        d2r_GetExitCodeThread
#define SuspendThread            d2r_SuspendThread
#define ResumeThread             d2r_ResumeThread
#define SetThreadPriority        d2r_SetThreadPriority
#define WaitForSingleObjectEx    d2r_WaitForObject

/* --- kernel32: file enumeration --- */
#define FIND_DATA_SIZE           D2R_FIND_DATA_SIZE
#define FILE_ATTRIBUTE_ARCHIVE   D2R_FILE_ATTRIBUTE_ARCHIVE
#define FindFirstFileA           d2r_FindFirstFileA
#define FindNextFileA            d2r_FindNextFileA
#define FindClose                d2r_FindClose

/* --- kernel32 / winmm: time --- */
#define GetTickCount             d2r_GetTickCount
#define timeGetTime              d2r_timeGetTime
#define QueryPerformanceCounter  d2r_QueryPerformanceCounter
#define QueryPerformanceFrequency d2r_QueryPerformanceFrequency
#define Sleep                    d2r_Sleep
#define GetSystemTimeAsFileTime  d2r_GetSystemTimeAsFileTime
#define GetSystemTime            d2r_GetSystemTime
#define GetLocalTime             d2r_GetLocalTime

/* --- kernel32: CRT-startup / process / module --- */
#define GetCommandLineA          d2r_GetCommandLineA
#define GetModuleHandleA         d2r_GetModuleHandleA
#define GetModuleFileNameA       d2r_GetModuleFileNameA
#define GetStartupInfoA          d2r_GetStartupInfoA
#define GetVersionExA            d2r_GetVersionExA
#define GetSystemInfo            d2r_GetSystemInfo
#define GetFileType              d2r_GetFileType
#define SetHandleCount           d2r_SetHandleCount
#define OutputDebugStringA       d2r_OutputDebugStringA
#define SetUnhandledExceptionFilter d2r_SetUnhandledExceptionFilter
#define UnhandledExceptionFilter d2r_UnhandledExceptionFilter
#define IsDebuggerPresent        d2r_IsDebuggerPresent
#define IsBadReadPtr             d2r_IsBadReadPtr
#define IsBadWritePtr            d2r_IsBadWritePtr
#define IsBadCodePtr             d2r_IsBadCodePtr
#define IsBadStringPtrA          d2r_IsBadStringPtrA
#define InterlockedIncrement     d2r_InterlockedIncrement
#define InterlockedDecrement     d2r_InterlockedDecrement
#define InterlockedExchange      d2r_InterlockedExchange
#define InterlockedExchangeAdd   d2r_InterlockedExchangeAdd
#define InterlockedCompareExchange d2r_InterlockedCompareExchange
#define FlushInstructionCache    d2r_FlushInstructionCache
#define RtlUnwind                d2r_RtlUnwind
#define SetErrorMode             d2r_SetErrorMode
#define FatalAppExitA            d2r_FatalAppExitA

/* --- kernel32: console / std handles --- */
#define GetStdHandle             d2r_GetStdHandle
#define SetStdHandle             d2r_SetStdHandle
#define SetConsoleCtrlHandler    d2r_SetConsoleCtrlHandler
#define GetConsoleCP             d2r_GetConsoleCP
#define GetConsoleOutputCP       d2r_GetConsoleOutputCP
#define GetConsoleMode           d2r_GetConsoleMode
#define WriteConsoleA            d2r_WriteConsoleA
#define WriteConsoleW            d2r_WriteConsoleW

/* --- kernel32: environment --- */
#define GetEnvironmentStrings    d2r_GetEnvironmentStringsA
#define GetEnvironmentStringsA   d2r_GetEnvironmentStringsA
#define FreeEnvironmentStringsA  d2r_FreeEnvironmentStringsA
#define GetEnvironmentVariableA  d2r_GetEnvironmentVariableA
#define SetEnvironmentVariableA  d2r_SetEnvironmentVariableA

/* --- kernel32: NLS / code pages --- */
#define GetACP                   d2r_GetACP
#define GetOEMCP                 d2r_GetOEMCP
#define IsValidCodePage          d2r_IsValidCodePage
#define GetCPInfo                d2r_GetCPInfo
#define MultiByteToWideChar      d2r_MultiByteToWideChar
#define WideCharToMultiByte      d2r_WideCharToMultiByte
#define LCMapStringA             d2r_LCMapStringA
#define CompareStringA           d2r_CompareStringA
#define GetStringTypeA           d2r_GetStringTypeA

/* --- kernel32: profiles --- */
#define GetPrivateProfileIntA    d2r_GetPrivateProfileIntA
#define GetPrivateProfileStringA d2r_GetPrivateProfileStringA
#define WritePrivateProfileStringA d2r_WritePrivateProfileStringA
#define GetProfileIntA           d2r_GetProfileIntA
#define GetProfileStringA        d2r_GetProfileStringA

/* --- kernel32: system / paths / drives --- */
#define GetDriveTypeA            d2r_GetDriveTypeA
#define GetDiskFreeSpaceA        d2r_GetDiskFreeSpaceA
#define GetComputerNameA         d2r_GetComputerNameA
#define GetWindowsDirectoryA     d2r_GetWindowsDirectoryA
#define GetTempPathA             d2r_GetTempPathA
#define GetTempFileNameA         d2r_GetTempFileNameA

/* --- kernel32: files --- */
#define HANDLE                   d2r_HANDLE
#define CreateFileW              d2r_CreateFileW
#define CreateFileA              d2r_CreateFileA
#define ReadFile                 d2r_ReadFile
#define WriteFile                d2r_WriteFile
#define SetFilePointer           d2r_SetFilePointer
#define SetEndOfFile             d2r_SetEndOfFile
#define GetFileSize              d2r_GetFileSize
#define GetFileTime              d2r_GetFileTime
#define SetFileTime              d2r_SetFileTime
#define FlushFileBuffers         d2r_FlushFileBuffers
#define CloseHandle              d2r_CloseHandle
#define DeleteFileA              d2r_DeleteFileA
#define CreateDirectoryA         d2r_CreateDirectoryA
#define RemoveDirectoryA         d2r_RemoveDirectoryA
#define MoveFileA                d2r_MoveFileA
#define GetFileAttributesA       d2r_GetFileAttributesA

/* --- advapi32: registry --- */
#define HKEY                     uint32_t
#define HKEY_CURRENT_USER        D2R_HKEY_CURRENT_USER
#define HKEY_LOCAL_MACHINE       D2R_HKEY_LOCAL_MACHINE
#define HKEY_CLASSES_ROOT        D2R_HKEY_CLASSES_ROOT
#define HKEY_USERS               D2R_HKEY_USERS
#define HKEY_CURRENT_CONFIG      D2R_HKEY_CURRENT_CONFIG
#define REG_SZ                   D2R_REG_SZ
#define REG_EXPAND_SZ            D2R_REG_EXPAND_SZ
#define REG_BINARY               D2R_REG_BINARY
#define REG_DWORD                D2R_REG_DWORD
#define RegOpenKeyExA            d2r_RegOpenKeyExA
#define RegCreateKeyExA          d2r_RegCreateKeyExA
#define RegQueryValueExA         d2r_RegQueryValueExA
#define RegSetValueExA           d2r_RegSetValueExA
#define RegCloseKey              d2r_RegCloseKey

/* --- kernel32 CRT-ish string imports → libc (no d2r_ wrapper needed) ---
 * lstrlenA/W → strlen/wcslen, lstrcpyA → strcpy, lstrcatA → strcat.
 * The lifter binds these import names straight to libc symbols; they are
 * listed in SHIMS.md rather than aliased here to keep <string.h>/<wchar.h>
 * out of this header. */

#endif /* D2R_NO_WIN32_ALIASES */

#ifdef __cplusplus
}
#endif
#endif /* D2R_WINSHIM_H */
