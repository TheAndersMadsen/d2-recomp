# File adapter output preflight

`kernel32_files_adapters.c` uses `d2r_mem_can_access` before synchronous
file I/O or enumeration can consume input and before writing guest outputs.
Invalid ranges return the existing API failure sentinel with
`ERROR_NOACCESS` (998), incrementing the existing bad-pointer counter.
Registration names, argument counts, calling conventions and public ABI are
unchanged. Inherited dirty seek/error handling is preserved.

Permission requirements:

- ReadFile destination, ReadFile/WriteFile count, GetFileSize high word,
  FindFirstFileA/FindNextFileA find data, and GetCurrentDirectoryA output:
  WRITE across the entire output range.
- SetFilePointer high word: READ and WRITE, before reading it or seeking.
- WriteFile source: READ. Existing string input handling is unchanged.

ReadFile/WriteFile still zero a valid count output first. A bad data buffer
can therefore leave that count zero; it cannot consume synchronous disk I/O.
Optional NULL count/high-word pointers remain optional. Zero-byte disk I/O
still ignores the data pointer. GetCurrentDirectoryA size queries still return
the required length without checking or touching the unused destination.
The address-space predicate checks wide address arithmetic and all touched
pages, so a writable prefix does not admit a protected suffix or wraparound.
Guarded writes remain in place after preflight.

## Evidence

`tests/astra_wave17/file_access_test.c` reuses the existing independently
authored synthetic PE/IAT fixture from
`tests/claude_wave4/kernel32_files_test.c`, renaming its historical main
without executing it. Every new import call exercises dispatcher stdcall
ESP/EIP checks. The test uses real guest arena protections and actual host
files in a unique ignored sandbox, with a counting memory-trap hook.

Against the captured inherited adapter:

```text
protected read: result=1 error=0 traps=1 cursor=4 count=4
file_access_test: 313 checks, 67 failures
```

Against the fixed adapter, separately compiled with GCC and Clang,
C11/O1/Wall/Wextra/Werror:

```text
protected read: result=0 error=998 traps=0 cursor=0 count=0
file_access_test: 313 checks, 0 failures
```

Coverage includes protected count/high-word outputs; rejected writes preserving
file contents/size/cursor; RW-to-RO and unmapped ranges; NULL and zero lengths;
UINT32_MAX length/address overflow; exact RW and 4-GiB endpoints; read-only
WriteFile input; and failed FindNextFileA preserving the next enumeration item.

Private commands from repository root (frozen inputs, sequential nice10 builds):

```sh
python3 build/w17-file-preflight/verify.py negative
python3 build/w17-file-preflight/verify.py positive
python3 build/w17-file-preflight/verify.py legacy
python3 tools/repo_guard.py tree
```

Snapshot: `build/w17-file-preflight/preflight-5a2fpppi`.
`baseline.json` records inherited hashes; `inherited-files.c` retains the
pre-change adapter; `frozen-sha256.json` hashes tested inputs. Each run gets a
unique output directory and command/output logs. Verification checks frozen
hashes before compiling. `drift.json` records live differences.

## Integration and limits

The old standalone suite currently has exactly two stale expectations:
`tests/claude_wave4/kernel32_files_test.c:400` expects a protected-page trap,
and line 409 expects cursor 9 after the consumed read. Root/fixture owner must
replace the protected read block with FALSE/NOACCESS/no-trap/count-zero checks
and change the subsequent cursor expectation to 5. The legacy verification
lane records the actual failure (517 checks, 2 failures, 117 shim calls);
its expected nonzero exit is evidence, not aggregate acceptance. Also update
the old guarded-store-trap description in KERNEL32_FILES.md and register the
new test in the build/test catalogue through its owner. These paths were not
edited. Broad builds/boot are reserved to w17-world.

Mapping/protection changes must remain serialized through the subsequent
access. Preflight neither pins guest pages nor closes concurrent protection
races. Socket OVERLAPPED data/status validation, completion-time protection
and lifetime remain winshim-owned; this change only protects the immediate
optional byte-count output for those calls. No host fault containment,
Windows differential conformance, gameplay, device, or determinism claim.

Unresolved predecessor objections retained: port token/generation validation,
concurrency enforcement, async writable preflight, event reset, full NTSTATUS
mapping, and quiescent reset remain open. DSOUND ordinal catalogue acceptance
still needs pinned source/SDK provenance; root owns a fresh aggregate gate.
The old sync/files failure allegation was already superseded by predecessor
final evidence, not by this focused suite. World/save provider-capacity
failures supplied no implementation; D2.LNG flags2/error126 is inherited world
blocker context, not a new boot observation from this task.
