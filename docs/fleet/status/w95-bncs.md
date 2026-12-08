# w95-bncs — first live contact with classic Battle.net (2026-12-08)

Worktree `t3code/0a611284`, lane start at `c9414967` (HEAD moved to
`e78877dd` while the lane ran; root's parallel commits are noted below).
Everything under `build/bnet/w95-bncs/` (the launch message's build directory;
the brief's text said `build/bnet/probe/` — I followed the launch message).

**Plainly, how far the client got:** from the main menu the recompiled 1.14d
client, unmodified, resolved its gateway, opened the BNCS connection, sent
`SID_AUTH_INFO`, answered `SID_PING`, received the server's `SID_AUTH_INFO`
reply, opened a second connection and downloaded the complete 168,704-byte
file the server named — all in 0.22 s — and then **stopped at its own version
check**: the file is `CheckRevision.mpq`, which holds a Blizzard-signed
32-bit DLL that the game must extract, trust-check, load and call. This
runtime cannot run that module, so `SID_AUTH_CHECK` was never built or sent,
no CD key was ever needed, no logon screen appeared, and no dialog mentioned
a CD key. The screen reads **"Unable To Identify Version — Battle.net is
unable to properly identify your application version."**

Connections used: **6 of 8** (live-01: 2, live-02: 2, live-03: 2; every
other run: 0). No logon, no account, nothing typed.

## FILES

Created:
- `tools/bnet/run_bnet.py` — the lane's runner and analyser: runs
  `run_boot.py` once per run, converts shots, rebuilds the streams, decodes
  the exchange passively (public BNCS field layout; observed framing), counts
  connects, keeps the game's own files under `guest/`, then removes the 1.9 GB
  staged sandbox (`--keep-sandbox` to opt out).
- `metadata/boot/battlenet-probe-menu.txt`, `battlenet-probe.txt`,
  `battlenet-probe-exit.txt` — data-only scripts (press BATTLE.NET, shoot,
  stop; or OK → EXIT DIABLO II).
- `docs/fleet/status/w95-bncs.md`, `docs/fleet/outbox/w95-bncs.md` (this).

Changed:
- `tools/recomp/run_boot.py` — minimal passthrough: `--winsock real|offline`,
  `--winsock-allow LIST`, `--winsock-log` (traffic log to
  `<out>/<plan>.winsock.jsonl`); `parse_output` keeps the probe's `WINSOCK` /
  `WINSOCK-SETUP` lines; defaults untouched (offline).
- `runtime/src/winsock_adapters.c` — one fix (below): the machine's own name
  answers from `interface_addresses()` under **every** allowlist. Containment
  defaults untouched (offline; `127.0.0.0/8`). This is the fix root had
  queued "after the BNCS lane lands"; it is done, do not apply it twice.
- `tests/w80_tcpip/winsock_contain_test.c` — pins that fix.
- `docs/reversing/adapters/WINSOCK.md` — dated note (transport evidence; the
  own-name rule).

Build (untracked, under `build/bnet/w95-bncs/` only): run directories
`offline-01-menu`, `offline-02-bnet`, `offline-03-toolcheck`,
`offline-04-exit`, `offline-05-toolcheck2`, `real-default-01`, `live-01`,
`live-02`, `live-03` (+ `live-02-state`, `offline-04-state`), `ghidra/`
(decompiles and listings I read), `tests/` (containment-test binaries),
`make/` + `make.log`, `pe-iat.txt`, `pe-imports.txt`, `tools/` (two
read-only PE import-name listers). `live-02/extracted/` holds the module
taken from the captured archive (build only).

Not touched: lifted game code, `priv/`, `reference/`, `platform/`,
`build/w94-100pct/`, the codec lane's `tools/bnet/cdkey.py` and
`tests/w95/`. The staged sandboxes were deleted after their guest-written
files were copied to `guest/`: the install sources under `priv/` are
symlinks onto another filesystem, so the runner's reflink falls back to a
full copy (1.9 GB per run, 17 GB after eight runs; now 983 MB in total).

## WHAT WAS PROVEN

1. **The probe is reproducible.** `python3 tools/bnet/run_bnet.py NAME
   --script metadata/boot/battlenet-probe.txt --mode real --allow 0.0.0.0/0`
   builds (GCC 16.1.1, 0 warnings, 371/371 IAT imports bound) and runs the
   1.14d client to the menu in ~16 s of game time; each run keeps traffic log
   (`entry114d.winsock.jsonl`, `.winsock-events.txt`), shots as PNG
   (`entry114d.shots/`), stdout with `WINSOCK mode=real allow=0.0.0.0/0 log=fd
   socket_stub_rc=24 winsock_rc=30 want=30 order=ok`, stderr, paths and
   registry logs, the streams (`streams/`), `entry114d.bncs-timeline.txt`,
   `analysis.json` (report.json provenance: `stable: true`, measurements
   "final"), and the game's own `BnetLog.txt` / `GameLogs/D2<yymmddhh>.txt`
   under `guest/`. Offline (`--mode offline`) and with the default allowlist
   (`real-default-01`) the same press shows "Unable To Connect" with 0
   connects; real mode with the default allowlist logs
   `d2r-winsock: BLOCK gethostbyname europe.battle.net (allow 127.0.0.0/8)`
   and refuses before any host syscall.
2. **Gateway selection is the game's own and is right for this host.**
   - At menu init the game reads `HKCU\Software\Battle.net\Configuration`
     "Override Battle.net gateways" (absent) then "Diablo II Battle.net
     gateways" (absent on a fresh sandbox), loads `DATA\GLOBAL\gateways.txt`
     (`BNGatewayAccess::Load` 0x5186d0 → `FUN_00518300`), writes the default
     list (`RegSetValueExA`, type 7: `1002`, `30`, `uswest.battle.net`, `8`,
     `U.S. West`, `useast.battle.net`, `6`, `U.S. East`, `asia.battle.net`,
     `-9`, `Asia`, `europe.battle.net`, `-1`, `Europe`; `entry114d.registry.txt`
     and paths rows 371–388), and auto-picks.
   - The rule: `GetSystemTimeZone` (0x517e60) returns
     `TIME_ZONE_INFORMATION.Bias` only (listing 0x517eb8; no standard or
     daylight bias; English–Australia is special-cased to 480);
     `PickClosestZone` (0x518580) takes the gateway whose hours×60 is nearest
     that bias. `GetTimeZoneInformation` was called 3× (COUNT line); the shim
     reports the host zone in effect now (Europe/Copenhagen, −60) — correct
     here. The game's own log (`live-02/guest/Diablo II/BnetLog.txt`):
     `Find gateway closest to -1.00` → `Gateway 4 (europe.battle.net at GMT
     -1) is closest to -1.00`; the menu shows "GATEWAY : EUROPE"
     (`offline-01-menu/entry114d.shots/01-menu-settled.png`).
   - Live: `gethostbyname europe.battle.net → 37.244.28.156` (one address).
3. **The BNCS exchange, rebuilt from the traffic log**
   (`live-01/entry114d.bncs-timeline.txt`, `live-01/streams/`). Framing as
   observed: the client opens with one `01` byte, then packets are `FF, u8 id,
   u16 length` (header included). Per-run timeline (live-01, seconds after
   the first logged call; the click was ~16.3 s; live-02/03 have the same
   shape):

   | t | call | bytes | game code |
   |---|---|---|---|
   | 0.000 | WSAStartup(1.1), gethostname, gethostbyname(`m1box`), WSACleanup | — | Fog `0x40df60` (local-IP string) at menu init |
   | 16.333 | WSAStartup | — | thread `0x51d1c0` "Connecting to Battle.net..." → `0x51ca90` |
   | 16.351 | gethostbyname(`europe.battle.net`) | — | `0x51bee0` GetServersList |
   | 16.363 | socket, setsockopt ×3 (TCP_NODELAY, SO_KEEPALIVE, SO_SNDTIMEO 3000), FIONBIO 1, connect (nonblocking, 10035) | — | Fog `0x40d8e0` from `0x51ca90` ("Client->BNet") |
   | 16.391 | send | 1 = `01` | `0x51ca90` → Fog `0x40dcc0` |
   | 16.391 | send | 58 = `SID_AUTH_INFO` | built by `0x521bf0` |
   | 16.411 | recv / send | 8 = `SID_PING`, echoed byte-for-byte | receive thread `0x51c7e0` → dispatcher |
   | 16.429 | recv | 51 = `SID_AUTH_INFO` reply | handler `0x521220`: stores the value string (`0x51e3b0`), clears the ready flag (`0x51ea80`), `0x51f910` → thread `0x51f310` |
   | 16.448 | connect (blocking, rc 0) | — | `0x51f310` (BNFTP) |
   | 16.448 | send | 1 = `02`; 50 = request (built by `0x51f910`) | `0x51f310` |
   | 16.487–16.551 | recv | 4 + 38 header; 115×1460 + 804 = 168,704 | `0x51f310` |
   | 16.552 | closesocket (BNFTP) | — | `0x51f310` → `0x51fab0` "Processing Version file" |
   | 16.835 | closesocket (BNCS) | — | the game's own disconnect after the failed check |

   The attribution of sends/receives to functions is from the decompiles and
   the event order (the decompiler drops register arguments); it was not
   traced at runtime. `0x5212d0` (the `0x51` result handler) was never
   reached.
   - Client `SID_AUTH_INFO`: protocol 0, platform `IX86`, product `D2XP`
     (expansion), version 14, language `enUS`, local IP `192.168.1.93`
     (from `getsockname`, event 16), UTC offset +60 min (the game derives it
     itself from `GetSystemTime`/`GetLocalTime`), locale `0x409`, UI language
     `0x409`, `USA`, `United States` (the adapters' fixed answers, which match
     this host's `en_US.UTF-8`).
   - Server `SID_AUTH_INFO` reply: protocol 0, dword +4 `0xb3e19f80`, dword +8
     `0x2b26bf` (both differ per connection), MPQ FILETIME `0x1dcd2b864ba0400`
     = 2026-04-23 00:30:32Z, file **`CheckRevision.mpq`**, value string
     **`JVT24gAA`** (live-02: `7ovb3AAA`, live-03: `Tsg/pAAA` — short and
     per-connection, not the catalogue's `A=… B=… C=…` equation).
   - BNFTP request: `u16 50`, `00 01`, `IX86`, `D2DV` (hard-coded in
     `0x51f910`), three zero dwords, the same FILETIME, `CheckRevision.mpq`.
     Reply: `u32 42`, then the record `u64 size 168704`, `u32 0`,
     `u64 FILETIME 0x1dcd2b864ba0400`, `"CheckRevision.mpq"`, then the
     file. (Root's note
     has this header as `u64 size, u64 time, u32`; the offsets are 4, 12, 16,
     24.)
   - The file, all three runs byte-identical: sha256
     `70ce218463f1eda77e1c0a25985395159cc958072a8e989209d05307e4f97528`,
     MPQ v1 with members `CheckRevision.dll` (289,952 bytes, compressed,
     encrypted) and `(signature)` (72 bytes) — `tools/mpq.py list`.
4. **The version check is the module path, and this runtime stops in it.**
   From the code (listings under `ghidra/`): the reply handler clears the
   ready flag and starts the download; `0x521dc0` (the `SID_AUTH_CHECK`
   sender) waits for it, then calls `0x51e6d0`, which reads the file,
   extracts `<temp>\CheckRevision.dll` (`0x51e490`), requires
   `0x516de1` (Blizzard signature), then `LoadLibraryA` + `GetProcAddress`
   ("CheckRevision") and calls it with the equation and three output
   parameters (exe version, exe hash, exe-info string). A zero result makes
   the sender set state 1 and return without sending anything. The equation
   string has no other reader in `Game.exe` (xrefs of `0x881e60`: the store
   and this call).
   From the runs:
   - `live-01` (as staged): `CreateFileA "CheckRevision.mpq"` → handle;
     `CreateFileA "C:\Temp\CheckRevision.dll"` → `ffffffff err=3`
     (paths rows 440–449); the game deletes the download and closes BNCS
     0.28 s after the last read. Frame from +5 s to +70 s: "Unable To
     Identify Version" (`live-01/entry114d.shots/01-bn-01.png`,
     `08-bn-08.png`, `14-bn-14.png`).
   - `live-02` (with `C:\Temp` present, staged through run_boot's
     `--state-dir`): `CreateFileA "C:\Temp\CheckRevision.dll" → eax=0000000d`
     — the lifted Storm unpacked the server's archive — then
     `COUNT WINTRUST!WinVerifyTrust 2`, no `LoadLibraryA` of the module,
     both files deleted by the game. The check fails at `WinVerifyTrust`
   (`0x517bd0`, thunk `0x6b00f6`): `0x517ad6` returns 0 only for
     `ERROR_SUCCESS`; the shim answers `TRUST_E_NOSIGNATURE` by contract
   (`runtime/src/win32_114d_adapters.c:380`), so `0x516de1` returns 0 and the
   CRYPT32 signer-name query (`0x517c30`) is never reached. The
   `LoadLibraryA "advapi32.dll" → 0` row before the extraction is Storm's
   `0x4172f0` (archive signature through CryptoAPI); it did not stop the
   extraction. (Root's record names advapi32/CRYPT32 as the failing check;
   by the listing it is `WinVerifyTrust`.)
5. **The module itself** (`live-02/extracted/`, from the captured archive):
   PE32 i386 DLL for Windows 5.01, 289,952 bytes, sha256
   `1851d748851dfc6fda60e696aaa8c4ba9a96c367eee1c14470b416d11f55e20b`, PE
   time stamp 2020-02-25 21:55:44Z, embedded signature (6,304 bytes), one
   export `CheckRevision`; imports crypt32 (8), version (3), wintrust (1),
   advapi32 (6 hashing), user32 (2), kernel32 (70).
6. **`BnetLog.txt` needs a normal exit.** The logger (`0x518d40`) writes a
   Fog buffered stream closed only by an atexit handler (`0x6cb430 →
   0x41fd00`); after a forced `stop` the file is 0 bytes (live-01). With OK
   (398,432) → main menu → EXIT DIABLO II (400,551) the game left by its own
   `exit()` (probe status `guest-exit`, rc 0) and the log has 988 bytes,
   ending `Connected to server 37.244.28.156` / `accessing accounts` /
   `Checking for the latest version` — "Connected to Battle.net" is never
   logged (`live-02`, `live-03`).
7. **Adapter fix, proven on the wire.** Under `0.0.0.0/0` the own name went
   to the system resolver: live-01/live-02 `gethostbyname m1box →
   ['127.0.1.1']` (a `/etc/hosts` alias; under the default list it was
   `['127.0.0.1']`). After the fix live-03 logs
   `['192.168.1.93', '100.105.11.103', '172.20.0.1', …]`, the exchange is
   unchanged, and the probe still ends `guest-exit` rc 0.

## WHAT WAS NOT PROVEN

- **The version check passing.** The client never produced an exe version,
  exe hash or exe-info string; `0x43f51a83` was neither reproduced nor
  refuted. The recompiled check has no fidelity oracle yet: the module's
  output is produced by code this runtime cannot run, and the server's value
  string is per-connection.
- **The exe-info rule (UTC or local, which fields).** `Game.exe` does not
  build the string: `FileTimeToLocalFileTime` is called only at `0x43e51a`
  (`FUN_0043e4c0`), `FileTimeToSystemTime` only at `0x43e471`, `GetFileTime`
  at `0x41646d` and `0x51e671` (IAT xrefs); the string is the third output
  of the module's export (`0x51e8b6`). The module imports no
  `GetFileTime`/`FileTimeTo*` and its strings show no such name, so the rule
  is not readable statically from either binary by this lane. Related
  staging fact: `install_data` copies with `cp -L --reflink=auto` (no `-p`),
  so a sandbox `Game.exe` carries the copy time, not the install's (source
  mtime 2026-12-07 06:00:45, copy 2026-12-08 21:04:19).
- **Anything at or beyond `SID_AUTH_CHECK`**: key records, the server's
  answer, the logon screen. Not reached; no CD-key file exists yet.
- **Retail-Windows comparison.** No original client was run; "as the retail
  client would" rests on the code and on the frames and logs above.
- **Other hosts and seasons.** One gateway, one time zone (winter), one
  locale, one network. The gateway auto-pick under daylight saving was not
  exercised.
- **`data\global\gateways.txt` itself** was not extracted by me; the default
  list is read from the registry write the game made.

## GAPS (evidence → classification)

- **G1. The game must run the server-delivered module.** `0x51e6d0`/`0x51e490`;
  live-01/live-02 exchange. Architectural, not an adapter deficiency: a
  static recompilation cannot `LoadLibraryA` an x86 DLL. Root's lift probe
  (`e78877dd`) shows the pipeline translates it; the runtime needs a way to
  bind the module's name to lifted code behind `LoadLibraryA`/
  `GetProcAddress`. Proposal only.
- **G2. Trust check of the module.** `WinVerifyTrust` shim refuses by
  contract; `0x516de1` then stops before `0x517c30` (CRYPT32: signer name
  must be "Blizzard Entertainment, Inc."). Policy plus missing behaviour:
  once G1 exists the game still needs a real "trusted" answer, which means a
  real Authenticode verification of the module (WINTRUST + CRYPT32 shims do
  not exist). Proposal only; the refusal is correct until then.
- **G3. Temp directory.** `GetTempPathA` answers the fixed `C:\Temp\`
  (`import_gap_adapters.c:44`, documented "bring-up contract") and no
  sandbox stage creates it → `err=3` in live-01; Windows always has a temp
  directory. Environment/staging deficiency, small: stage the directory the
  shim names (run_boot `install_data`), or answer with the profile's own
  `…\Local Settings\Temp\` and stage that. Not fixed (outside the minimal
  passthrough I was allowed in `run_boot.py`; the adapter answer is pinned by
  other lanes' tests). I staged it for live-02 through `--state-dir` only.
- **G4. Own-name resolution under `0.0.0.0/0`** — runtime deficiency, **fixed**
  (adapter, test, doc; see 7).
- **G5. `GetTimeZoneInformation` reports the offset in effect now** as a
  fixed `Bias` (`kernel32_process_adapters.c:293`, documented). No effect
  here; in a DST month the auto-pick can differ from Windows near a midpoint
  (e.g. a UTC−7 zone reads 360 → U.S. East instead of a tie). Documented
  limit; would need real zone rules. Proposal only.
- **G6. Fixed locale answers** (`0x409`, `USA`, `United States`,
  `enUS`) — stand-ins; they match this host. No effect observed; unknown
  whether the service uses them. Leave.
- **G7. `LoadLibraryA("advapi32.dll") → NULL`** — lifted code skips the
  optional CryptoAPI paths (Storm archive signature `0x4172f0`; Fog process
  DACL `0x4061c0`; `SystemSurvey.exe` trust at startup `0x405a70`). No effect
  observed on this path. Not yet known whether skipping Storm's archive
  verification matters. `LoadLibraryA("kernel32.dll")` succeeds;
  `GetProcAddress("GetSystemDefaultUILanguage")` yields the fallback
  `GetSystemDefaultLangID` (COUNT 1) — same value on a single-language
  system.
- **G8. Staged `Game.exe` time** (see "not proven"): staging deficiency for
  the exe-info string once G1–G2 exist. Proposal: copy with `-p`, or stamp
  the patcher's time as root's install tool now does.
- **G9. Budget facts for future live lanes** (not gaps): the connect loop
  tries one address every 5 s up to 32 if connects do not complete; the
  download thread retries a failed connect up to 4 times with `Sleep(1000)`;
  a run that ends with `stop` leaves `BnetLog.txt` empty.

## VERIFICATION

- `make BUILD_DIR=build/bnet/w95-bncs/make poc test runtime` → **exit 0**,
  0 FAIL lines, 105 PASS lines (`build/bnet/w95-bncs/make.log`); every
  Python group `OK`. Against root's `build/bnet/baseline.log` (exit 0, 103
  PASS): the two extra PASS lines are `runtime/sha256` (a module another
  lane added to the shared tree), and one Python group ran 44 tests instead
  of 39 (also the shared tree); `test-winsock` and `test-sockets` pass.
- `python3 tools/repo_guard.py` → clean, 0 violations.
- `tests/claude_wave4/boot_runner_test.py` (the run_boot tests): 18 tests OK.
- `tests/w80_tcpip/winsock_contain_test.c`, compiled and run as
  `tests/w80_tcpip/run_tests.py` does (same sources, flags and env, but in my
  build directory): **fails before the fix, passes after**, gcc and clang,
  plain and sanitized (`build/bnet/w95-bncs/tests/run_contain.py`).
- Build-directory rule: everything I wrote under `build/` is in
  `build/bnet/w95-bncs/`. The suite itself creates and removes its own
  scratch in `build/claude-wave4/boot_runner_test/run-*` (pre-existing
  behaviour of `make test`; the directory is empty now).

## NEXT

1. Do not re-apply the own-name fix (G4 is in the working tree).
2. Decide G1/G2 together: lifting the module (root's probe) needs (a) a
   binding from `LoadLibraryA("<temp>\\CheckRevision.dll")` +
   `GetProcAddress("CheckRevision")` to the lifted module, (b) a trust
   answer that is real, not a by-pass, and (c) the temp directory (G3) so
   the game's own extraction runs as on Windows.
3. Exe-info rule: run the module's export under Unicorn (difftest harness)
   on a retail `Game.exe` whose mtime is the patcher's, read the string, then
   repeat with the host zone changed; that decides UTC vs local and whether
   the string depends on the per-connection value string.
4. Staging: add `C:\Temp` (or the profile temp) to the sandbox and copy the
   install with `-p` (G3, G8) — two one-line changes in `run_boot.py`
   `install_data` that I did not make.
5. Only after 1–4 and with a CD-key file installed, spend connections again:
   one run reaches `SID_AUTH_CHECK` and the server's answer; stop there.
