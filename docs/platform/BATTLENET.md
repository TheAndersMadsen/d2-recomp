# Battle.net (classic) — how to turn it on, and what is verified

Diablo II: Lord of Destruction has its own code for Battle.net, Blizzard's
classic online service. In d2-recomp that code runs unmodified, as it does
in the retail game. This page is about letting it reach the Internet and
giving it what it needs to log on. It says what is verified and what is not.

## What "the safe way" means here

- The game's logic is never changed. The Battle.net protocol is produced and
  consumed by the game's own code, recompiled from your `Game.exe`.
- The runtime does not inspect, edit, fake or suppress traffic. It provides
  sockets, files, the registry and the clock, behind the ABIs the game
  expects.
- By default nothing leaves the machine. Networking is off unless you turn
  it on for a run.
- What cannot be promised: that Blizzard's servers treat this client exactly
  as they treat the Windows one. The client code is the retail code, but it
  runs under this runtime. No claim of "ban-proof" is made anywhere.

## Quick start: install your CD keys and connect

1. Install your classic Diablo II and Lord of Destruction keys into `<GameData>`
   (both support **16- or 26-character** keys, including `'Y'` in 26-character
   keys; use `--replace` to swap previously installed keys, and `show` /
   `verify` / `uninstall` to inspect or remove them):

```sh
python3 tools/bnet/cdkey.py install --game-dir <GameData>
```

2. Run `d2r-playhost` with `--battlenet` (on a build linked with
   `-DD2R_CHECKREV_LIB=... -DD2R_CHECKREV_SHA256=...` so `CheckRevision.dll`
   can run):

```sh
build/bnet/playhost-cmake/d2r-playhost --game-dir <GameData> --battlenet
```

## Turning it on (Linux `d2r-playhost`)

```sh
build/.../d2r-playhost --game-dir <GameData> --battlenet
```

| Option | Meaning |
|---|---|
| `--battlenet` | Lets this run's game connect to Blizzard's classic Battle.net gateways. The Winsock lane switches to real sockets and its egress allowlist opens to every address. |
| `--net-log FILE` | Optional. Writes the lane's traffic log there (JSON lines, every socket call with the bytes transferred), mode 0600, for the length of the run. |
| `D2R_BATTLENET=1`, `D2R_NET_LOG=FILE` | The same, for launchers without an argument vector. |

On a phone the app is opened by hand and gets no arguments, so the switch can
stand in the app's documents instead: a file `Logs/launch-options.txt`
holding the one word `--battlenet` applies to every run until the file is
removed (`xcrun devicectl device copy to` puts it there). The launch log
then reads `standing options: … battlenet=1`. The keys go into the game
folder's archives as described below, before it is copied to the phone.
This has been run on the Linux host only; no Apple device has run it yet.

Why every address: the game resolves its gateway by name
(`uswest`, `useast`, `asia`, `europe` `.battle.net`, picked by time zone from
`data\global\gateways.txt`), and the realm and game servers that follow have
no fixed, published range.

The decision lives in one place, `platform/apple/apple_network_policy.c`:
a pure `decide` and a quiescent `apply`. It runs before any adapter lane
registers. Without `--battlenet` the lane keeps its defaults (offline, loopback
only).

If Battle.net is on and the game folder holds no CD-key file, the launch
says so before the game starts:

```
d2r-launch: no Diablo II or Lord of Destruction CD-key file in <GameData>:
the game cannot log on to Battle.net until the keys are installed
(docs/platform/BATTLENET.md)
```

## What the game needs in the game folder

The game's current directory is the GameData folder (`C:\` to the game).

- **Game.exe**, with the retail last-write time. When it logs on, the game
  reports the file's date and size (`Game.exe 05/31/16 19:02:24 3618792` for
  Lord of Destruction 1.14d). The 1.14d patcher stamps that time;
  `tools/first_run/restore_game_data.py --cd` applies the same time to the
  files it installs. A copy that lost the time (some transfer tools drop
  it) would report another date — so with `--battlenet` the launch puts the
  time back, and only when the file's own content is the retail build
  (checked by SHA-256); it says so in its log. Without `--battlenet` the
  launch never touches the file.
- **The CD keys**, where the retail installer keeps them: inside the game's
  archives, read by the game's own decoder
  (`docs/reversing/CDKEY_FILES.md`):
  - Diablo II (classic, **16 or 26 characters**): `d2sfx.mpq` →
    `data\global\sfx\cursor\wavindx.wav`
  - the owner name the installer asks for: `d2sfx.mpq` →
    `data\global\sfx\cursor\curindx.wav`
  - Lord of Destruction (expansion, **16 or 26 characters**): `d2char.mpq` →
    `data\global\chars\am\cof\amblxbow.cof`

  The files are in the game's own encoded format, not plain text.
  (`Game.exe` `0x51dfc0` routes either slot by string length: 16-character keys
  use the 24-character alphabet `0x6df238` with no `'Y'`; 26-character keys
  use the 25-character alphabet `0x6e0100` which includes `'Y'`.)

## CD keys — status

The codec (`tools/bnet/cdkey.py`) and retail MPQ writer (`tools/mpq_write.py`, `w95-keympq`) accept both 16- and 26-character keys for either slot (including `'Y'` in 26-char keys, 16-char check-digit validation on stdin, and `--replace`), match the game's own encoder and both x86 key decoders (`0x51ddd0` / `0x522ae0`) under Unicorn across synthetic payloads, append/strip the retail archive paths (`d2sfx.mpq`, `d2char.mpq`), and are read back by the recompiled 1.14d loader with zero loose files. No real player key has been installed yet. Keys are never passed on a command line, logged, or committed.

## Verified so far (2026-12-08)

| Claim | Evidence |
|---|---|
| Networking is off unless opted in; the opt-in opens the allowlist and switches the lane | `make BUILD_DIR=… test-network-policy test-network-policy-sanitize` (`tests/w95/network_policy_test.c`) |
| A real host run with `--battlenet` reaches 371/371 imports, exits 0, and logs the game's own socket start-up with no connection at the menu | `build/bnet/host/run-a.stderr.txt`, `net-a.jsonl` |
| The same run without the flag leaves the lane alone and an empty log | `build/bnet/host/run-b.stderr.txt` |
| The missing-key warning appears without key files and stays quiet with them | `build/bnet/host/run-c.stderr.txt`, `run-d.stderr.txt` |
| With `--battlenet`, a retail `Game.exe` that lost its time gets it back (content unchanged), the next run is silent, and without the flag the file is not touched | `build/bnet/host/run-e.stderr.txt` (set, time then `2016-05-31 19:02:24.807491200 UTC`), `run-f.stderr.txt`, `run-g.stderr.txt`; `make BUILD_DIR=… test-retail-time test-retail-time-sanitize`; SHA-256 by `runtime/src/sha256_test.c` |
| The four official gateways accept TCP on port 6112 from this machine | bare connect/close probes, no data sent |
| The game reaches Blizzard's gateway and exchanges the first logon packets with its own code (the `live-01` probe); the server then sends `CheckRevision.mpq`, a signed 290 KB x86 module the retail game loads — see "What blocks the logon" | `build/bnet/w95-bncs/live-01…03/`; `docs/fleet/status/w95-bncs.md` |
| The real install carries the patcher's dates: `Game.exe` reads `2016-05-31 19:02:24 UTC`, digest unchanged; the probe sandbox stages the temp folder and keeps file times; the host creates the temp folder at launch | `python3 tools/first_run/restore_game_data.py --cd --verify-only` → no differing time; `boot_runner_test` 19 tests; `build/bnet/host/run-h.stderr.txt` |
| Retail MPQ key installation (`w95-keympq`): copy-on-write append/strip into `d2sfx.mpq` and `d2char.mpq` read back by C/Python readers and the lifted 1.14d key loader without loose files | `tests/w95/cdkey_test.py`, `tests/w95/mpq_write_test.py`, lifted 1.14d archive proof |
| SHA-256-gated translated second-image loader (`w95-modload`): `LoadLibraryA` / `GetProcAddress` / `FreeLibrary`, `DllMain` on calling thread, refusal of unapproved hashes | `make BUILD_DIR=… test-translated-module test-translated-module-sanitize` (`tests/w95/translated_module_test.c`, 123/123) |
| Lifted `CheckRevision.dll` (`w95-modlift`): 1,551 non-thunk functions, 0 traps, 0 warnings, 9/9 whole-export Unicorn matches and 32 per-function differential passes | `docs/reversing/MODULE_LIFT.md` |
| Real Authenticode verifier (`w95-crypto`) and Win32 crypto/version/trust shims verify both `CheckRevision.dll` (2020) and `Game.exe` (2016) at 2026 wall-clock time (`trusted=1, ts=1`), and reject tampered/unsigned/empty-store PEs | `make BUILD_DIR=… test-trust-env test-trust-env-sanitize` (`tests/w95/trust_env_test.c`); `docs/reversing/TRUST.md` |
| Offline end-to-end `d2r-playhost` + `Game.exe` + `CheckRevision.dll` verification: `--battlenet` gate off by default (no module bound without `--battlenet`) and bound with `--battlenet` (`371/371` IAT, `0` outbound traffic at menu); `Game.exe` signature gate `f_00516de1` and `LoadLibraryA` → `CheckRevision("JVT24gAA")` → `FreeLibrary` (2 consecutive cycles) return `out_chk=0x37516f42`, `out_info="ypa29ynEIIvFNTTlZGj05r0="`, `0` traps; tampered `CheckRevision.dll` is refused (`LastError=126`) and tampered `Game.exe` drops to `0x79517168` / `"HwswrN1fQCraP8KSxYUbPz8="` | `build/bnet/w95-adr004-verify/host.stderr.txt`, `build/bnet/w95-adr004-bnet-menu/host.stderr.txt`, `build/bnet/game_bnet_e2e_proof` (`failures=0 traps=0`) |
| First-try Battle.net readiness fixes (`trust_env_adapters.c` `k_extra[]` `shim_is_registered()` guard preserving `GetActiveWindow`/`SetEnvironmentVariableA`/`RtlUnwind` + `MessageBoxW` `MB_YESNO` `IDYES`; `apple_game_launch.c` creating `Users/Player/.../All Users/Application Data` tree for `bncache.dat`; `app_main.c`/`user32_host_input.c` desktop `D2R_U32_HOST_TEXT_HOST` + `SDL_EVENT_TEXT_INPUT` + `RALT` `AltGr` + focus-loss guard; `winsock_adapters.c` `EINTR` retry loops) and full local mock Battle.net E2E on unmodified `d2r-playhost --battlenet` with MPQ-installed synthetic keys (`127.0.0.1:6112` & `:6113`, 2 consecutive sessions): `SID_AUTH_INFO` → `SID_PING` → BNFTP `CheckRevision.mpq` → Authenticode + lifted `CheckRevision("JVT24gAA")` (`0x37516f42` / `"ypa29ynEIIvFNTTlZGj05r0="`) → `SID_AUTH_CHECK` → `SID_GETFILETIME`/BNFTP `bnserver-D2DV.ini` → `SID_LOGONRESPONSE2` → `SID_QUERYREALMS2` → `SID_LOGONREALMEX` → MCP `0x01`/`0x19` Character Selection (`LOCALREALM`), clean ESC/reconnect (`bncache.dat` persisted, `Temp/` empty), `rc=0`, `0` traps | `make BUILD_DIR=… test-trust-env test-winsock` (+ Clang sanitize), `ctest` `23/23`, `user32_host_input_test` `4628` checks, `build/bnet/mock_bnet_run/e2e_summary.json` |
| 16/26-character CD-key + `'Y'` alphabet (`0x6e0100` / `0x522AE0`) + `--replace` support, fixed `run_bnet.py`/`read_log.py` 36-byte `SID_AUTH_CHECK` decoder, fresh empty-registry gateway auto-population (`GATEWAY: EUROPE`, 0 connects at menu), and full mock E2E with 26+26 `'Y'` keys through Character Select (`MockSorc`), Battle.net Lobby, Enter Chat, chat send/display (`<Baron testuser> hi`), Create Game panel, and clean `QUIT` (`rc=0`, `0` traps), plus `MCP_CREATEGAME` (`0x03`) → `MCP_JOINGAME` (`0x04`) → D2GS `127.0.0.1:4000` `0x68` (`D2GS_GAMELOGON`, 37B) handshake | `unittest` (`mpq_write_test` + `cdkey_test` + Unicorn `x86_oracle`: `39` tests OK), `build/bnet/fresh_reg_test/`, `build/bnet/mock_bnet_run/e2e_summary.json` |

## What blocks the logon (found 2026-12-08)

With networking on, the game reaches Blizzard's gateway and the two sides
exchange the first logon packets. Then the server sends **`CheckRevision.mpq`**,
and inside it is `CheckRevision.dll`: a 290 KB 32-bit Intel program, signed by
Blizzard. The retail game checks the signature, loads that program and calls
its `CheckRevision` to compute the version hash it reports. This is
Blizzard's own version check, and it is where a faithful client has to run
code that this project has never run: d2-recomp executes no x86.

Also found, and fixed since: the game saves that download and extracts the
program into the temp folder, which the runtime names `C:\Temp\` but never
created. The probe sandbox now stages that folder and the host creates it
at launch; the sandbox also keeps the install's file times now, and
`restore_game_data.py --cd` has been re-run on the real install, so
`Game.exe` there carries the patcher's date.

## The decision (ADR-004, owner, 2026-12-08)

Running the module faithfully needs three things: the temp folder (done); a
real check of Blizzard's signature before anything runs; and a way to
execute the signed module with the 90 Windows functions it uses behaving as
they do on Windows. The last is new to d2-recomp, which executes no x86.
The owner chose: **translate the module ahead of time with the game's own
pipeline and run it natively, as a second translated image** — not emulated
(Unicorn is GPL-2 and JIT-only, so no iPhone), not reimplemented (that
would be our code instead of Blizzard's). A first probe already translates
it: 99.97 % of its operations lift, and every generated file compiles
unchanged.

Binding conditions, recorded in `docs/ARCHITECTURE.md` §2a: only a module
whose bytes hash to a translated build ever runs; the signature is verified
for real, with no shortcut; the translated module derives from Blizzard's
code like the game does and is never committed; it runs only under
`--battlenet`; and it is proved against the original x86 and by the
server's answer.

Implemented and proven offline end-to-end on ARM64 Linux (`w95-keympq`, `w95-modload`, `w95-modlift`, `w95-crypto`, and `--battlenet`-gated `d2r-playhost` host wiring). Facts and lane reports: `docs/fleet/FLEET_WAVE95.md`.

## Not verified yet — and what blocks Closed Battle.net gameplay

- **Live Blizzard Battle.net servers** (`uswest` / `useast` / `asia` / `europe` `.battle.net`): end-to-end BNCS auth, realm logon, MCP character selection, Battle.net lobby, and chat are verified locally against our mock server (`127.0.0.1:6112` / `:6113`), but live logon with real player CD keys against Blizzard's official servers has not been run yet.
- **Joining a Closed Battle.net game world (`D2GS` / Warden bootstrap `FUN_004803c0`)**: joining **any** Closed Battle.net game (`DAT_007a0610 == 2 || 3`, via `FUN_0044f360` → `FUN_004803c0` → `FUN_0047fee0` → `FUN_0047fc70(&DAT_006d74b0, &DAT_006d8778)` → `FUN_004e0730` → `FUN_00480230` at `0x0048029f`) unconditionally RC4-decrypts, decompresses, relocates onto `VirtualAlloc` (`+ FlushInstructionCache`), and calls `Game.exe`'s embedded **4,792-byte Maiev Warden bootstrap x86 module** (`&DAT_006d74b0`) **before** any server `0xAE` challenge arrives — causing `CPU trap at 0x0048029f: unresolved control transfer` after sending `0x68` (`D2GS_GAMELOGON`). Single Player and TCP/IP LAN do not call `FUN_004803c0` and enter gameplay cleanly; Closed Battle.net gameplay requires an explicit ADR decision on handling `VirtualAlloc`-relocated Warden modules (starting with `&DAT_006d74b0`, plus dynamic server-sent `0xAE` modules if official Blizzard D2GS sends them).
- **macOS and iOS hardware**: `--battlenet` and `d2r_maybe_link_checkrev` CMake wiring exist for `${D2R_APP_TARGET}`, but no Apple device has run them yet.

## Privacy notes

- With Battle.net on, the game does what it does on Windows: it talks to
  Blizzard's servers, and Blizzard sees the connection as it would from any
  client.
- The traffic log contains the bytes of the session, including account
  names in clear text. Keep it private; do not attach it to a public report
  without redaction.
