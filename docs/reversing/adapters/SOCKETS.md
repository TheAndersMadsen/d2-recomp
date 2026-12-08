# WS2_32 offline socket stubs

Wave 10 adds a selectable native backend in [WINSOCK.md](WINSOCK.md).
`d2r_register_winsock_adapters()` selects real/offline by setup API or
`D2R_WINSOCK_MODE`; absent configuration defaults offline. The explicit
`d2r_register_socket_stubs()` and this document's 24-entry proof tiers and
deterministic behavior are unchanged. The native document records the full
static call-site inventory, TCP host/join order, diagnostic UDP use, IOCP
integration, two-process transport tests and Apple privacy requirements.

Files: `runtime/include/d2r/socket_stub_adapters.h`,
`runtime/src/socket_stub_adapters.c`, tests
`tests/claude_wave4/socket_stub_test.c` and
`tests/glm_wave1/socket_adapter_test.c`.

`d2r_register_socket_stubs()` registers the WS2_32 imports of the observed
1.14b `Game.exe` (all by **ordinal**) as an always-offline Winsock layer.
It opens no host socket, does no name lookup, sends and receives nothing,
never blocks, and starts no thread. The adapter source contains no socket
header or host-network call (both tests scan for that).

## Status and limits (read first)

* **24 registered ordinals: 7 DUAL / 17 CATALOGUE / 0 PENDING.**
  Both non-pending tiers register. A future PENDING row is excluded by the
  registration gate. The private synthetic-demotion control exercises that
  branch; clearing registrations in a retained test checks only the no-shim
  trap, not a real PENDING row.
* **DUAL evidence (7 rows).** Verified catalogue contracts plus retained
  caller-side corroboration from the bounded conservative review below.
  These labels are conditional on the recovered P-code and internal-return
  summaries; runtime test success does not prove caller arity.
* **CATALOGUE evidence (17 rows).** Verified SDK signatures and public
  export evidence with pinned provenance. No accepted caller-side proof or
  consistency claim covering every binary call site is made for these rows.
* **Binding still needs the committed catalogue.** The dispatcher traps on
  an import whose catalogue row is not a known convention, so the lane
  only reaches the real Game.exe with the catalogue rows the abi_contracts
  lane maintains (they are verified in this tree). The tests prove both
  gates: an agreeing catalogue lets every row bind; a catalogue that
  marks rows unknown refuses even the DUAL-proven ones.
* Registration is ABI wiring plus an offline model. It does not make
  TCP/IP work (that is a later milestone; BOOT.md §3.3).
* `d2r_register_shim()` rejects a NULL/empty name, so ordinals can only be
  registered with `d2r_register_shim_ordinal()`; that is what is used. Call
  it during frozen process setup, after `d2r_dispatch_init()`, before guest
  threads run.
* Not modeled: argument-validation error precedence beyond the table below
  (e.g. `socket(bad_family)` reports the network state, not
  `WSAEAFNOSUPPORT`), blocking/async behaviour, `select` timeouts (returns
  immediately), Winsock 1.x `iMaxSockets` (reported 0), named registration
  of these functions.

## Proof (caller-side, from the shipped 1.14b binary)

The retained evidence is the conservative review in
`build/astra-fleet-wave3-20261007/socket_review_round2/REPORT.md`,
`solver_review.py`, `solver_review.log` and `solver_results.json`. It examined
nine named proof containers and 15 direct callees; it was not a whole-game
or all-call-sites proof. It rejected functions with incompatible joins or
unsupported transfers and reproduced these seven catalogue-agreeing results:

| ord | API | corroborated pops | retained function @ return site |
|---|---|---|---|
| 3 | closesocket | 4 (1 dword) | `FUN_00409450@0x409456` |
| 115 | WSAStartup | 8 (2 dwords) | `FUN_00409460@0x40949d`, `FUN_006c4820@0x6c486f` |
| 12 | inet_ntoa | 4 (1 dword) | `FUN_00409c00@0x409c23`; chains into `FUN_005289f0@0x528a58` |
| 10 | ioctlsocket | 12 (3 dwords) | `FUN_00409d20@0x409d3d` |
| 6 | getsockname | 12 (3 dwords) | `FUN_005289f0@0x528a58` (with inet_ntoa) |
| 19 | send | 16 (4 dwords) | `FUN_006c48d0@0x6c48f9` |
| 111 | WSAGetLastError | 0 | `FUN_006c48d0@0x6c48f1` (with send) |

The earlier `build/glm-wave1/socket_adapter/affine_solver.py` is **not an
accepted proof source**. It conflates unknown and uninitialized states and
retains return equations before convergence. The review's synthetic
conflicting-join example reproduces a false proof. The conservative review
rejects `FUN_00519ad0` at join `0x519b49` (previous claims for #11 inet_addr
and #52 gethostbyname) and `FUN_0051c570` at join `0x51c5e4` (#16 recv).
Those three rows are now CATALOGUE. Their verified ABI contracts and runtime
registrations are unchanged; rejection of caller evidence is not an arity
mismatch.

## The other 17 (tier CATALOGUE)

Ordinals 1, 2, 4, 5, 9, 11, 13, 15, 16, 18, 21, 23, 52, 57, 112, 116 and
151 rely on the verified catalogue. The prior solver's exhaustive blocker
and consistency claims are withdrawn. No sound caller proof is retained for
these rows in this package.

Promotion to DUAL requires an independently reviewed caller-side derivation
for the exact binary/export snapshot, agreeing with the catalogue. A solver
must distinguish unreached from unknown, reject or soundly merge conflicting
states, collect equations only after convergence, and fail closed on
unsupported control flow or iteration exhaustion. Its regression controls
must reject the conflicting-join false proof. A sound manual bounded proof
could also qualify. An export table can corroborate ordinal identity; export
ordinals alone are insufficient caller evidence for DUAL.

## Evidence for ordinal -> API -> stack bytes (public lists)

The ordinal -> *name* binding is not in the 1.14b PE (it carries only the
ordinal). The retained ordinal/name mapping rests on Wine and ReactOS;
MinGW adds decorated byte counts but does not supply ordinals
(sources with pinned provenance in the abi_contracts evidence tree):

| source | what it gives | provenance |
|---|---|---|
| Wine `dlls/ws2_32/ws2_32.spec` | ordinal, `stdcall`, argument types | https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/ws2_32/ws2_32.spec (re-fetched for ordinals 1,2,3,9,12,23,52,57,111,115,116,151 in the earlier round; identical to the saved copy) |
| ReactOS `dll/win32/ws2_32/ws2_32.spec` | independent second list | https://raw.githubusercontent.com/reactos/reactos/master/dll/win32/ws2_32/ws2_32.spec (same re-fetch, identical) |
| MinGW-w64 `ws2_32.def` | `name@N` byte decoration | https://raw.githubusercontent.com/mingw-w64/mingw-w64/v12.0.0/mingw-w64-crt/lib32/ws2_32.def (pinned SHA-256 in the catalogue) |

Wine/ReactOS carry the ordinal binding; MinGW adds an arity cross-check. The
signature/convention itself additionally comes from Microsoft's ws2 SDK
header (see the abi_contracts handoff). The stack sizes below are what the
lane registers; §Proof identifies the bounded retained DUAL evidence.

| ord | API | stack dwords / bytes | 1.14b thunk VA | tier | boot-slice class |
|---|---|---|---|---|---|
| 1 | accept | 3 / 12 | 0x6CB084 | CATALOGUE | not in boot slice |
| 2 | bind | 3 / 12 | 0x6CB090 | CATALOGUE | not in boot slice |
| 3 | closesocket | 1 / 4 | 0x6B1468 | **DUAL** | core |
| 4 | connect | 3 / 12 | 0x6B1486 | CATALOGUE | diag |
| 5 | getpeername | 3 / 12 | 0x6B14C8 | CATALOGUE | not in boot slice |
| 6 | getsockname | 3 / 12 | 0x6B1480 | **DUAL** | diag |
| 9 | htons | 1 / 4 | 0x6B1492 | CATALOGUE | diag |
| 10 | ioctlsocket | 3 / 12 | 0x6B1498 | **DUAL** | not in boot slice |
| 11 | inet_addr | 1 / 4 | 0x6B148C | CATALOGUE | diag |
| 12 | inet_ntoa | 1 / 4 | 0x6B147A | **DUAL** | diag |
| 13 | listen | 2 / 8 | 0x6CB08A | CATALOGUE | not in boot slice |
| 15 | ntohs | 1 / 4 | 0x6B14DA | CATALOGUE | not in boot slice |
| 16 | recv | 4 / 16 | 0x6B14B0 | CATALOGUE | not in boot slice |
| 18 | select | 5 / 20 | 0x6B14C2 | CATALOGUE | not in boot slice |
| 19 | send | 4 / 16 | 0x6B14B6 | **DUAL** | not in boot slice |
| 21 | setsockopt | 5 / 20 | 0x6B149E | CATALOGUE | not in boot slice |
| 23 | socket | 3 / 12 | 0x6B14AA | CATALOGUE | diag |
| 52 | gethostbyname | 1 / 4 | 0x6B14CE | CATALOGUE | diag |
| 57 | gethostname | 2 / 8 | 0x6B14D4 | CATALOGUE | diag |
| 111 | WSAGetLastError | 0 / 0 | 0x6B14A4 | **DUAL** | core |
| 112 | WSASetLastError | 1 / 4 | 0x6CB096 | CATALOGUE | not in boot slice |
| 115 | WSAStartup | 2 / 8 | 0x6B146E | **DUAL** | diag |
| 116 | WSACleanup | 0 / 0 | 0x6B1474 | CATALOGUE | core |
| 151 | __WSAFDIsSet | 2 / 8 | 0x6B14BC | CATALOGUE | not in boot slice |

("core"/"diag" per `metadata/boot/required_imports.txt`; thunk VAs
verified against the PE import table — note the earlier revision of this
document transcribed getpeername's thunk as 0x6CB088, which is inside
accept's 6-byte stub; the correct VA is 0x6B14C8.) All 24 rows remain registered, including the Fog system-info imports.
This is ABI wiring, not acceptance of an end-to-end boot execution.

## How Fog consumes these (facts from the read-only Ghidra view, no code copied)

The Fog system-info log (0x402E40) calls the local-IP routine (0x409AF0):

1. `WSAStartup` is called and its result is **ignored**.
2. `gethostname` != -1 and `gethostbyname` != NULL are both required before
   it reads `hostent.h_addr_list[0]` (offset +0xC); otherwise the address stays
   at its default dword `0x0101`.
3. If that address is 0 it would open a probe `socket` (then `connect`/`getsockname`/`closesocket`), but the
   default is non-zero, so no socket is ever created on the failure path.
4. `inet_ntoa(addr)` is passed **straight to `sprintf("%s")` with no NULL
   check**. `inet_ntoa` must therefore always return a real, NUL-terminated
   string: the stub returns `"1.1.0.0"` for the default and a per-thread 16-byte
   guest buffer in general.
5. `WSACleanup` is called and ignored.

The host-resolution helper (0x409C50) calls `gethostbyname`; on NULL it reads
`WSAGetLastError()` and treats **10093 (WSANOTINITIALISED)** as "run startup
again and retry once", otherwise returns NULL. Both policies below terminate:
ACCEPT gives 10050 (returns NULL), REFUSE gives 10093 then a failed startup
(returns NULL).

## Model

State: a process-wide WSAStartup nesting depth and a startup policy. The
last error is the same per-thread slot `GetLastError` reads
(`d2r_GetLastError()`), matching Windows, where `WSAGetLastError == GetLastError`.

| situation | result |
|---|---|
| `WSAStartup`, policy ACCEPT (default) | returns 0, depth++, WSADATA fully initialised (below). Last error untouched. |
| version `0x0000` | returns `WSAVERNOTSUPPORTED` (10092), WSADATA untouched |
| version above 2.2 | succeeds with `wVersion = 0x0202` |
| other versions | succeed with `wVersion` = requested (edge cases below 2.2 are *not* asserted to match Windows) |
| `lpWSAData` NULL / not fully mapped | returns `WSAEFAULT` (10014), depth unchanged |
| `WSAStartup`, policy REFUSE | returns `WSASYSNOTREADY` (10091), depth stays 0 |
| `WSACleanup`, depth > 0 | returns 0, depth-- |
| `WSACleanup`, depth == 0 | `SOCKET_ERROR`, last error 10093 |
| network op, depth == 0 | failure value, last error **10093** (`WSANOTINITIALISED`) |
| network op, depth > 0 | failure value, last error **10050** (`WSAENETDOWN`) |
| htons / ntohs | byte swap of the low 16 bits (zero-extended); works without startup |
| inet_addr | 1–4 part dotted forms, decimal / `0`octal / `0x`hex, last part fills remaining bytes, trailing whitespace tolerated; empty, NULL, unmapped, malformed -> `INADDR_NONE`; no last-error side effect |
| inet_ntoa | dotted quad in a **per-thread** 16-byte guest buffer from the process heap (allocated on first use per thread, not freed; a recreated arena invalidates it via `d2r_socket_stub_reset()`); NULL only if the heap allocation fails |
| `__WSAFDIsSet(s, set)` | membership scan of the guest `fd_set` (`u32 count; u32 fd[64]`, count clamped to 64); NULL/unmapped set -> 0; never sets an error |
| `WSAGetLastError` | returns the thread's last error, does not clear it |
| `WSASetLastError(e)` | stores e, returns 0 |

Failure values: `bind connect listen closesocket ioctlsocket recv send select
setsockopt getsockname getpeername gethostname` -> `SOCKET_ERROR` (-1);
`socket accept` -> `INVALID_SOCKET` (0xFFFFFFFF); `gethostbyname` -> NULL.
All of these are documented Winsock results; `WSAENETDOWN` is a documented
error of every one of them, `WSANOTINITIALISED` likewise.

**Output buffers.** Guest memory is written only where the API documents a
result: the WSADATA block on a successful `WSAStartup` (all 400 bytes are
written — zeroed, then `wVersion`, `wHighVersion = 0x0202`, a description and
status string, `iMaxSockets = iMaxUdpDg = 0`, `lpVendorInfo = 0`; 32-bit
layout, offsets in the header) and the `inet_ntoa` string. Every failure path
leaves `recv`/`gethostname`/`getsockname`/`ioctlsocket`/`accept`/`select`
buffers and sets exactly as the guest left them (the tests poison them with
0xA5 and check).

## Catalogue interplay (owned elsewhere)

Registration alone does not bypass the contract catalogue: the dispatcher
refuses any import whose catalogue row is not a known convention. The
abi_contracts lane has verified all 24 ws2_32 ordinal rows in this tree
(`metadata/win32-import-contracts.json`, evidence pinned in
`build/glm-wave1/abi_contracts/`); with that catalogue installed,
`build_game.py`-generated contracts let every row above bind. The earlier
partial proposal (`build/claude-wave4/sockets/win32-import-contracts.proposed.json`,
`make_contract_proposal.py`) is superseded by it. Should the catalogue
demote a row, also demote the adapter row to `D2R_SOCKET_PROOF_PENDING` —
the registration gate then refuses it automatically and the boot traps
loudly instead of binding an unverified arity.

## Verify

```sh
cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o \
   build/glm-wave1/socket_adapter/socket_adapter_test \
   tests/glm_wave1/socket_adapter_test.c runtime/src/socket_stub_adapters.c \
   runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
   runtime/src/winshim.c runtime/src/address_space.c -pthread && \
 build/glm-wave1/socket_adapter/socket_adapter_test
cc -std=c11 -O0 -g -Wall -Wextra -Werror -Iruntime/include -o \
   build/claude-wave4/sockets/socket_stub_test \
   tests/claude_wave4/socket_stub_test.c runtime/src/socket_stub_adapters.c \
   runtime/src/dispatch.c runtime/src/cpu.c runtime/src/pe_image.c \
   runtime/src/winshim.c runtime/src/address_space.c -pthread && \
 build/claude-wave4/sockets/socket_stub_test
```

The correction is verified on frozen inputs in
`build/astra-fleet-wave4-20261007/socket_tier_repairs_round3/`: normal and
ASan/UBSan retained tests, independent 24-row frame checks, all-unknown
contract traps, all 24 setter-driven cache demotion/restoration cycles, and a
synthetic PENDING demotion with an ungated negative control. A same-count
tier-swap mutation must fail the per-ordinal label assertions. Exact commands,
hashes, results and live-input drift are in that directory's report.

These tests do not rerun or validate the rejected solver. No TSan run is
claimed for this correction. No actual networking, boot progression,
WinMain/menu/gameplay, or Apple SDK/device execution is established. A fresh
independent exact-snapshot review remains the integration gate.
