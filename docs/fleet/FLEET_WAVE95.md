# FLEET_WAVE95 — Battle.net classic, the unmodified client path (2026-12-08)

Objective (user, 2026-12-08): make Battle.net work exactly as the retail
Diablo II: Lord of Destruction 1.14d client does — the game's own logic,
unmodified, talking to the official classic Battle.net service — and let the
player install their own CD keys the proper way. This brings Battle.net into
scope. Until this wave it was listed as out of scope in `README.md` and
`RECOMP_STATE.md`; ADR-001 (recompile the original game logic, replace
platform services behind the original ABIs) is unchanged by it.

Round directory: `build/bnet/` (one round; sub-directory per lane; nothing
may be written elsewhere under `build/` — see `AGENTS.md`).

## Ground truth established by root before the lanes (Ghidra MCP, program
`/Game114d.exe-af0ea9`, the retail 1.14d `Game.exe` `631066c1…`)

- CD keys are NOT read from the registry. `0x5234d0` (the key loader, called
  from the SID_AUTH_CHECK sender `0x521dc0`) loads them from files whose
  names the code builds at run time through a substitution table:
  - classic key 0 → global `0x882744`: `font\font.gid`, else
    `data\global\sfx\cursor\wavindx.wav`;
  - a second classic slot → `0x882750`: `font\font.clh`, else
    `data\global\sfx\cursor\curindx.wav`;
  - expansion key → `0x88274c` (only when `0x408f20()` reports Lord of
    Destruction): `data\global\chars\am\cof\amblxbow.cof`.
  Each file is read whole (`0x41b650` → `0x41af60`, 0x400-byte cap) and
  validated by `0x5232b0` → `0x522e10`. The encoded file is 8 + 64·k bytes:
  a header (checksum, last-block length, pad) then 64-byte blocks decrypted
  with a stream seeded from a fixed 20-byte table (`0x522bc0`: `srand(0x150b)`,
  MSVC `rand`, zero bytes skipped). `0x523060` is an encoder-shaped routine
  with no callers in the PC build (the installer writes these files).
- The version check is the formula era, not the DLL era. The SID_AUTH_INFO
  reply handler `0x521220` stores the equation (`0x51e3b0`) and still asks
  BNFTP for the named file; `0x51e6d0` only calls `LoadLibraryA` +
  `CheckRevision` when the downloaded file is longer than 4 bytes. The public
  server catalogue that mirrors Battle.net lists `D2XP_114D` as
  `ver-IX86-1.mpq` with
  `A=3845581634 B=880823580 C=1363937103 4 A=A-S B=B-C C=C-A A=A-B`,
  revision hash `0x43f51a83`, exe info
  `Game.exe 05/31/16 19:02:24 3618792` — the same byte count as the
  retail `Game.exe`. So no downloaded x86 code ever runs, and `0x43f51a83`
  is a free fidelity oracle for the recompiled check.
- SID_AUTH_CHECK results (`0x5212d0`): 0 OK; 0x100 old version; 0x101
  unknown version; 0x102 revert; 0x200 invalid cdkey; 0x201 in use; 0x202
  disabled; 0x203 other product.
- The interactive host (`d2r-playhost`, `platform/apple/app_main.c` +
  `apple_game_launch.c`) links the Winsock lane but takes its mode only from
  `D2R_WINSOCK_MODE` (absent = offline) and its egress allowlist only from
  `D2R_WINSOCK_ALLOW` (default `127.0.0.0/8`; outside names resolve only
  under `0.0.0.0/0`). It presents the game as `C:\Game.exe`, current
  directory `C:\`, with `C:\` mapped onto the GameData folder. So key files
  belong at `<GameData>\font\font.gid` and
  `<GameData>\data\global\chars\am\cof\amblxbow.cof`.
- The restored `priv/game/1.14d/Game.exe` has the retail bytes and byte
  count but a 2026 modification time. The exe-info string carries the file's
  date, so a retail install's time stamp matters (exact rule to be
  established from the code).

## Roster

- **w95-cdkey** — RUNNING (2026-12-08 root launch): the CD-key file codec.
  Exact format from the code, an encode/decode pair, an installer tool, and
  proof that the game's own decoder (`0x5232b0` chain) reads the tool's
  files back to the key — run against the original x86 under Unicorn and
  against the lifted C. Offline; no network.
- **w95-bncs** — RUNNING (2026-12-08 root launch): first live contact.
  Build the 1.14d probe with the Winsock lane, press Battle.net, capture the
  traffic log, shots, path/registry logs and the game's own `BnetLog.txt`;
  name every gap with evidence; fix runtime adapters only (never game code,
  never traffic). Bounded number of connections; no logon or account
  attempts.

Root (parallel): the exe-info time-stamp rule and the install tool;
the host opt-in (`--battlenet`) and the key-install entry point once the
codec lane lands; the fold and commits.

## Root results, 2026-12-08 (before the lanes land)

- **Baseline green at `c9414967`**: `make BUILD_DIR=build/bnet/make poc test
  runtime` → exit 0, 36 runtime modules PASS, 0 FAIL
  (`build/bnet/baseline.log`).
- **The host opt-in** (`platform/apple/apple_network_policy.{h,c}`,
  `apple_game_launch.{h,c}`, `app_main.c`, `CMakeLists.txt`, `Makefile`,
  `tools/check_all.sh`, `tests/w95/network_policy_test.c`):
  `d2r-playhost --battlenet` (or `D2R_BATTLENET=1`) switches the Winsock lane
  to real sockets and the egress allowlist to `0.0.0.0/0` before any lane
  registers; `--net-log PATH` (or `D2R_NET_LOG`) takes the lane's JSON-lines
  traffic log, mode 0600, closed after the reset summary. The policy is one
  pure function (`decide`) and one quiescent `apply`; nothing inspects or
  edits traffic.
  - `make BUILD_DIR=build/bnet/make test-network-policy
    test-network-policy-sanitize`: PASS plain and under ASan/UBSan
    (`offline unless opted in; opt-in opens 0.0.0.0/0; no socket opened`).
  - The three changed units compile under GCC and Clang
    (`-std=c11 -Wall -Wextra -Werror`), also with the define sets of the two
    `app_main.c` checks (`bootwiring`, `launchpaths`).
  - A `d2r-playhost` linked from those objects and the Wave-94 archives
    (`build/bnet/host/d2r-playhost`), run offscreen against a reflink copy
    of `priv/game/1.14d` with `--battlenet --net-log`:
    `Battle.net is enabled for this run … (real Winsock, egress 0.0.0.0/0)`,
    `PREFLIGHT entry=0x00682985 imports=371 bound=371 unbound=0`,
    `DONE rc=0 exit_code=0 gdi_presents=40`; the log holds the game's own
    start-up (`WSAStartup`, `gethostname`, `gethostbyname`, `WSACleanup`) and
    no connection. The same run without the flag: no such line, an empty
    log, `DONE rc=0`.
- **The gateways are reachable from this machine**: a bare TCP connect to
  port 6112, closed at once, no data sent — `europe.battle.net`
  (37.244.28.156) 20 ms, `useast.battle.net` (137.221.106.68) 150 ms,
  `uswest.battle.net` (137.221.106.160) 152 ms, `asia.battle.net`
  (117.52.35.63) 264 ms.
- **`data\global\gateways.txt`** (418 B) and **`data\global\realms.bin`**
  (97 B) are in `patch_d2.mpq` (and `d2exp.mpq`); `tools/mpq.py` reads the
  first: version 1002; gateways `uswest` (ZONE 8), `useast` (ZONE 6),
  `asia` (ZONE -9), `europe` (ZONE -1).
- **Queued root fix (after the BNCS lane lands, to avoid two writers on
  `winsock_adapters.c`)**: under an all-address allowlist the lane answers
  the machine's own name with the system resolver, which on this Linux box
  maps the host name to `127.0.1.1` in `/etc/hosts`; Windows answers with
  the interface address. The game uses that value as its local IP, so the
  own-name case should always come from `interface_addresses()`.
- **The missing-key warning** (`apple_network_policy.c`
  `d2r_apple_battlenet_keys_present`, `apple_game_launch.c`): with
  Battle.net on, the launch names the game folder and says no CD-key file is
  in it when the game would find none (`font/font.gid` or
  `data/global/sfx/cursor/wavindx.wav` for Diablo II;
  `data/global/chars/am/cof/amblxbow.cof` for Lord of Destruction; a regular
  file is required). Evidence: `build/bnet/host/run-c.stderr.txt` (warning)
  and `run-d.stderr.txt` (quiet with files at those paths). Covered in
  `tests/w95/network_policy_test.c`.
- **The retail time stamps, pinned**: the 1.14d patcher stamps
  `Game.exe` with FILETIME `0x01D1BB6EF7C416A0` = 2016-05-31 19:02:24.807
  UTC (`PatchHeader.filetime` in `LODPatch_114d.exe`, read with
  `tools/mpq.py`), which is the `05/31/16 19:02:24` in the exe-info string;
  the classic one is `0x01D1BB6EFC4D1674` = 19:02:32. So the client renders
  the stamp in UTC. `tools/first_run/restore_game_data.py` now pins the seven
  patched loose files' times and applies them (commit `b1579841`; 43/43
  tests). Not yet applied to `priv/game/1.14d/` — after the BNCS lane's
  runs, so its before/after evidence stays clean.
- User guide: `docs/platform/BATTLENET.md` (what is verified, what is not).
- **The launch repairs a lost time stamp** (`platform/apple/apple_retail_time.{h,c}`,
  `runtime/src/sha256.{h,c}` + `sha256_test.c`, `apple_game_launch.c`): with
  `--battlenet`, before the game starts, `Game.exe` gets the patcher's
  FILETIME when — and only when — the file's own content hashes to the
  retail digest (the unit reads and hashes the file itself, so identity is
  bound to the path it stamps; "already right" is judged to the second, the
  granularity the game reads). SHA-256 is authored C11, pinned by the FIPS
  examples, the one-million-`a` vector and 11 padding boundaries
  (`make runtime` runs `sha256_test`). Evidence in the real host:
  `build/bnet/host/run-e.stderr.txt` — "Game.exe had lost the time the
  patcher stamped on it; set it back to 2016-05-31 19:02:24 UTC" and the
  file then reads `2016-05-31 19:02:24.807491200 UTC`, digest unchanged;
  `run-f` (next run) silent; `run-g` (no flag) leaves a deliberately wrong
  time alone. Lanes: `test-retail-time(-sanitize)`; the install tool's test
  pins the C constants to the Python ones (`test_retail_game_exe_pins_match_the_host`).
  This is what makes a phone copy that lost its times usable for Battle.net.
- The exe-info string's date: `0x416400` returns a file's last-write
  FILETIME (direct file: `GetFileTime`; MPQ file: the entry's FILETIME). No
  `mm/dd/yy` format string exists in the binary, so the string is assembled
  elsewhere in the version-check module (the BNCS lane is reading it).
