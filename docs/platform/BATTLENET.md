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
  - Diablo II (classic, 16 characters): `d2sfx.mpq` →
    `data\global\sfx\cursor\wavindx.wav`
  - the owner name the installer asks for: `d2sfx.mpq` →
    `data\global\sfx\cursor\curindx.wav`
  - Lord of Destruction (expansion, 26 characters): `d2char.mpq` →
    `data\global\chars\am\cof\amblxbow.cof`

  The files are in the game's own encoded format, not plain text.

## CD keys — status

The codec is done and proved: the installer's encoder is byte-identical to
the game's own encoder (run under the Unicorn development tool), and the
recompiled game's decoder agrees. Writing the files into the archives the
way the retail installer does is the `w95-keympq` lane. No key has been
installed yet. Keys are never passed on a command line, logged, or
committed.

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

In progress: the complete translation and its proof; the trust check and
the module's crypto and version functions; loading the translated module
behind `LoadLibraryA`. Facts and lane reports: `docs/fleet/FLEET_WAVE95.md`.

## Not verified yet

- The logon beyond the first packets: the version check, the key check
  (`SID_AUTH_CHECK`), the account logon screen.
- Anything on macOS or iOS. The app now has a switch (the standing
  `--battlenet` option), but no Apple device has run it.

## Privacy notes

- With Battle.net on, the game does what it does on Windows: it talks to
  Blizzard's servers, and Blizzard sees the connection as it would from any
  client.
- The traffic log contains the bytes of the session, including account
  names in clear text. Keep it private; do not attach it to a public report
  without redaction.
