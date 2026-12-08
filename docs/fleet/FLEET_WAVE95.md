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
- The version check — **corrected the same day; see "Root finding" below.**
  The reading here, from the code alone, was the formula era: the
  SID_AUTH_INFO reply handler `0x521220` stores the equation (`0x51e3b0`),
  still asks BNFTP for the named file, and `0x51e6d0` only calls
  `LoadLibraryA` + `CheckRevision` when the downloaded file is longer than
  4 bytes. That last step is the live path: the public server catalogue
  (which mirrors what a private server sends) lists `ver-IX86-1.mpq` and a
  long equation, but **Blizzard's live server sends `CheckRevision.mpq`
  holding a 290 KB signed x86 module** that the game loads and calls. The
  revision hash `0x43f51a83` for a 3,618,792-byte `Game.exe` remains the
  public reference value.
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

- **w95-cdkey** — LANDED (2026-12-08; `docs/fleet/status/w95-cdkey.md`,
  folded in `9fff651e`): the codec equals the game's own code byte for byte
  (the retail encoder `0x523060` under Unicorn matches `cdkey.encode` on 26
  payloads; the validator, the table, the IDEA schedules and the hash
  contexts of `0x522c30` are equal; the recompiled game's functions agree).
  The file is the encoder's output verbatim — `k` blocks of 64 bytes, then
  the 8-byte trailer. The key alphabet is 24 characters,
  `246789BCDEFGHJKMNPRTVWXZ`. The installer writes the two key files
  (mode 0600), optionally the owner file; never prints a key.
  Root re-ran: `cdkey_test` 28 OK with the x86 oracle, the oracle itself
  0 failed; registered in `make test`.
- **Where retail keeps the keys (root, 2026-12-08).** The lane found that
  the game's loader reads loose key files only with the game's `DIRECT`
  setting on and could not tell how retail meets that. Community
  documentation long names the place: **the retail installer writes the key
  files into the game's archives** — classic key
  `d2sfx.mpq!data\global\sfx\cursor\wavindx.wav`, owner name
  `d2sfx.mpq!data\global\sfx\cursor\curindx.wav`, expansion key
  `d2char.mpq!data\global\chars\am\cof\amblxbow.cof` — exactly the loader's
  search order after its Warcraft-III-style first candidates. So no
  `D2.ini`, no `DIRECT`.
- **w95-keympq** — RUNNING (2026-12-08 root launch): an MPQ writer that
  appends a named file to a copy of an archive (and `strip`, its exact
  inverse), read back by both the Python and the C reader; the recompiled
  game's loader returns the keys from the archives in an offline boot with
  no loose files and no `D2.ini`; the installer does it the retail way
  (copy-on-write, a receipt with no key material, `uninstall`).
  Brief: `build/bnet/briefs/w95-keympq.md`.
- **w95-bncs** — LANDED (2026-12-08; `docs/fleet/status/w95-bncs.md`):
  first live contact. Three live runs (6 of 8 connections), all the same
  shape: gateway by time zone, BNCS connect, `SID_AUTH_INFO`, `SID_PING`
  echoed, the server's reply, the full download — then the game's own
  "Unable To Identify Version". Landed with it: `tools/bnet/run_bnet.py`
  (runner + passive analyser), three data-only probe scripts, a minimal
  `--winsock/--winsock-allow/--winsock-log` passthrough in `run_boot.py`,
  and the own-hostname fix in `winsock_adapters.c` (interface addresses
  under every allowlist; proven on the wire in live-03: `192.168.1.93`
  first), pinned by `tests/w80_tcpip/winsock_contain_test.c`. Root re-ran
  the socket suites, the four containment variants and the runner tests:
  all pass.
- **w95-modlift** — RUNNING (2026-12-08 root launch, after the owner's
  decision ADR-004): translate Blizzard's `CheckRevision.dll` with the
  game's pipeline to a complete, separately named second image, and prove
  it against the original x86 under Unicorn (whole-export run and a
  per-function sample). Brief: `build/bnet/briefs/w95-modlift.md`.
- **w95-crypto** — RUNNING (2026-12-08 root launch): a real Authenticode
  trust check (WINTRUST `WinVerifyTrust`, the CRYPT32 signer-name path the
  game's `0x517c30` uses) and the crypto and version functions the module
  imports (CRYPT32, ADVAPI32 CryptoAPI hashing, VERSION), with Win32
  semantics; synthetic signed fixtures for the committed tests, the real
  signed files for local evidence. Brief: `build/bnet/briefs/w95-crypto.md`.
- **w95-modload** — RUNNING (2026-12-08 root launch): the runtime side of
  ADR-004 — `LoadLibraryA` of the extracted module loads the translated
  second image only when the file's sha256 is a build that was translated,
  binds its imports, runs its entry point on the calling guest thread, and
  `GetProcAddress` answers with the translated export; `FreeLibrary`
  detaches. Tested with a synthetic module. Brief:
  `build/bnet/briefs/w95-modload.md`. Root wires the host with the real
  library at fold.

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

## Root finding, 2026-12-08 — what the live version check really is

Read from the BNCS lane's `live-01` run (`build/bnet/w95-bncs/live-01/`),
the retail code, and the server's own bytes (reassembled from the traffic
log into `build/bnet/root/dl/`; never committed).

- The exchange is the game's own, end to end: `europe.battle.net`
  (37.244.28.156, picked by time zone), TCP 6112, client `SID_AUTH_INFO`
  (`IX86`, `D2XP`, version byte 0x0E, local IP 192.168.1.93), server
  `SID_PING` echoed, server `SID_AUTH_INFO` reply: logon type 0, file
  **`CheckRevision.mpq`**, equation **`JVT24gAA`** (a short packed string
  that differs per connection — `7ovb3AAA`, `Tsg/pAAA` in the next runs —
  not the long `A=… B=… C=…` form the public catalogue shows). Then a
  second connection downloads the file: reply `u32 42`, then the record
  `u64 size 168704` · `u32 0` · `u64 FILETIME 0x01dcd2b864ba0400` =
  2026-04-23 00:30:32Z · `"CheckRevision.mpq"` (offsets 4, 12, 16, 24 —
  root's first reading of the order was wrong; the lane's is right), then
  the 168,704 bytes, byte-identical in all three runs (sha256
  `70ce2184…`).
- **The earlier "formula era" reading was wrong for the live service.**
  `CheckRevision.mpq` is an MPQ holding **`CheckRevision.dll`, 289,952
  bytes**, plus `(signature)`. The game (`BnDownload.cpp`, `0x51e6d0` →
  `0x51e490`) saves the download as `CheckRevision.mpq`, opens it as an
  archive, extracts `CheckRevision` to `%TEMP%\CheckRevision.dll`, checks
  with CRYPT32 that it is signed by "Blizzard Entertainment, Inc."
  (`0x516de1`), then `LoadLibraryA`s it and calls its export
  `CheckRevision(exe path, version string, &hash, equation, …, exe-info)`.
- The module: PE32 i386, linked 2020-02-25, image base 0x10000000,
  Authenticode-signed (blob names Blizzard Entertainment, DigiCert,
  GlobalSign); sha256 `1851d748…`. It exports `CheckRevision` and imports
  **90 functions**: CRYPT32 (8: `CryptQueryObject`, `CryptMsgGetParam`,
  `CertFindCertificateInStore`…), WINTRUST (`WinVerifyTrust`), VERSION
  (3), ADVAPI32 CryptoAPI hashing (6), USER32 (2), KERNEL32 (70: files,
  heap, TLS, locale, time, `IsDebuggerPresent`, `MessageBoxW`…). `Game.exe`
  itself is Authenticode-signed too (6,120 bytes), so the module can verify
  the game as well.
- **Why run 1 stopped:** the game wrote `CheckRevision.mpq`, opened it,
  and tried to create `C:\Temp\CheckRevision.dll` → error 3, path not found.
  `GetTempPathA` is answered with a fixed `C:\Temp\`
  (`runtime/src/import_gap_adapters.c:44`, "bring-up contract") and nothing
  creates that folder. It then deleted the download and took its own
  "Disconnect from BNET" path — before `SID_AUTH_CHECK`. The screen reads
  "Unable To Identify Version — Battle.net is unable to properly identify
  your application version." (the lane's shots).
- **Consequence:** a faithful logon needs (1) a temp folder, (2) a real
  Authenticode check of the module before anything runs it (the runtime's
  CRYPT32/WINTRUST shims are unimplemented today), and (3) a way to run
  Blizzard's 32-bit x86 module with its 90 imports behaving as on Windows.
  (3) is new to this project, which never executes x86. Facts for that
  decision: Unicorn 2 is GPL-2 and JIT-based; iOS support there is
  "wontfix"; a no-JIT interpreter build exists only as an unmerged pull
  request. `build/bnet/root/dl/` holds the module for offline study.
- Smaller facts from the same run: the own-hostname lookup answers
  `127.0.1.1` and the game logs it as "Local IP", but the `SID_AUTH_INFO`
  packet carries the socket's real address (`getsockname`), so the protocol
  is not affected; at start-up the game deletes stale `CheckRevision.mpq`
  and `CheckRevision.dll`.
- **`live-02`** (the lane, after staging `C:\Temp` through `--state-dir`):
  `C:\Temp\CheckRevision.dll` is now created (`CreateFileA … eax=0000000d`)
  — the lifted Storm unpacked the server's archive — and the game then
  fails its trust check of the module at **`WinVerifyTrust`** (`0x517bd0`):
  `0x517ad6` accepts only `ERROR_SUCCESS`, the shim answers
  `TRUST_E_NOSIGNATURE` by contract (`runtime/src/win32_114d_adapters.c:380`),
  so `0x516de1` returns 0 and the CRYPT32 signer-name query (`0x517c30`,
  "Blizzard Entertainment, Inc.") is never reached. (Root's first reading
  blamed `LoadLibraryA "advapi32.dll"`; that call is Storm's optional
  archive-signature path and did not stop the extraction.) The game deletes
  both files and disconnects. So the chain is now exactly: temp folder →
  real trust check → run the module → key check → logon.
- **Feasibility probe — the project's own pipeline translates the module.**
  Root ran the real export and lifter on the extracted `CheckRevision.dll`
  (`build/bnet/root/lift/`; nothing committed):
  - `tools/ghidra/run_headless.sh -k checkrev … seed_functions.py` (empty
    seed list): wall 41 s; 1,373 non-thunk functions; 330,762 P-code ops;
    PCODEFAIL 0; BRANCHIND 51 (39 with resolved targets), CALLIND 572;
    x87 float ops in 66 functions. About 9 % of `Game.exe` (14,638
    functions, 3,800,882 ops).
  - `tools/recomp/pcodelift.py … --chunk 200`: 5.9 s; **330,668 of
    330,762 ops lifted, 4 hooked, 90 trapped (0.03 %)** — the 90 are
    INT_LEFT/INT_OR/INT_RIGHT/INT_ZEXT in one unmapped space (id 417).
  - All 7 generated translation units and `targets.c` pass
    `gcc -std=c11 -O1 -Wall -Wextra -Werror -fsyntax-only` unchanged.
  So "translate the module ahead of time and run it natively, like the
  game itself" is realistic; what remains is the known work: the trapped
  space, the indirect-call targets, import thunks for its 90 imports
  (18 crypto/trust/version ones do not exist yet), the module's own CRT
  and TLS start-up, and a real Authenticode check.
- The exe-info string's date: `0x416400` returns a file's last-write
  FILETIME (direct file: `GetFileTime`; MPQ file: the entry's FILETIME). No
  `mm/dd/yy` format string exists in the binary, so the string is assembled
  elsewhere in the version-check module (the BNCS lane is reading it).
