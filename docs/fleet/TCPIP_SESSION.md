# First native TCP/IP session (wave 80, w80-tcpip)

2026-10-12, worktree revision `bdb6364a` plus this lane's uncommitted changes.
Two separate OS processes ran the statically translated **1.14b** `Game.exe`
on ARM64 Linux, one hosting a TCP/IP game and one joining it, over **real
native Winsock** (BSD sockets behind the original WS2_32 ABI). Egress was
contained to addresses that exist only inside an isolated namespace. Both
heroes were in the same game. Both clients displayed the other hero, the
party screen, an invite/accept and the join and drop notices. Every claim
below cites a frame that root viewed or a command that root ran.

**Exact claim:** recomp↔recomp, same version (1.14b), Host/Join completed on
one Linux arm64 machine over loopback inside an unprivileged network
namespace, run `build/w80-tcpip/session1`. That is all this proves; see
[Not proven](#not-proven).

## What was wired

- `runtime/src/winsock_adapters.c` adds egress containment and a per-call
  traffic log to the real backend:
  - `D2R_WINSOCK_ALLOW`, or `d2r_winsock_set_allowlist()`, holds up to 16
    IPv4 `a.b.c.d[/n]` rules or `none`. The default is `127.0.0.0/8`. An
    invalid environment value makes real registration fail.
  - Refusals happen before any host syscall:
    - `connect` and addressed `sendto` fail with WSAENETUNREACH;
    - accepted peers are closed and fail with WSAECONNABORTED;
    - `gethostbyname` fails with WSAHOST_NOT_FOUND.
  - The resolver answers these names itself, with no resolver traffic:
    - dotted literals and `localhost`;
    - the machine's own host name, from its allowed interface addresses
      (`getifaddrs`). As on Windows, loopback is returned only when no other
      allowed address exists.
  - Any other name reaches the system resolver only when the list contains
    `0.0.0.0/0`. Answers outside the list are dropped.
  - Every refusal is counted, written to stderr and written to the traffic
    log.
  - `d2r_winsock_set_traffic_log(fd)` writes one JSON object per line. Each
    line has `seq`, `t` (CLOCK_MONOTONIC, comparable across processes),
    `tid`, `api` and the guest `sock` token. Calls add their own fields:
    - `bind`, `connect` and `accept` add endpoints (`local`, `peer`);
    - `send` and `recv` add `len`, `flags`, `peek`, `n`, and `hex` holding
      the exact bytes transferred.
  - The log also records lifecycle, option, FIONBIO, resolver and `block`
    events. Nonblocking WSAEWOULDBLOCK results are only counted. They appear
    in the `reset` summary line.
- `platform/host/boot_probe.c`:
  - Flags `--winsock real|offline` (default `D2R_WINSOCK_MODE`),
    `--winsock-allow LIST` and `--winsock-log-fd FD`.
  - Mode, allowlist and log are configured before any lane registers. With
    the winsock lane linked, a negative registrar result is a setup failure.
  - Real mode also requires all of the following before the first guest
    instruction, otherwise exit 1 (pre-guest):
    - `set_mode` returns 0;
    - `socket_stub` registers first (rc 24);
    - then `winsock` registers with rc 30.
  - It prints `WINSOCK mode=… allow=… socket_stub_rc=… winsock_rc=… order=…`.
  - **Teardown** runs on `stop` input, timeout, guest exit or guest return:
    1. New import calls park their thread forever at the import boundary.
    2. Once no thread runs guest code outside an import or sits inside a
       WS2_32 import (bounded at 5 s), `d2r_winsock_reset()` runs while the
       arena is still alive, then `d2r_iocp_reset()`.
    3. Otherwise a `TEARDOWN quiesce=blocked blocker=thread=N inside=DLL!api`
       line names the thread, and both resets are skipped rather than raced.
  - Exit 6 means a `stop` with clean teardown. Exit 7 means a `stop` whose
    teardown was blocked.
- `tools/mp/` (stdlib only):
  - `run_tcpip.py`: two-role runner.
  - `send.py`: audited FIFO sender.
  - `look.py` and `ppm2png.py`: shot viewer.
  - `wslog.py`: rebuilds streams from the logs, pairs connections and runs
    the dissector.
  - `build_probe.py`: bounded private build.

### Why the namespace has a 10.80.0.1 address

The 1.14b TCP/IP Options screen (caller 0x42B650) compares the local-IP
string from Fog 0x409AF0 with exactly `"127.0.0.1"`. On a match it shows
"Cannot detect a valid TCP/IP address" and disables HOST GAME. Root viewed
this in `smoke2/host/shots/03-host-heroes.png`. Fog 0x409AF0 builds that
string as follows:

- It takes `gethostbyname(gethostname())->h_addr_list[0]`.
- Only when that address is 0 does it do the UDP "connect to 24.105.29.30:7
  then getsockname" diagnostic.

A loopback-only host therefore cannot host, exactly like a Windows PC with
no network. `run_tcpip.py` handles this as follows:

- It runs both processes in one `unshare -rn` namespace whose only interface
  is `lo`.
- It adds the host-only address `10.80.0.1/32` to that `lo`.
- It passes `D2R_WINSOCK_ALLOW=127.0.0.0/8,10.80.0.1/32`.

The address has no route outside the namespace. `run.json` `netns_check`
records interfaces `['lo']`, addresses `127.0.0.1/8, 10.80.0.1/32`, and that
an external UDP connect fails with ENETUNREACH. The adapter default remains
`127.0.0.0/8`.

## Reproduce

```sh
nice -n 10 python3 tools/mp/build_probe.py build/w80-tcpip/probe-NEW
nice -n 10 python3 tools/mp/run_tcpip.py NEWRUN --probe build/w80-tcpip/probe-NEW/boot_probe \
  --timeout 1800 &          # HOST + JOIN, own sandboxes/FIFOs/logs, shared netns
# drive each role from viewed frames; every send is audited in ROLE/sent.jsonl
python3 tools/mp/send.py NEWRUN host --wait 40 --reason "why" 'click 400 416' 'wait presents 60' 'shot x'
python3 tools/mp/look.py NEWRUN join 1
# end cleanly (join first), then the runner writes manifests and analysis
python3 tools/mp/send.py NEWRUN join --reason "done" stop
python3 tools/mp/send.py NEWRUN host --reason "done" stop
python3 -I tools/mp/wslog.py build/w80-tcpip/NEWRUN     # rerunnable
```

The frame-verified layout at 800×600, in client pixels:

1. Main menu: OTHER MULTIPLAYER at 400,416.
2. TCP/IP GAME at 400,333.
3. TCP/IP Options: HOST GAME at 400,189 or JOIN GAME at 400,247.
4. Join only: the IP dialog takes `text 127.0.0.1`, then OK at 468,323. The
   join immediately opens a probe connection (connect, S>C `AF 01`, close).
5. Hero select: CREATE NEW CHARACTER at 117,499, OK at 690,555.
6. Join only: on the class screen, Sorceress at 612,320, then `text NAME`
   and OK at 690,555.

The party screen opens with `key P`. INVITE and ACCEPT are at 296,141.

## Evidence: run `build/w80-tcpip/session1`

These identities were recomputed by root after the run. The manifests record
before and after hashes for executable, image, input and every save file.
They are identical before and after for executable, image and input.

| Item | SHA-256 |
|---|---|
| Original 1.14b PE (retained image = `priv/game/1.14b/PC/Game.exe`) | `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178` |
| Private probe `probe-final/boot_probe` | `9f1748fe452f142d7a10f29902af4c94771ee17e6145d2ae1d75172f21bd4d88` |
| `probe-final/build.json` (full argv, all hashes) | `3940e2482f95889e577dfaabc162d347f3cd1cbd3286c07ee806a1430a49f8e4` |
| Compiled `platform/host/boot_probe.c` | `4b5e56f40db57e286aaf1538cd5991217c109cdde4bb44af19636837ea688181` |
| Compiled `runtime/src/winsock_adapters.c` | `1fedaa4f64ade34612c955f3642a02d464bea7f142d79ca423a7dfa92b6d7320` |
| Compiled `runtime/include/d2r/winsock_adapters.h` | `67740193d8a8aabb08a59081dc9f7c5ccf8d905c7ec761a1c372ea0fbb126599` |
| Relinked retained archive (= frozen shared archive, unchanged) | `c4b272536294c60767f48ce2f0037a169622c1a5c3ea991b450b776b64ccbea1` |
| Seed d2s / ma0 / map / key (both roles, before) | `94214825…` / `427758ef…` / `2c2e0b4d…` / `72d69744…` (MOOR_BASELINE_RESUME.md) |
| `run.json` | `655b6adbb66765040d6b76aec59e67bd3d02d4b9c9063fc698e1fcdaa2cb0ada` |
| `analysis/summary.json` | `c7e35ae84d2292cdbe906de67bdb97c74132395016fc7a9f3d8275de1f103dc8` |
| `host/winsock.jsonl` / `join/winsock.jsonl` | `d21ddae2…72248` / `e46fc71e…2a833d` |
| `host/sent.jsonl` (12 sends) / `join/sent.jsonl` (15 sends) | `286ff980…850d3d` / `9b0fa154…ab2a1e` |

Build method: only `boot_probe.c` and `winsock_adapters.c` were recompiled.
The `cc` (GCC 16.1.1) flags were `-std=c11 -O1 -g -fno-strict-aliasing
-Wall -Wextra -Werror`. The adapter also received the run_boot lane
`-D` renames. The headers were a frozen copy of the walkfix includes plus
the changed winsock header. Every other retained walkfix object and the
retained archive were relinked unchanged. This is a bounded mixed build, not
a fresh HEAD gameplay build. It still runs original lifted 1.14b code from
the frozen archive with the effective 1.14b assets.

Timeline (UTC; both processes started at 05:45:14 and ended at 05:50:55):

- 05:46:12: the host clicks OK on hero select.
- 05:48:21: the join clicks OK.
- 05:50:43: the join stops.
- 05:50:54: the host stops.

The join's game connection lasted 139.8 s. Load average at start was
3.25/2.68/2.23, with the w80-moor lane's probe also running.

### Acceptance

**a. Host listen, accept and join connect.**

- `host/winsock.jsonl` records the listening socket's setup:
  `socket(stream)`, setsockopt TCP_NODELAY, SO_KEEPALIVE and SO_REUSEADDR,
  then `FIONBIO 1`.
- Next come `bind 0.0.0.0:4000` (rc 0) and `listen` (backlog 25, rc 0).
- The host's own client thread connects to `10.80.0.1:4000`, the server
  accepts it, and the host then accepts the join's probe connection and its
  game connection from `127.0.0.1`.
- `join/winsock.jsonl` records `connect 127.0.0.1:4000` rc 0 twice: the
  probe connection, then the game connection.
- Backlog 25 and polling accept are consistent with the select backend
  0x6C4F40 that WINSOCK.md derived statically. The call site was not traced
  at runtime.

**b. Dissected handshake and continuing traffic.** `wslog.py` ran
`tools/net/dissect.py --format stream --game-exe` on every stream. Every
stream exits 0, with 0 undecoded Huffman frames. Both ends of each of the 3
TCP connections are byte-identical.

| Connection | C>S | S>C |
|---|---|---|
| Join game connection `127.0.0.1:39828 → :4000` | 767 B, 35 packets | 3,404 B, 269 frames, 458 packets, 52 distinct opcodes |
| Host's own client `10.80.0.1:52624 → :4000` | 1,794 B, 64 packets | 6,545 B, 684 frames, 897 packets |

The join's C>S order was:

1. `0x68` join, with game_version **14**, class 1 (Sorceress), locale 0.
2. `0x6D` keepalive.
3. `0x6C` ×2 save upload.
4. `0x6B` join-act.
5. 28 `0x6D` keepalives in total, 2 `0x01` walk packets and 1 `0x5E`
   party request.

S>C opens with `0xAF` compression mode 1, then decoded `0x00 0x02 0x8F 0x59 …`.
The host's own client sent C>S `0x67` create-game (46 B) first. The opcode
meanings are the protocol labels from MULTIPLAYER.md. Dissector records are
private, under `analysis/*.jsonl`.

**c. Viewed frames.** Root viewed every frame below.

| Frame | What it shows |
|---|---|
| `host/shots/04-host-world.png` | The host's FleetHero in the Rogue Encampment, next to Warriv. |
| `host/shots/14-jw10.png` | **"JoinSorc joined our world. Diablo's minions grow stronger."** |
| `host/shots/15-host-sees-join.png` | The host sees JoinSorc walk away from FleetHero. |
| `host/shots/16-host-party.png` | The party list shows "JoinSorc Sorceress Lvl 1" with INVITE. |
| `join/shots/11-join-invite.png` | "FleetHero invites you to ally against the forces of evil." |
| `join/shots/13-join-accepted.png` | "You are now allied with FleetHero". |
| `host/shots/18-host-partied.png` | "JoinSorc has joined your party to fight the forces of evil."; each party list shows the other "In your party, Rogue Encampment". |
| `join/shots/09-join-world.png`, `10-join-walked.png` | The joiner is in the same camp layout as the host's game, which differs from earlier runs. |
| `join/shots/14-join-sees-host.png` | The joiner sees FleetHero walk to the fire. |
| `host/shots/20-host-after-join-left.png` | After the join's teardown: "JoinSorc dropped due to timeout." |

**d. Egress and teardown.**

- Containment: session1 recorded **0** blocked attempts and **0**
  allowlist violations (`wslog.py`).
- Blocked attempts in the earlier smoke runs, explained:
  - `smoke1`/`smoke2` ran with own-host resolution blocked or loopback.
  - In each of them, Fog's diagnostic `connect 24.105.29.30:7` (UDP) was
    refused by the adapter before any syscall, every ~5 s on the TCP/IP
    screens (`smoke1/host/winsock.jsonl`, `"api":"block"`).
  - In `smoke1`, the host's own client then tried `0.0.0.0:4000`, also
    refused, and the screen showed "Failed to join game".
- Teardown: both processes exited **6**. The teardown lines were:

  ```text
  join: TEARDOWN reason=stop quiesce=ok threads=4 parked=3 in_other_imports=1 waited_ms=21
        TEARDOWN winsock-reset live_before=1 depth_before=2 live_after=0 depth_after=0 blocked=0 log_events=334 log_errors=0
  host: TEARDOWN reason=stop quiesce=ok threads=6 parked=5 in_other_imports=1 waited_ms=34
        TEARDOWN winsock-reset live_before=3 depth_before=2 live_after=0 depth_after=0 blocked=0 log_events=1847 log_errors=0
  ```

  Both were followed by `TEARDOWN iocp-reset done` and `END`. Nothing hung.

**e. Gates.** The results are in `docs/fleet/status/w80-tcpip.md`:
`make -j1 poc test runtime`, `tests/w80_tcpip/run_tests.py` (gcc and clang,
each plain and with ASan/UBSan), `tests/astra_wave10/winsock_verify.py`
regressions and `repo_guard.py tree`.

Saves (sandbox copies only):

- The host's FleetHero.d2s changed (980 B) and a FleetHero.ma1 was created,
  because the game wrote the character on entering the TCP/IP game.
- The join created `JoinSorc.{d2s,key,ma0,map}`.
- The join's FleetHero files are unchanged.
- No shared bundle was touched. No claim is made that these saves match a
  retail-written save.

## Not proven

- **Apple**: there is no macOS or iOS build, device run, Local Network
  permission prompt or Apple SDK socket behaviour (`SO_NOSIGPIPE` path).
- **Wi-Fi/LAN**: only Linux loopback inside a namespace was used. No real
  NIC, no packet loss or latency, no NAT, no second machine.
- **Cross-play**: no original Windows 1.14b peer in either role, no 1.14d,
  no Battle.net.
- **Long-session stability**: the join connection lasted ~140 s, and only
  town walking and party invite/accept were exercised. There was no combat,
  no item trade, no area or act change, and no more than two players.
- **Orderly leave and reconnect**: the session ended with a process stop
  (threads parked, sockets reset). The server observed a drop timeout, not
  a C>S `0x69` leave. Save/exit through the game menu and rejoin were not
  run.
- **Server backend**: the NT/IOCP backend (0x6C4820) was not exercised.
- **Determinism and parity**: there is no parity claim for packet contents
  against an original peer.
- **Fully cooperative teardown**: a guest callback running nested inside a
  host import counts as "inside that import". Parked threads end at process
  exit, and the arena is never freed while they live.

Implication for the iPhone/macOS target: hosting needs a non-loopback local
address, which the original Options screen requires. The adapter's
own-host-name answer from `getifaddrs` provides the Wi-Fi address when the
allowlist covers the LAN subnet. A product build should select that
allowlist (or `0.0.0.0/0`) deliberately.
