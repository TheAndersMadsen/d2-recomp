# Native Winsock (waves 10–11)

`runtime/src/winsock_adapters.c` implements IPv4 Winsock using native POSIX/BSD
sockets. `socket_stub_adapters.c` remains the deterministic offline backend.
Nothing here interprets guest instructions. The two-process test invokes
synthetic PE import thunks through the native dispatcher with actual x86 guest
stack frames; it does not run Diablo II multiplayer itself.

## Setup and lifetime

Link both socket sources with the usual dispatch, PE, CPU, address-space and
winshim sources, plus pthreads. During frozen process setup, after dispatch
initialization, call `d2r_register_winsock_adapters()`:

- Unset `D2R_WINSOCK_MODE`, or `offline`: deterministic offline behavior.
- `D2R_WINSOCK_MODE=real`: BSD sockets and system IPv4 resolver.
- `d2r_winsock_set_mode(D2R_WINSOCK_REAL|D2R_WINSOCK_OFFLINE)` overrides the
  environment. `D2R_WINSOCK_FROM_ENV` restores environment selection.
- Invalid configuration returns -1. Reconfiguration while either backend has
  outstanding startup references is rejected. Registration and reset require
  quiescent guest threads; this is not a live-session transport switch.

The configurable registrar returns **30 API rows**, each registered by name
and ordinal for WS2_32.dll and WSOCK32.dll. Its six additional APIs are
getsockopt #7, htonl #8, ntohl #14, recvfrom #17, sendto #20, shutdown #22.
Their public ordinal signatures were cross-checked against the
[Wine export specification](https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/ws2_32/ws2_32.spec).
The existing explicit `d2r_register_socket_stubs()` remains 24 entries with
unchanged proof labels and tests. Registration does not bypass the dispatcher's
ABI contract catalogue. Extra APIs need matching contracts if introduced into
a real import image; the current game's 24 contracts already exist.

The exported primary registrar is `d2r_register_winsock()`; the longer spelling
is a header macro alias. This matches run_boot.py's automatic lane discovery,
so the winsock lane is linked after the existing socket_stub lane without a
runner source change. Frozen host setup still needs the documented teardown
and explicit selection for real networking.

Call `d2r_winsock_reset()` before destroying/recreating an arena, after guest
threads stop. It cancels native I/O, closes live sockets, resets both startup
states and invalidates per-thread guest buffers; the explicit mode override
persists. Final WSACleanup cancels/closes the real backend's remaining sockets.

## Proven 1.14b static inventory

Input SHA-256: `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
The PE imports **24 WS2_32 ordinals and no WSOCK32 imports**. The script below
verifies the PE's import list and thunk-to-IAT operands, then checks actual
CALL operands at exported Ghidra instruction boundaries. On the inspected
snapshot it found **148 direct call sites in 13,226 exported functions**.
This is an inventory of the export's coverage, not a proof of every possible
indirect/dynamically resolved call. Ghidra's live project lacks some function
entries present in the seeded export; both sources were used.

```sh
nice -n 10 python3 tests/astra_wave10/winsock_inventory.py \
  --out build/net-winsock/inventory.json
```

The JSON records every observed caller entry and its available name from
`metadata/names/*.toml`. `inventory.log` contains the compact site list. The
24 ordinals and all observed direct sites follow (addresses are facts only):

| Ordinal | API | Call sites |
|---|---|---|
| 1 | accept | 0x6c394a, 0x6c4cfa |
| 2 | bind | 0x6c46ea, 0x6c5013 |
| 3 | closesocket | 0x409451, 0x4097ca, 0x40994b, 0x409bb4 |
| 4 | connect | 0x409672, 0x409b91, 0x51ce69, 0x5281a3 |
| 5 | getpeername | 0x409a8b, 0x6c04e0, 0x6c3b02 |
| 6 | getsockname | 0x409702, 0x409acb, 0x409bae, 0x528a2e, 0x6c3b27 |
| 9 | htons | 0x409656, 0x409b71, 0x51ce19, 0x51ce34, 0x528177, 0x6c46d8, 0x6c4ff4 |
| 10 | ioctlsocket | 0x409630, 0x409d32, 0x6c3ae8, 0x6c46b9, 0x6c4fd5 |
| 11 | inet_addr | 0x409661, 0x4096e6, 0x409b80, 0x519af7, 0x51ce24, 0x51cf09, 0x52818c |
| 12 | inet_ntoa | 0x409711, 0x409bbf, 0x409c01, 0x409cd9, 0x519b73, 0x519c3c, 0x51aa4a, 0x528a38, 0x6c03a9, 0x6c1262, 0x6c13a5, 0x6c13f0, 0x6c1b3d, 0x6c1db3, 0x6c1ee1, 0x6c206c, 0x6c3a86 |
| 13 | listen | 0x6c4707, 0x6c503c |
| 15 | ntohs | 0x519061 |
| 16 | recv | 0x409827, 0x51c0dc, 0x51c5ad, 0x51c715, 0x51cfb6, 0x52862e, 0x528703, 0x6c4e5f, 0x6c4ecd |
| 18 | select | 0x4099df, 0x51a870, 0x52859b, 0x6c3dbd, 0x6c4bce |
| 19 | send | 0x409890, 0x409920, 0x51cf61, 0x51cf8c, 0x52881b, 0x6bd757, 0x6c41be, 0x6c48e0 |
| 21 | setsockopt | 0x4095cd, 0x4095e9, 0x409608, 0x51cf2e, 0x51cf4d, 0x6c4675, 0x6c468d, 0x6c46a5, 0x6c4f8b, 0x6c4fa3, 0x6c4fc1 |
| 23 | socket | 0x409577, 0x409b5c, 0x51ce4d, 0x51d149, 0x52813f, 0x6c4632, 0x6c4f66 |
| 52 | gethostbyname | 0x409b3a, 0x409c89, 0x409cb6, 0x519c7b |
| 57 | gethostname | 0x409b28 |
| 111 | WSAGetLastError | 0x409586, 0x40967c, 0x4097d4, 0x40983a, 0x4098b0, 0x4098d9, 0x409927, 0x4099f8, 0x409ca0, 0x519b01, 0x519c8c, 0x51a899, 0x52814e, 0x5285ad, 0x528752, 0x528825, 0x6bd761, 0x6c1a60, 0x6c1a86, 0x6c397c, 0x6c41c8, 0x6c463e, 0x6c46f4, 0x6c4711, 0x6c48ea, 0x6c4d06 |
| 112 | WSASetLastError | 0x6c4cda |
| 115 | WSAStartup | 0x40947d, 0x40953d, 0x409b16, 0x528134, 0x6c1048, 0x6c484e |
| 116 | WSACleanup | 0x409bd7, 0x409cf5, 0x409d05, 0x6c178e |
| 151 | __WSAFDIsSet | 0x409a1a, 0x409a2f, 0x51a8c2, 0x51a8ff, 0x5285ec, 0x6c4c82, 0x6c4c95 |

### Host and join order

Names below follow the fleet-verified naming metadata where present. Static
order and parameters are verified from private Ghidra reads, not execution of
the menu or network game. Private evidence is in `build/net-winsock/`:
`ghidra-socket-setup.json`, `ghidra-call-paths.json`, `thread-disassembly-*.json`,
`socket-site-*.json`, and the PE-validated inventory. Cross-checks from
net-protocol live in `build/net-protocol/host-init-disasm.json` and its
`net-decompile-*.json`; see the fleet outbox handoff. Prior-art
`docs/research/prior-art/d2-114-corpus.md` supplies version/name leads; no
1.14d address is silently treated as a 1.14b fact.

**Host:** `CLIENT_StartHostOrConnect` 0x4470E0 branches on connection mode at
0x798698. TCP/IP host mode 8 (and open host mode 6) initializes the server and
then the network client; local modes 0/1 use in-process queues.
`SERVER_Initialize` 0x529170 passes **port 4000** to 0x6C0D10 at 0x529195.
That shared initializer calls WSAStartup(1.1) at 0x6C1048 and selects one of two
backends. **The inspected menu-host branch passes (0,1) at 0x44715D.**
The second argument becomes parameter 4 of 0x6C0D10; nonzero forces selector 0,
so this specific Host path selects **0x6C4F40 (select backend)**. NT/IOCP is an
alternate supported server path, not the proven selection for this branch:

1. NT path: 0x6C4820 calls WSAStartup again at 0x6C484E, then 0x6C45E0.
   This creates a completion port, socket at 0x6C4632,
   TCP_NODELAY/KEEPALIVE/REUSEADDR at 0x6C4675/468D/46A5,
   FIONBIO at 0x6C46B9, htons at 0x6C46D8,
   bind at 0x6C46EA and listen(backlog 250) at 0x6C4707.
2. The listener thread 0x6C3D00 polls at 0x6C3DBD; its accept helper
   0x6C38D0 calls accept at 0x6C394A. It configures the accepted socket at
   0x6C3AE8, reads peer/local names at 0x6C3B02/3B27, and associates its
   completion port at 0x6C3B70.
3. The NT server's inbound traffic uses **overlapped ReadFile(SOCKET)** at
   0x6C381F, then GetQueuedCompletionStatus at 0x6C4286. Outbound paths include
   WriteFile/IOCP and direct send (0x6C41BE). WS2_32 imports alone do not
   describe all server networking. The native lane registers the adapters
   agent's socket resolver and calls cancellation before releasing any fd.
4. Alternate non-NT path 0x6C4F40: socket at 0x6C4F66; options
   0x6C4F8B/4FA3/4FC1; FIONBIO 0x6C4FD5; bind 0x6C5013; listen 0x6C503C;
   worker 0x6C4930 polls 0x6C4BCE, accepts 0x6C4CFA and receives
   0x6C4E5F/4ECD.

**Join/network client:** 0x5281E0 starts connection thread 0x528120.
Its order is WSAStartup(1.1) at 0x528134; socket(AF_INET, SOCK_STREAM, 0) at
0x52813F; htons(4000) at 0x528177; hostname helper 0x409C50 at 0x528186;
inet_addr at 0x52818C; blocking connect at 0x5281A3. The receive worker
0x528540 uses select at 0x52859B with timeval {0,100000}, __WSAFDIsSet at
0x5285EC, and recv at 0x52862E/0x528703. Raw client sends go through
0x528810 -> send at 0x52881B. Packet framing/handshake belongs to net-protocol.
The 0x4094B0/0x51A640 fastest-server and 0x51CD60 realm paths are separate
Battle.net-related callers and are not evidence of TCP/IP Host/Join execution.

**UDP and broadcast:** one observed socket site, Fog's 0x409B5C, requests
AF_INET/SOCK_DGRAM/0. Its local-IP diagnostic connects to 24.105.29.30:7 at
0x409B91, gets the local address, then closes; no payload-send call occurs in
that branch. All other inspected socket sites request SOCK_STREAM. None of
the eleven observed setsockopt sites selects SO_BROADCAST. The import set
contains neither sendto/recvfrom nor WSAAsyncSelect/WSAEventSelect, and their
plaintext API names are absent from this PE. These observations support
address-based TCP multiplayer with no observed broadcast discovery; they do
not exclude hidden dynamic resolution. Async/event select is consequently
not registered. The alternate NT backend's IOCP is wired separately as above.

## Guest ABI and native behavior

| Guest representation | Translation |
|---|---|
| SOCKET: unsigned 32-bit token | 1024 pinned slots; unique tokens 0x53000000..0x53ffffff; never exposes a host fd or reuses a stale token |
| sockaddr_in: 16 bytes | LE family at +0, network-byte port at +2, IPv4 bytes +4, zero padding; explicit Darwin sin_len |
| fd_set | LE u32 count followed by at most 64 u32 SOCKETs; mapped to poll descriptors; nfds ignored |
| timeval: 8 bytes | Signed LE i32 seconds/useconds; validated, preserved; timeout rounded up to host milliseconds |
| hostent: 16 bytes | Guest pointers at +0/+4/+12; i16 family at +8, length at +10; up to 32 unique IPv4 addresses, terminated lists |
| linger: 4 bytes | Two guest u16 members converted to native struct linger |
| SO_SNDTIMEO/SO_RCVTIMEO | Guest u32 milliseconds converted to host timeval |
| WSADATA: 400 bytes | Version negotiation, supported high version 2.2, initialized strings, 1024 slots, 65507-byte UDP limit |

The mutex protects startup depth, token allocation, per-socket state and
references. Blocking I/O and DNS do not hold it. Closing invalidates the token,
then cancels IOCP outside the socket mutex, shuts down pending socket I/O and
releases the fd only after the final synchronous reference. Final cleanup
cancels the entire socket group before any shutdown, preventing an internally
closed peer from racing its pending read to successful EOF. Per-thread hostent
and inet_ntoa buffers live in the guest heap until arena teardown. The Winsock
error slot is the existing thread-local Win32 last-error slot.

FIONBIO translates Windows' ioctl number to fcntl; FIONREAD uses native ioctl.
Accepted sockets inherit the listener's blocking mode explicitly. select
reports successful connects in writefds and failures in exceptfds, retaining
the native SO_ERROR for subsequent guest getsockopt. EOF is readable. Empty
sets and invalid timeval fail. This follows the relevant
[Microsoft select contract](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-select).

The errno switch maps the named POSIX socket errors to explicit WSA numbers,
including 10035/10061 for would-block/refusal. Nonblocking connect's EINPROGRESS
is contextually 10035; an expired blocking I/O timeout is 10060; locally
shutdown I/O is 10058. Resolver EAI errors use 11001/11002/11003/11004 or
10055. Unknown host errors map to 10022 instead of exposing errno. Error numbers
are from the [Microsoft error catalogue](https://learn.microsoft.com/en-us/windows/win32/winsock/windows-sockets-error-codes-2).

send/recv preserve short transfers and EOF. UDP truncation consumes one
datagram and returns WSAEMSGSIZE; MSG_PEEK preserves it. SIGPIPE is suppressed
per send on Linux and per socket on Apple. Supported options include the
observed TCP_NODELAY, KEEPALIVE, REUSEADDR, send/receive timeouts, and common
SOL_SOCKET buffer/linger/broadcast/error/type settings. Unknown options fail.

### Remaining limits

- Linux ARM64 loopback is proven; Apple SDK compilation, device LAN traffic,
  multiplayer game sessions, cross-play, and Battle.net are not proven here.
- IPv4 only; no raw sockets, IPv6, multicast membership, asynchronous Winsock
  select/events, or Winsock blocking-hook/APC callbacks. Platform socket-option
  semantics outside the tested subset are not claimed Windows-equivalent.
- No ownership changes to Win32 contracts or host setup occur in this lane;
  integration requests are in `docs/fleet/outbox/net-winsock.md`.
- Native socket buffers use `d2r_mem_can_access` before I/O: READ for inputs,
  WRITE for outputs, READ|WRITE for in/out lengths and fd sets. A rejected
  receive destination or source-address output returns WSAEFAULT before data
  consumption. Guarded stores still enforce permissions during copy-out.
  This query does not pin memory or support concurrent permission changes.
  Delegated offline pure helpers and winshim overlapped I/O retain their
  separate memory contracts; this change does not certify those paths.
- Guest memory must remain mapped during calls. Memory mutation/lifetime still
  follows the runtime's external synchronization rules. Host pthread
  cancellation during a socket call is not supported; shutdown/close is the
  cooperative cancellation path.
- Resolver canonical names/addresses use system getaddrinfo. Alias lists are
  empty and results are capped at 32 IPv4 addresses. Native resolver failure
  differences and unusual startup-version/error precedence need a Windows
  oracle for exhaustive parity.
- Socket handles are process-scoped. A multi-arena/multi-process-in-one-host
  runtime would need per-process contexts. Token exhaustion fails with WSAEMFILE.

## Apple local network privacy

Add `NSLocalNetworkUsageDescription` (String):
"Connect to and host Diablo II multiplayer games on your local network."
Direct-address TCP needs no `NSBonjourServices`; add exact service types only
if Bonjour browsing/registration is implemented. No discovery service or
broadcast requirement is established by this inventory.

The first protected local-network operation triggers the system prompt. An
outgoing local TCP connection requires permission; merely listening/accepting
does not. BSD sockets are subject to these checks. Handle denial and retry
without silently selecting offline mode; verify first-use behavior on a real
iPhone. See [Apple TN3179](https://developer.apple.com/documentation/technotes/tn3179-understanding-local-network-privacy).

If broadcast/multicast is added, iOS requires the signed
`com.apple.developer.networking.multicast` entitlement, separate from
Info.plist. No such entitlement is justified for the observed TCP flow.
[Apple multicast entitlement](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.developer.networking.multicast).

The exact keys and conditional entitlement were sent to apple-shell via the
fleet outbox. Shell lifecycle, macOS sandbox entitlements and device testing
remain that lane's responsibility.

## Verification

No proprietary binary or network peer is required for the transport tests.
Each invocation freezes source/header inputs into its own ignored
`build/w16-network-memory/` directory, writes `inputs.json` SHA-256 hashes
and `drift.json`, and uses loopback port 0. Compilers run serially at nice 10.
Reported source drift means the frozen result needs reconciliation before integration.

```sh
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc gcc
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc clang
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc gcc --sanitize
nice -n 10 python3 tests/astra_wave10/winsock_verify.py --cc clang --sanitize
```

Each runs the native test plus both retained offline tests. Native output ends:

```text
winsock_test: all checks passed (two processes, 30 ordinals, exact guest stdcall frames)
```

The host and join are separate forked processes with independent guest arenas.
The pipe carries only the ephemeral port; payload bytes use socket APIs through
WS2_32/WSOCK32 import thunks. Every call checks restored ESP and return EIP.
Checks also cover TCP EOF, UDP peek/truncation/zero datagrams, layouts, options,
nonblocking success/refusal and exceptfds, malformed input, startup nesting,
stale handles, concurrent TLS/handle use, blocking timeout, concurrent close
wakeup, and IOCP read/write/close/final-cleanup cancellation.
The IOCP checks use winshim's public host APIs; the Winsock calls use guest thunks.

Build-steward added `make test-winsock` and `make test-winsock-sanitize`, both
accepting a unique `BUILD_DIR=build/net-winsock/<run>`. Fleet status records the
latest exact runs, aggregate regressions, and integration status.

### Wave 11 cleanup acceptance and boot handoff

The inherited `cancel_all` fix is retained: invalidate and pin all live slots
under the socket mutex, release that mutex, cancel every handle through IOCP,
then shut down/release every socket. Both final WSACleanup and reset use it.
A non-final WSACleanup only drops the startup reference. This prevents cleanup
itself from producing successful EOF on a still-pending connected peer read.
An operation already completed by external traffic is not retroactively cancelled.

The regression submits four empty reads in interleaved server/peer order,
then checks peer FIFO followed by server FIFO (the fixture's slot traversal),
zero bytes, correct keys/OVERLAPPED pointers, Win32 error 995, guest Internal
STATUS_CANCELLED, and an empty queue afterward. It runs 32 final-cleanup and
32 reset rounds, also checking nested startup references and stale handles.
This ordering is an implementation regression contract for this fixture, not
an assertion that Windows guarantees cross-socket cancellation order or that
repeated loopback passes prove whole-game determinism.

Boot-lead integration proposal (not executed by this lane):

1. Link both sources and the winshim IOCP resolver/cancel implementation. Keep
   auto-discovered `d2r_register_winsock` after `d2r_register_socket_stubs`.
   Check the selected registrar returns 30; configure real mode before guest
   threads start. Preserve explicit offline mode and the unset offline default.
2. For an owned loopback Host/Join probe, contain native socket and resolver
   egress to owned loopback endpoints in the boot harness/environment before
   enabling real mode. The game's diagnostic UDP destination described above
   must not reach a third-party endpoint. This lane does not rewrite that
   guest path or substitute a service implementation.
3. Observe mode 8 -> 0x44715D -> 0x529170 -> 0x6C0D10 -> 0x6C4F40;
   check socket/options/FIONBIO/bind/listen on port 4000, then polling accept.
   Join should reach 0x528120 and connect 0x5281A3, then the documented receive
   select loop. Do not force NT/IOCP to satisfy an assumed Host requirement.
4. Stop guest threads, call `d2r_winsock_reset()` while guest memory is alive,
   then reset remaining IOCP/Win32 state and destroy the arena. Cancelling
   after arena destruction could write completion status into dead memory.
5. Record actual host/join entrypoints, socket results, and ordered payloads
   for net-protocol's passive dissector. Begin with same-version 1.14b peers;
   matching b/d static packet tables and major version 14 are only leads for
   later cross-version testing. Neither the installed-data main-menu report
   nor these synthetic thunks proves gameplay or a native game session.


### Wave 13 session restart and exact local handoff

The added synthetic restart regression recreates two guest arenas, one using
WS2_32 and one WSOCK32 ordinal thunks. Each first binds and calls offline
imports, then installs the legacy stub registrar followed by the native
registrar without clearing the dispatch cache. It verifies the new binding,
rejects re-registration with outstanding startup references, exercises actual
loopback IOCP read/write/cancel, and resets an intentionally unclosed socket
before destroying guest memory. No additional native implementation defect
was demonstrated; the existing two-pass cancellation remains unchanged.

For w15-world (wave15 actual game execution belongs exclusively to that owner):

1. Freeze source/header hashes and record both executables and game image
   hashes. Use separate host and join OS processes and arenas; this backend's
   sockets, startup depth and mode are process-global. Prepare loopback-only
   containment including resolver/diagnostic egress before real registration.
2. Initialize dispatch and catalogue, register ordinary lanes including
   `d2r_register_socket_stubs()`, then set
   `d2r_winsock_set_mode(D2R_WINSOCK_REAL)` and call
   `d2r_register_winsock()`. Require results 0 and 30 respectively before
   starting any guest worker. Alternatively select `D2R_WINSOCK_MODE=real`
   with override FROM_ENV and let automatic lane discovery register winsock
   after socket_stub. Never register the legacy stub lane after winsock.
   The reviewed boot probe logs negative lane return values and continues;
   its owner must make a failed winsock registrar a pre-guest failure.
3. Verify all 24 WS2_32 imports bind to the winsock lane under the existing
   catalogue. No catalogue edits or synthetic contract bypass are required.
   Select TCP/IP Host (mode 8); observe the polling branch and successful
   bind/listen on port 4000 at the sites above. Select TCP/IP Join (mode 9)
   in the other process with literal address `127.0.0.1`; observe successful
   connect at 0x5281A3 and subsequent select/recv/send results. A main menu,
   listener, successful TCP connect or synthetic packet exchange alone is
   not a completed game session.
4. Capture each stream from SYN, label host/join roles and implementation
   identities, and apply `docs/fleet/NET_PROTOCOL_ACCEPTANCE.md`. Save private
   payloads/captures only under ignored `build/priv/`. Original↔original is
   a baseline; recomp↔recomp and recomp↔original require separate evidence.
5. Request cooperative guest shutdown and wait for every guest worker to
   stop. With guest buffers still mapped, call `d2r_winsock_reset()` first,
   then `d2r_iocp_reset()` and the remaining runtime teardown before freeing
   the arena. Reset detaches the socket resolver; the next session must run
   `d2r_register_winsock()` again, even if the explicit mode persists.
   Final guest WSACleanup alone does not reset TLS guest buffers. A blocked
   worker must be released by the session's cooperative socket close path;
   do not race quiescent-only reset with a running guest call. An IOCP port
   must not be reset before Winsock has cancelled its pending operations.

The current generic game_session layer owns frame/worker coordination, not
PE/runtime initialization or Winsock teardown. Wiring remains with boot and
session owners; this lane has not run an actual game or certified that wiring.

### Wave 15 bounded revalidation

The inherited wave13 restart test is retained and rerun on frozen inputs;
no additional socket lifecycle defect reproduced. Current boot_probe source
still logs lane registration return codes without rejecting negative values,
and has no Winsock reset call. These are integration requirements for the
world owner, not evidence of an actual-game failure. The outbox
`docs/fleet/outbox/w15-network.md` records the exact registration/teardown
requirements and the requested memory predicate consumer contract.

The memory predicate remains a separate dependency: distinguish readable
inputs, writable outputs and read/write in/out lengths or fd sets, and validate
before an operation consumes input or adopts a socket. Do not replace every
`span` check with a write check. Preserve the individual APIs' null/zero-length
rules and guest-memory synchronization requirements. An eventual receive
regression must show WSAEFAULT on a protected output and then successfully
receive the same pending data into a valid buffer. No address-space or consumer
permission change is claimed by this handoff. Current results and exact frozen
hashes are in `docs/fleet/status/w15-network.md`.


### Wave 16 permission preflight

The wave15 memory predicate is now adopted by native WSADATA, recv/recvfrom,
accept/name, FIONREAD, getsockopt, gethostname and select output paths, plus
cached native hostent storage. Inputs keep READ checks; output-only storage
accepts WRITE without READ. WSADATA failure preserves startup depth and the
last-error slot. Existing optional sockaddr and zero-length rules are retained.
All receive output validation precedes recvmsg; accept output validation
precedes accepting/adopting a descriptor; getsockopt validation precedes
consuming a saved SO_ERROR.

Fixed-adapter regressions cover read-only and execute-only destinations,
unmapped storage, cross-page permissions, 32-bit range overflow, write-only
output success, READ-only send, in/out length and fd_set rejection, preserved
receive bytes and queued accept, and unchanged startup state on error.
TCP and UDP tests recover the queued payload into valid buffers after rejection.
The existing two-process loopback, fresh-arena restart and 256 ordered
cancellations per invocation remain in the same suite.

No vulnerable-version receive was executed in this wave: the original fault
was identified by source inspection; these tests validate the repaired path.
See `docs/fleet/status/w16-network-memory.md` for exact frozen commands, hashes,
drift and limitations. Actual game/canonical boot remains exclusively with
w16-world; this change supplies no gameplay, Apple or determinism evidence.

### Wave 95: Battle.net classic contact and the own-name answer (w95-bncs)

Evidence: `docs/fleet/status/w95-bncs.md`; runs under
`build/bnet/w95-bncs/{live-01,live-02}` (recompiled 1.14d client, real mode,
opt-in allowlist `0.0.0.0/0`, gateway `europe.battle.net` → `37.244.28.156`).

- Transport, as the game used it. Traffic log: `gethostbyname` (one
  address), nonblocking `connect` answered 10035, `send` of 1 byte and one
  of 58, `recv` of 8 and 51; then a second blocking `connect`, `send` of 1
  and 50 bytes, and 168,746 bytes received in 1460-byte reads (4 + 38
  header, then the file). The probe's COUNT lines add `select` ×7 and
  `__WSAFDIsSet` ×6 (those two are not traffic-logged). No refusal, no
  would-block result, `log_errors=0`. The client stopped afterwards at its
  own version check, not in the socket layer.
- **Fix, own host name under the all-address allowlist.** `lookup()` used to
  send the local computer's name to the system resolver whenever the list
  was `0.0.0.0/0`. On this host that answers `127.0.1.1` (a Debian-style
  `/etc/hosts` alias), so the game's own local-IP string (Fog `0x40df60`)
  became a loopback address that is not even an interface address. The own
  name now answers from `interface_addresses()` under every allowlist, as
  this document already stated for contained lists; nothing else changed,
  no resolver traffic is made for it, and the defaults are untouched
  (offline; `127.0.0.0/8`). Pinned by the "own host name under 0.0.0.0/0"
  check in `tests/w80_tcpip/winsock_contain_test.c` (fails before, passes
  after; gcc and clang, plain and sanitized).
