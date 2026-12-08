# Resolved legacy x86 ABI contracts: Interlocked* and WS2_32 ordinals

Status: catalogue update verified 2026-10-07. This note records how the 28
previously unresolved import contracts in `metadata/win32-import-contracts.json`
were resolved, with the evidence chain for each decision. It changes no shim
implementation; adapter owners should consume the machine-readable handoff at
`build/glm-wave1/abi_contracts/verified_contracts.json` (generated, gitignored).

Before: 286 verified / 19 partial / 29 unverified; argument cleanup known for
301/334 imports.
After: **314 verified / 15 partial / 5 unverified; cleanup known for 329/334.**

Resolved rows (identities unchanged — the ws2_32 rows keep their ordinal
identity; no symbol aliases were invented):

- `KERNEL32!InterlockedIncrement`, `InterlockedDecrement`,
  `InterlockedExchange`, `InterlockedCompareExchange`: partial →
  **verified stdcall**, callee pops 4/4/8/12 bytes.
- All 24 `WS2_32` ordinal imports of the observed 1.14b image: unverified →
  **verified stdcall** with full parameter and return records.

The 15 remaining partial rows are the decorated Bink/Smacker vendor imports
(bytes known, prototypes not), and the 5 unverified rows are 2 DSOUND and 3
ijl11 ordinals. Their uncertainty is deliberately preserved.

## Interlocked*: cdecl intrinsics vs stdcall exports

Two facts that look contradictory and are not:

1. Microsoft's pinned SDK snapshot (`sdk:winnt.h`, win32metadata commit
   `75ec935a…`, sha256 `40401993…`) declares, **inside its `_X86_` branch**
   (lines 7415–7429 and 7721–7801), `InterlockedIncrement`,
   `InterlockedDecrement`, and `InterlockedCompareExchange` with
   `CDECL_NON_WVMPURE` (which expands to `__cdecl` unless `/clr:pure`) and
   `InterlockedExchange` with an explicit `__cdecl`. The same header maps the
   names to `_Interlocked*` compiler intrinsics. Those declarations describe
   the compiler-intrinsic interface; they do not establish the convention of
   a separately imported legacy kernel32 export.
2. The actual legacy kernel32.dll exports are **stdcall** (callee pops):
   - Wine `dlls/kernel32/kernel32.spec` (fetched 2026-10-07, sha256
     `7cefbcd4…`): `@ stdcall -arch=i386 InterlockedIncrement(ptr)` and the
     same for the other three.
   - ReactOS `dll/win32/kernel32/kernel32.spec` (fetched 2026-10-07, sha256
     `1eb08b05…`): identical i386-only stdcall lines.

Primary corroboration from the user-owned images (facts, no bytes copied):

- `Game.exe` (1.14b PC) rva `0x119a99`: the InterlockedCompareExchange caller
  supplies 12 argument bytes and returns without removing them itself.
- `Game.exe` rva `0x2bfc34`: the InterlockedIncrement caller relies on the
  callee to remove its four argument bytes.
- `Game.exe` rva `0x17a4b`: the InterlockedDecrement caller relies on the
  callee to remove its four argument bytes.
- `Game.exe` rva `0x2afe6c`: the InterlockedExchange caller relies on the
  callee to remove its eight argument bytes.

These are stack-discipline observations at the recorded addresses.
Instruction listings and scanner outputs remain in ignored `build/`.
An independent Opus review checked all four sites and accepted the ABI facts.
Root restored each symbol's original SDK locator after the maker had copied
InterlockedIncrement's locator into the other three records.

Shim consequence (`kernel32_sync`): register the four bodies as **stdcall
with 1/1/2/3 argument dwords** (callee-pop 4/4/8/12). Registering cdecl
(0 callee-pop) would desync the guest stack at exactly the boot-core sites
that block `crt_entry` today.

## WS2_32 ordinals: binding, signatures, discipline

The ordinal→export binding and argument counts are recorded from two
independently maintained spec tables that both carry explicit ordinals and
agree on every one of the 24:

- Wine `dlls/ws2_32/ws2_32.spec` (sha256 `55be2f33…`) and ReactOS
  `dll/win32/ws2_32/ws2_32.spec` (sha256 `13825bb6…`), both fetched
  2026-10-07 and byte-identical to the copies saved by the wave-4 socket
  task.
- Microsoft's pinned `sdk:WinSock2.h` (win32metadata commit `75ec935a…`,
  sha256 `26b18250…`) supplies every prototype; `WSAAPI`/`PASCAL` resolve to
  `__stdcall` through the already-pinned `sdk:minwindef.h`.
- mingw-w64's gendef-generated `lib32/ws2_32.def` at tag v12.0.0 (sha256
  `4701c2b5…`) lists each export with its real stdcall decoration
  (`accept@12`, `WSAStartup@8`, `__WSAFDIsSet@8`, …); all 24 `@N` byte
  counts equal 4 × argument count.

Binding table (ordinal → export, argument dwords):

| ord | export | ord | export | ord | export |
|----|----|----|----|----|----|
| 1 | accept (3) | 12 | inet_ntoa (1) | 57 | gethostname (2) |
| 2 | bind (3) | 13 | listen (2) | 111 | WSAGetLastError (0) |
| 3 | closesocket (1) | 15 | ntohs (1) | 112 | WSASetLastError (1) |
| 4 | connect (3) | 16 | recv (4) | 115 | WSAStartup (2) |
| 5 | getpeername (3) | 18 | select (5) | 116 | WSACleanup (0) |
| 6 | getsockname (3) | 19 | send (4) | 151 | __WSAFDIsSet (2) |
| 9 | htons (1) | 21 | setsockopt (5) | | |
| 10 | ioctlsocket (3) | 23 | socket (3) | | |
| 11 | inet_addr (1) | 52 | gethostbyname (1) | | |

Return edges worth knowing when marshaling: `htons`/`ntohs` deliver a 16-bit
result in AX; `WSASetLastError` returns void; `inet_ntoa` takes `in_addr` by
value and returns a pointer to static storage; `gethostbyname` returns a
guest `hostent *`.

Game-side discipline proof (user-owned 1.14b `Game.exe`, facts only): the
image imports all 24 by ordinal and reaches them through linker thunks
(e.g. thunk `0x6b1468` for ordinal 3). **159** such call sites were scanned
(`build/glm-wave1/abi_contracts/thunk_calls.txt`); none cleans argument bytes
after the call, which is only valid for callee-pop stdcall. Spot checks that
also confirm the bindings semantically: ordinal 15 result read as AX
(rva `0x119061`), ordinal 52 result dereferenced at hostent offset 0xC
(rva `0x9b3a`), ordinal 12 result passed on as a string pointer
(rva `0x9711`), ordinal 11 result stored into a sockaddr slot
(rva `0x9661`).

### WSOCK32 is not WS2_32

`Fog.dll` (PC-100x) imports **wsock32.dll** by ordinal with the same numeric
set, but the two DLLs' tables differ at 10/11/12: wsock32 binds
inet_addr/inet_ntoa/ioctlsocket there, ws2_32 binds
ioctlsocket/inet_addr/inet_ntoa (ReactOS `wsock32.spec` documents the
wsock32 side). The catalogue rows and notes on ws2_32 ordinals 10–12 warn
against cross-applying the tables. If a wsock32-importing image is ever
audited, its ordinals must be resolved from wsock32 evidence, not from these
rows.

## What this does not establish

- No real Windows `kernel32.dll`/`ws2_32.dll` binary existed on this host to
  dissect; the export-side facts rest on the Wine and ReactOS tables plus the
  gendef def (generated from a real 32-bit WS2_32.dll), cross-checked against
  the caller discipline actually compiled into the user-owned game images,
  which ran against the real DLLs.
- No shim implementation, registration, or runtime behavior is asserted here.
  `callee_pop_bytes` excludes the 4-byte return-address slot; see
  [IMPORT_CONTRACTS.md](../IMPORT_CONTRACTS.md) for the dispatcher entry
  convention.

## Verification

```sh
python3 tools/recomp/import_contracts.py validate
python3 tests/glm_wave1/abi_contract_test.py
python3 tools/recomp/test_import_contracts.py
python3 tools/recomp/import_contracts.py audit priv/game/1.14b/PC/Game.exe
python3 tools/repo_guard.py tree
```

Expected: `valid — 334 contracts; 314 verified, 15 partial, 5 unverified`;
audit totals `314 verified … cleanup known 329/334`; the wave-1 suite has
17 tests. All 17 pass when the local handoff exists; in a clean checkout,
14 pass and the three optional private-handoff checks are explicitly skipped. The companion curated-contract regression now expects four
callee-popped bytes for WS2_32 ordinal 9 (`htons`), replacing the earlier
unresolved expectation. `test_import_contracts.py` passes 33/33.
