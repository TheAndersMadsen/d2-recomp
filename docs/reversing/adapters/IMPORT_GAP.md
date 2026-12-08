# Import gap lane

## Baseline: exact 74 unbound imports

`build/orch-boot-1007/entry.stdout.txt` and the initial reproduction with
`python3 tools/recomp/run_boot.py --no-run --out build/sol-import-gap` both
reported `PREFLIGHT imports=334 bound=260 unbound=74`.
“Unbound” includes registered imports rejected by the linked contract table.
The inventory below preserves that baseline; it is not the remaining-gap list.

Classification: **needed-for-boot** means listed in `required_imports.txt`,
including diag-only paths. It is static reachability, not proof of execution.
**later** means absent from this boot slice and potentially needed subsequently.
**never** means excluded from the present native boot/shell policy, not proof
that no game caller can ever reach it. No service imports occur among these 74.

### KERNEL32 (45)

| Import | Class | Reason / disposition |
|---|---|---|
| `GetQueuedCompletionStatus` | later | asynchronous completion queue needs a host-backed lifetime model |
| `CreateIoCompletionPort` | later | asynchronous completion queue needs a host-backed lifetime model |
| `GetPrivateProfileIntA` | needed-for-boot | `config_load` / core in required imports; supplied by `import_gap` |
| `SetEnvironmentVariableA` | later | outside declared startup slice; supplied by `import_gap` |
| `SetEndOfFile` | needed-for-boot | `fog_init` / core in required imports; supplied by `import_gap` |
| `GetTimeFormatA` | later | locale/date formatting beyond current startup slice |
| `DeleteFileA` | needed-for-boot | `fog_init` / core in required imports; supplied by `import_gap` |
| `CreateDirectoryA` | needed-for-boot | `version_paths` / core in required imports; supplied by `import_gap` |
| `RemoveDirectoryA` | later | outside declared startup slice; supplied by `import_gap` |
| `MoveFileA` | later | outside declared startup slice; supplied by `import_gap` |
| `GetComputerNameA` | needed-for-boot | `fog_init` / core in required imports; supplied by `import_gap` |
| `DuplicateHandle` | needed-for-boot | `fog_init` / diag in required imports; supplied by `import_gap` |
| `InterlockedDecrement` | needed-for-boot | `crt_entry` / core in required imports; already registered by `kernel32_sync`, stale library contract rejects binding |
| `InterlockedIncrement` | needed-for-boot | `crt_entry` / core in required imports; already registered by `kernel32_sync`, stale library contract rejects binding |
| `GetThreadContext` | needed-for-boot | `fog_init` / diag in required imports; supplied by `import_gap` |
| `GetEnvironmentVariableA` | needed-for-boot | `fog_init` / diag in required imports; supplied by `import_gap` |
| `GetDiskFreeSpaceA` | needed-for-boot | `mpq_load` / core in required imports; supplied by `import_gap` |
| `GetVolumeInformationA` | needed-for-boot | `mpq_load` / core in required imports; supplied by `import_gap` |
| `GetDriveTypeA` | needed-for-boot | `mpq_load` / core in required imports; supplied by `import_gap` |
| `GetFileTime` | later | file timestamp query requires handle metadata |
| `UnmapViewOfFile` | later | file-mapping lifecycle is not implemented |
| `FreeResource` | later | PE resource lifetime model is not implemented |
| `SizeofResource` | later | PE resource parser is not implemented |
| `LockResource` | later | PE resource parser is not implemented |
| `LoadResource` | later | PE resource parser is not implemented |
| `FindResourceA` | later | PE resource parser is not implemented |
| `MapViewOfFile` | later | file-mapping lifecycle is not implemented |
| `CreateFileMappingA` | later | file-mapping lifecycle is not implemented |
| `GetDateFormatA` | later | locale/date formatting beyond current startup slice |
| `CreateProcessA` | later | guest subprocess launch is outside this lane |
| `GetTempFileNameA` | later | outside declared startup slice; supplied by `import_gap` |
| `GetTempPathA` | later | outside declared startup slice; supplied by `import_gap` |
| `ReadProcessMemory` | never | debugger/process inspection; unavailable in the native guest model |
| `FlushInstructionCache` | never | debug/dynamic native-code path; lifted C is not executable guest memory |
| `GetWindowsDirectoryA` | later | outside declared startup slice; supplied by `import_gap` |
| `GetLogicalDriveStringsA` | needed-for-boot | `mpq_load` / core in required imports; supplied by `import_gap` |
| `InterlockedCompareExchange` | later | outside declared startup slice; already registered by `kernel32_sync`, stale library contract rejects binding |
| `InterlockedExchange` | later | outside declared startup slice; already registered by `kernel32_sync`, stale library contract rejects binding |
| `SetFileTime` | later | file timestamp mutation requires handle metadata |
| `GetProfileStringA` | later | outside declared startup slice; supplied by `import_gap` |
| `RtlUnwind` | later | outside declared startup slice; supplied by `import_gap` |
| `GetFullPathNameA` | needed-for-boot | `mpq_load` / core in required imports; supplied by `import_gap` |
| `FatalAppExitA` | never | fatal diagnostic path; intentionally retain a loud unbound trap |
| `SetConsoleCtrlHandler` | never | console-control callback path outside the native shell boot plan |
| `GetPrivateProfileStringA` | needed-for-boot | `config_load` / core in required imports; supplied by `import_gap` |

### WS2_32 (24)

| Import | Class | Reason / disposition |
|---|---|---|
| `#9` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#10` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#11` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#3` | needed-for-boot | `fog_init` / core in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#112` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#2` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#13` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#1` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#6` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#21` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#18` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#15` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#57` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#52` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#5` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#4` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#151` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#19` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#16` | later | outside declared startup slice; networking; already registered by `socket_stub`, stale library contract rejects binding |
| `#23` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#111` | needed-for-boot | `main_menu` / core in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#12` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#115` | needed-for-boot | `fog_init` / diag in required imports; already registered by `socket_stub`, stale library contract rejects binding |
| `#116` | needed-for-boot | `fog_init` / core in required imports; already registered by `socket_stub`, stale library contract rejects binding |

### DSOUND (2)

| Import | Class | Reason / disposition |
|---|---|---|
| `#1` | later | native audio replacement; ordinal ABI still unknown |
| `#2` | later | native audio replacement; ordinal ABI still unknown |

### ijl11 (3)

| Import | Class | Reason / disposition |
|---|---|---|
| `#2` | later | JPEG codec; ordinal ABI still unknown |
| `#3` | later | JPEG codec; ordinal ABI still unknown |
| `#5` | later | JPEG codec; ordinal ABI still unknown |

## Interlocked root cause

There is no missing Interlocked registration. The committed sync lane registers
Increment/Decrement/Exchange/CompareExchange with verified stdcall counts
1/1/2/3. Registering them here would duplicate ownership and cannot repair an
unknown-convention catalogue row. The initial probe recorded all four `REG`
lines followed by `rejected lane=kernel32_sync`.

`build/game/src/contracts.c` and its archived object still contain
`D2R_CONTRACT_UNKNOWN` for those four imports and all 24 WS2 ordinals.
The current JSON catalogue verifies them, but the probe installs the table
exported by the linked library. The generated contract object must be rebuilt
and re-archived by the game-build owner. No committed lane was edited.

## Implementation and limits

`d2r_register_import_gap(void)` registers 22 verified KERNEL32 stdcall rows.
The exported inventory is `d2r_import_gap_table`. Every row has an adapter
behavior test and contract-checked synthetic PE dispatcher calls verifying
EAX, EIP and exact ESP advancement. Strings are bounded copied host allocations;
guest pointers are never cast to host addresses. Outputs use guarded writes.
Mapped read-only outputs trap on writes; no non-trapping write-permission
query is available. Invalid/unmapped input strings fail with error 87;
strings are limited to 32767 bytes plus NUL. NULL is forwarded as optional
to the underlying body, whose documented validation/deviations still apply.

File creation/deletion/directory operations and MoveFileA share the existing
`d2r_kernel32_files_full_path` resolver, so they honor its guest cwd policy.
GetFullPathNameA uses that resolver, returns required size including NUL when
too small, and writes the file-part guest pointer only on success.
This lane links against `kernel32_files_adapters.c`; combined production builds
also link its sync dependency. The standalone test uses the files-test convention
of a not-owned CloseHandle event stub.

GetLogicalDriveStringsA exposes one deterministic drive, `C:\`, as a double-NUL
terminated 5-byte list (success length 4). GetVolumeInformationA reports
D2RECOMP / NTFS, serial 0x443252, maximum component 255, flags 2
(case-preserved names). These are virtual compatibility facts, not host discovery.
A too-small volume/filesystem output returns error 122 before writes.
GetThreadContext and DuplicateHandle deliberately return FALSE / error 120
(CALL_NOT_IMPLEMENTED), leaving outputs untouched. They are diag-only boot
imports; registration supplies a documented failure model, not those facilities.
RtlUnwind forwards the existing logged no-op; it does not implement SEH unwind.
Profile/environment/system bodies retain SHIMS.md deviations.
GetTempPathA and GetWindowsDirectoryA correct the raw shim buffer protocol:
size queries return required bytes including NUL, short buffers remain untouched,
and successful copies include the NUL with a return length excluding it.
Profile filenames and GetTempFileNameA retain the raw shim root-relative behavior;
they do not currently share the files lane guest cwd.

All boot-required entries in the original 74 now have a registration, including
the existing sync/socket lanes. Actual binding of the 28 older rejections still
requires the refreshed linked contract table. The other 24 baseline entries
remain unbound. No menu/gameplay, real networking or Apple execution is claimed.

## Verification

Build both standalone binaries with the following command (add
`-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`
for the sanitizer binary):

```sh
cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include \
 tests/claude_wave4/import_gap_test.c runtime/src/import_gap_adapters.c \
 runtime/src/kernel32_files_adapters.c runtime/src/dispatch.c \
 runtime/src/cpu.c runtime/src/pe_image.c runtime/src/winshim.c \
 runtime/src/address_space.c -pthread -o build/sol-import-gap-tests/plain
build/sol-import-gap-tests/plain
build/sol-import-gap-tests/sanitize
```

Both output:

```text
import_gap: PASS 22 adapters, 31 dispatcher calls, exact stdcall frames
```

Canonical library probe:

```sh
python3 tools/recomp/run_boot.py --plan entry --timeout 120 --out build/sol-import-gap
```

```text
lane import_gap        linked via d2r_register_import_gap() [extra lane]
build: ok; 0 warnings (0 in probe/lanes)
PREFLIGHT imports=334 bound=282 unbound=52
BLOCKER kind=cpu-trap pc=0068c9c9 where=0x0068c9c9 (f_0068c945+0x84, not an entry) what=unresolved control transfer to 0x0068c9fa (f_0068c9e2+0x18, not an entry) from 0x0068c9c9 (f_0068c945+0x84, not an entry)
```

The known lifter blocker is unchanged after 58 import calls. The run has
complete frozen provenance and no changed live inputs. No OVERRIDE lines.

## Private contract-refresh experiment

Only a private archive copy was changed; the canonical library was untouched.
The generated contract source came from `build_game.emit_contracts()` using
current metadata. The old archived member was removed, and the new object added:

```sh
python3 - <<'PYGEN'
from pathlib import Path
import sys
sys.path.insert(0, 'tools/recomp')
import build_game
Path('build/sol-import-gap-tests/contracts.c').write_text(build_game.emit_contracts())
PYGEN
cc -std=c11 -Wall -Wextra -Werror -Iruntime/include -c \
 build/sol-import-gap-tests/contracts.c -o build/sol-import-gap-tests/contracts.o
cp build/game/libgame114b.a build/sol-import-gap-tests/libgame-contracts.a
ar d build/sol-import-gap-tests/libgame-contracts.a contracts.c0a3f58a3e43.b62d4448560ef5bd291c.o
ar r build/sol-import-gap-tests/libgame-contracts.a build/sol-import-gap-tests/contracts.o
python3 tools/recomp/run_boot.py --plan entry --timeout 120 \
 --lib build/sol-import-gap-tests/libgame-contracts.a \
 --out build/sol-import-gap-fresh-contracts
```

The archived member filename above is specific to this observed old library;
inspect `ar t` before applying the procedure to a later snapshot.

```text
PREFLIGHT imports=334 bound=310 unbound=24
```

Same first blocker at 0x68c9c9, same 58 import calls. All boot-required baseline
imports bind in this private experiment. This establishes binding with refreshed
contracts, not execution of Interlocked or networking (the guest stops earlier).

`make poc test runtime` exited 0; retained terminal output included:

```text
PASS: recompiled x86 matched expectation
runtime dispatch: PASS
runtime pe_image: PASS
runtime winshim: PASS
```

`python3 tools/repo_guard.py tree`:

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

## PROPOSALS

* Game-build owner: regenerate and re-archive the contract object from current
  `metadata/win32-import-contracts.json`; this removes 28 stale rejections
  without any duplicate registrations.
* Existing lane owners: move file/path/profile rows to files and system/environment
  rows to process when coordinated; remove import_gap registration in the same
  change to avoid duplicates. Keep current ownership until that integration.
* Acceptance-auditor owner: add import_gap header/getter and registrar to its
  fixed lane inventory. Automatic boot-runner discovery already links it.
* Coordinate profile/temp filename cwd handling with the files resolver.
