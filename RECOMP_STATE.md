# RECOMP_STATE — current root checkpoint

Updated 2026-12-08 (Wave 95 — Battle.net classic brought into scope by decision ADR-004; see "Wave 95" below. The Wave 94 text that follows is unchanged). Earlier: 2026-12-07 (Wave 94 — REPOINT_114D V1–V8 COMPLETE + native SDL3 playable 1.14d host + P6/P7/P8 closed; `w94-lift100`: 100 % op-level lift coverage, AppleClang build on the Mac, 1.14d running in the iOS 27.1 simulator). Prior investigations remain in Git history at `6e6dad47:RECOMP_STATE.md`, `5dd2c8e9:RECOMP_STATE.md`, and linked lane reports. Historical RUNNING headings are not live ownership locks.

## Wave 95 — Battle.net classic (2026-12-08, in progress)

Roster, facts and evidence: `docs/fleet/FLEET_WAVE95.md`. Decision:
`docs/ARCHITECTURE.md` §2a (ADR-004). User guide: `docs/platform/BATTLENET.md`.
Round directory `build/bnet/`.

- **Owner's objective:** Battle.net works as the retail client does — the
  game's own logic, unmodified — and the player can install their own CD
  keys the proper way ("the safe way to play battle.net legacy").
- **Ground truth:** CD keys are files in the game folder
  (`font\font.gid` or `data\global\sfx\cursor\wavindx.wav`;
  `data\global\chars\am\cof\amblxbow.cof`), read by the game's own decoder.
  The live version check is `CheckRevision.mpq` → `CheckRevision.dll`, a
  289,952-byte Authenticode-signed 32-bit module of Blizzard's (linked
  2020-02-25) with 90 imports, which the game extracts to `%TEMP%`, trust-
  checks, loads and calls.
- **Proven live (w95-bncs, 6 connections):** the client resolves
  `europe.battle.net` by time zone, connects, sends `SID_AUTH_INFO`, echoes
  `SID_PING`, receives the reply and the whole download with its own code;
  then stops at the version check ("Unable To Identify Version").
- **Root work landed:** `--battlenet` / `--net-log` opt-in (off by default;
  `platform/apple/apple_network_policy.c`), the missing-key warning, the
  retail time stamp on `Game.exe` (install tool and, with `--battlenet`, at
  launch; `apple_retail_time.c`, authored `sha256.c`), and the feasibility
  probe: the game's pipeline translates the module unchanged (330,668 of
  330,762 ops; every unit compiles under `-Wall -Wextra -Werror`).
- **In flight:** w95-cdkey (codec + installer, proof against the game's
  decoder), w95-modlift (complete the translation, prove it against the
  original x86). **Next lanes:** a real Authenticode trust check
  (WINTRUST/CRYPT32 + the module's crypto and version imports), loading the
  translated module behind `LoadLibraryA`/`GetProcAddress` (hash-gated), the
  temp folder and staged-time fixes, then the keys and one run to
  `SID_AUTH_CHECK` and the logon screen.
- **Not done:** no CD key installed or requested; no `SID_AUTH_CHECK`
  result; no logon screen; no Battle.net switch in the Apple app.

## Objective and baseline

- Preserve ADR-001 in `docs/ARCHITECTURE.md`: statically recompile original game
  logic to portable C11; replace platform services behind original ABIs.
- Product target: Diablo II Lord of Destruction **1.14d**, native macOS arm64 and
  iOS/iPadOS. Single-player first; TCP/IP milestone remains in scope.
  **Battle.net is in scope since 2026-12-08 (owner's decision ADR-004,
  `docs/ARCHITECTURE.md` §2a):** the server's version check is a signed
  module of Blizzard's, and it is translated with the game's pipeline and run
  natively — not emulated, not reimplemented. Unmodified Windows-client
  multiplayer remains excluded by architecture.
- **Integrated native boot evidence now includes 1.14d `Game.exe` (`631066c1…`)**
  on ARM64 Linux (m1box, GCC 16.1.1 / Clang 23.1.5 / Python 3.14.10): 371/371
  IAT bound, `V 1.14D` main menu, character creation (`FleetHero`), and live
  **Rogue Encampment** world entry with valid v96 `Save/FleetHero.d2s` (335 B,
  checksum `0x5152c521`). Linux evidence is not Apple SDK or device verification.
- Worktree `/srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284` (symlinked at
  `/home/anders/.t3/worktrees/d2-recomp/t3code-0a611284`), branch
  `t3/configure-recurring-scheduler-tick`.
- Active durable 1.14d source installation (all verified 2026-12-07; restored
  into `priv/game/1.14d/` via `tools/first_run/restore_game_data.py --cd`):
  - `priv/game/1.14d/Game.exe`: 3,618,792 B, SHA256
    `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf` (derived
    from pinned `LODPatch_114d.exe` `5ee5b6f0…` / `D2Patch_114d.exe` `eea16f31…`,
    durable backup `/data/d2-recomp-priv/recovered/1.14d-loose/`).
  - 10 retail CD data MPQs under `/data/d2-recomp-priv/cd/` (symlinked into
    `priv/game/1.14d/`): 7/10 byte-exact to 1.14b/1.14d pins (`d2data`, `d2char`,
    `d2speech`, `d2video`, `d2xmusic`, `d2xtalk`, `d2xvideo`); 3/10 retail CD
    variants (`d2exp`, `d2sfx`, `d2music`), honestly labeled `CD-VARIANT`.
  - `D2.LNG`: `/data/d2-recomp-priv/recovered/D2.LNG` (1,536 B, exact pin
    `443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433`).
  - `patch_d2.mpq`: `/data/d2-recomp-priv/recovered/patch_d2-1.14d/patch_d2.mpq`
    (21,868,019 B, SHA256
    `551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9`, **exact
    match to the proven G2 layer**; 1,232/1,232 `patch.lst` targets resolved
    against CD bases alone, 0 carryover, 0 decode failures, 1,190/1,190 verified
    through both Python `tools/mpq.py` and native C `runtime/src/mpq.c`). See
    `docs/fleet/PATCH_D2_FROM_CD.md`.
- Note on lost 1.14b Installer Tomes: the 1.14b tomes are no longer needed for
  the 1.14d boot/data path (CD bases + 1.14d patchers produce the exact proven
  1.14d `patch_d2.mpq` and full 1.14d install). 1.14b `Game.exe` (`0680e266…`)
  remains analyzed in Ghidra MCP (`/Game.exe-11e940`) for 1.14b↔1.14d comparison.
- Completion requires reproducible behavioral comparisons, integrated gameplay,
  native Apple target builds/execution, and the roadmap acceptance criteria.
  Title/world entry alone does not establish completion.

## Wave 94 verified milestone (2026-12-07 — REPOINT_114D V6/V7/V8 + native SDL3/Apple 1.14d host + P6–P8 closure)

Roster: `docs/fleet/FLEET_WAVE94.md`. Four coordinated lanes (`w94-ctl114d`,
`w94-playhost`, `w94-regressions`, `w94-corpus114d`) + root `pcodelift.py`
shift-flag bugfix; no active background jobs or subagents remain. Single round
dir `build/w94-100pct/`.

- **REPOINT_114D V6 + V7 live 1.14d gameplay & save-reload (`w94-ctl114d`):**
  Wired version-selected 1.14d `CTL_*` addresses into `platform/host/boot_probe.c`
  (`--game-version 1.14b|1.14d`, auto-detecting `1.14d` from `--entry 0x682985`)
  and `tools/fleet/gamectl.py`.
  - **V6 (7/7 PASS):** live-verified `GetPlayerUnit` (`0x463de0`), `GetUnitX/Y`
    (`0x45adf0`/`0x45ae20`), `ViewportY/X` (`0x7a5208`/`0x7a520c`),
    `ClientUnitHash` (`0x7a5e70` — 7 NPCs + 17 objects incl. Waypoint `119`),
    `ObjectClassDesc` (`0x96d470`/`0x96d474` — 573 entries, `[119]=="Waypoint"`),
    `ClickModeTable` (`0x7a27c0`), `HoverStateBlock` (`0x7a6a78`),
    `ServerGameRegistry` (`0x7a0690 -> Game -> server hero`), and closed-loop
    `walkto` moving `FleetHero` `(3993,5228) -> (4003,5220)`.
  - **V7 (PASS):** Inventory/Character panels, clean `ExitProcess(0)` Save-Exit
    (`quiesce=ok`, `unresolved=0`), 980-byte `FleetHero.d2s` (v96, checksum
    `0x905ac6d1`, **byte-exact `d2s.c` round-trip**), fresh 1.14d sandbox reload
    into Rogue Encampment, second `walkto` + clean Save-Exit + byte-exact
    `d2s.c` round-trip (same `map_id=0x1247d34b`). Report:
    `docs/fleet/REPOINT_114D_LIVE_AUDIT.md`.
- **REPOINT_114D V8 differential proof, 1.14d TCP/IP multiplayer & native C decoders (`w94-corpus114d`):**
  - **V8 Unicorn 2.1.4 differential proof:** 29/29 1.14d functions (116/116
    seeds: 10/10 AnimData consumer chain + 19/19 `gameexe114d` leaf slice)
    **VERIFIED-IDENTICAL** (0 mismatches).
  - **First native 1.14d ↔ 1.14d TCP/IP multiplayer session on ARM64 Linux:**
    two native processes (`FleetHero` hosting `0.0.0.0:4000`, `JoinSorc` joining
    `127.0.0.1` in isolated netns) standing together in Rogue Encampment +
    Party screen; 3/3 TCP streams byte-identical, 0 violations, 0 traps, clean
    teardown.
  - **Live 1.14d C asset/cinematics decoders:** `lng_test` (10,593), `tbl_test`
    (620), `pe_image_test` (1.14d 371 thunks), `mpq_test` (`d2data` 10,814/10,814,
    `patch_d2` 1,190/1,190, `d2video` 16/16), `dc6`/`dcc`/`dt1`/`ds1`/`animdata`/
    `cof`/`d2pal`/`pl2_shade` (127,487 checks), live FFmpeg Bink decode
    (`New_Bliz640x240.bik`, 90 frames + non-silent WAV, GCC/Clang + ASan/UBSan
    6,743 checks) — all PASS. Report: `docs/fleet/REPOINT_114D_CORPUS_AND_MP.md`.
- **Native playable 1.14d SDL3/Apple host & 1.14d bundle (`w94-playhost`):**
  Closed Apple Gap A1 (`platform/apple/apple_game_launch.{h,c}`,
  `D2R_APPLE_GAME_LAUNCH_REAL`, `win32_114d_adapters.c` + `kernel32_w_adapters.c`
  in `d2rgame_primary_host`, `D2R_GAME_VERSION` auto-detection in
  `TranslatedGame.cmake`, fixed `app_bootwiring_test.c`). Live-verified native
  ARM64 Linux SDL3 `d2r-playhost` against `priv/game/1.14d/` (GCC 16 & Clang 23,
  371/371 IAT bound, 800×600 frames 99.8% non-zero pixels, `--audio` DirectSound
  + SDL3 active, clean exit 0). Full Apple CMake ctest 18/18 PASS on both GCC 16
  and Clang 23 (`-Wall -Wextra -Werror`); `apple_library_build_test.py` 14/14
  PASS (`LIVE_DRIFT=[]`); fresh 1.14d bundle exported to
  `priv/transfer/game-bundle-20261207T073309Z.tar.gz` (74 shards, `5eff8c6a…`);
  `tools/first_run/smoke.sh --cd --game-dir priv/game/1.14d`: **50 pass, 0 fail,
  2 skip**. Report: `docs/fleet/status/w94-playhost.md`.
- **P6, P7, P8 regressions & real `pcodelift.py` shift-flag bugs CLOSED (`w94-regressions` + root):**
  - P7: `test-adapter-contracts` 70/70 PASS on GCC 16 & Clang 23.
  - P6: `test-public-headers` (5/5 C11+C++17), `test-excel-linkers(+san)`,
    `test-excel-preflight` (4/4) ported to `d2r_xc_*` — 100% PASS.
  - P8: Fixed 3 real x86 shift-flag bugs in `tools/recomp/pcodelift.py` (SHL
    `count==1` OF formula, memory-operand SHR store validation, `/4` vs `/5`
    ModRM opcode match) — `test_shift_flags.py` went from 760 runtime OF
    failures to **17,280/17,280 PASS (0 failures)** across GCC 16 & Clang 23
    (`-O2` + ASan/UBSan, all 21 recognition guards intact).
  - Registered `restore_game_data_test.py`, `test_game_control_addrs.py`, and
    `test-win32-114d(+san)` in `Makefile`; added pruned-evidence `skipTest`
    guards to `gameexe_verified_sweep_test.py`.
  - Combined-worktree root verification: GCC 16 & Clang 23 `runtime` 36/36 each,
    `poc`, `test`, `test-win32-114d(+san)`, `test-adapter-contracts`,
    `test-excel-linkers(+san)`, `test-excel-preflight`, `test-public-headers`,
    `glm_wave66`/`glm_wave75` registration tests (`LIVE_DRIFT=[]`), `repo_guard`
    clean (0 violations).

## Wave 94 addendum (2026-12-07 — `w94-lift100`: 100 % lift, Mac build, iOS simulator)

Lane report with the full evidence and limits:
[`docs/fleet/status/w94-lift100.md`](docs/fleet/status/w94-lift100.md).

- **Lift coverage 100 % (op level):** `ops=3800882 lifted=3800882 hooked=0
  trapped=0 functions_with_traps=0`, 14,638 functions, 77 TUs, 0 compile
  errors, 0 warnings. The last 28 ops (software interrupts, `IN`, one 16-bit
  `segment()` address) lower to `d2r_interrupt` / `d2r_privileged` /
  flat-segment arithmetic. This is a statement about lowering, not about
  per-function verification, and there is still no SEH delivery. `cross_body`
  keeps its 5 unowned targets. Archive `build/w94-100pct/lift100/game/libgame114d.a`
  (`86847a9a…`), bundle `priv/transfer/game-bundle-20261207T124908Z.tar.gz`
  (53,813,037 bytes, `6c7cf621…`).
- **Mac build (AppleClang, Xcode 27.1, macOS 27.0, M5 Pro):** the repository,
  the private game data and the bundle are on the Mac under
  `~/Developer/d2-recomp`. `platform/apple/scripts/ios_sim_build.sh` configures,
  builds, signs and installs `d2r-ios` for the arm64 simulator (first full
  build 82.9 s wall with 7 shard jobs). Needed for Xcode 27: `_DARWIN_C_SOURCE`
  for `O_NOFOLLOW`, SDL3 `release-3.4.20` (UIScene life cycle), a Ninja job
  pool for the shards.
- **iOS 27.1 simulator (iPhone Duo):** title -> main menu -> new Barbarian
  named on the on-screen keyboard -> Rogue Encampment -> walking; valid v96
  save written. After a relaunch the saved character is listed and loads into
  the world again.
- **Three app defects found by the simulator and fixed in `app_main.c`:**
  key events never reached the guest; the launch configuration held an
  autoreleased `fileSystemRepresentation` pointer, so the sandbox root was
  garbage on most relaunches (guest died with `c000000d` in its log writer);
  `SDL_AppQuit` destroyed the guest arena under still-sleeping guest threads
  after a host stop (intermittent abort after `DONE rc=0`). Covered by the
  ctests `apple-app-bootwiring` and `apple-app-launchpaths`.
- **The iOS app as an app (same day):** a touch layer laid out around the
  game image (two key pads, 22 keys, second finger = right button, Aim and
  Cast for item right-clicks, on-screen keyboard with a Done button), its own
  dark gothic look generated by `tools/apple_assets/make_icon.py` (icon,
  emblem, stone, forged keys; nothing taken from the game), a start panel,
  sound on by default, and a working "Exit Diablo II": the USER32 shim no
  longer runs guest WndProcs under its lock (it deadlocked two game threads),
  and the launcher unwinds Darwin's pthread cleanup records before its
  `longjmp` (crash in `_pthread_exit` after a clean exit). Apple graph 22/22
  ctest under GCC and Clang; described in `docs/platform/apple.md`, "The
  playable app".
- **Still open on Apple:** safe points (backgrounding, suspension deadlines)
  are unverified, a guest trap's return to the start panel is unexercised, the
  macOS app builds (with and without the game) but has never been launched, the
  Import picker was not driven, and nobody has listened to the sound. One
  physical iPhone runs the game with the touch overlay since 2026-12-07. On
  2026-12-08 the current controls were installed there, a script took them
  through the camp (`platform/apple/scripts/phone_camp_tour.script`), and they
  were played by hand for about eight minutes (fights, loot, the map, a new
  hero). Three faults from that play are fixed (keyboard left up, touches
  between the keys, the pick-up key vanishing); the build with the fixes was
  installed and opened by hand for 40 seconds, where the swipes meant to
  leave the app reached the game. That, and a pause menu that could open on
  the wrong line, are fixed in the sources (`apple_play.c`: `EDGE_PT`,
  `parked`). No game has been looked at with the
  phone folded. No physical controller has been connected (a scripted one
  played the game through SDL on Linux). Also on 2026-12-08 the project was
  read side by side with two others on the same `Game.exe`
  (`docs/RELATED_PROJECTS.md`), and what a controller could not reach was
  added: stairs and cave mouths on the main button (with a rule that keeps
  the hero from going straight back through a doorway), a second set of
  buttons under a held Back with an on-screen sheet, cast buttons that bind
  in the skill list, touch keys that step aside. A scripted controller
  walked the lab's hero into the Den of Evil and out
  (`platform/apple/scripts/lab_cave_tour.script`). The build with all of
  this was installed on the phone in the evening of 2026-12-08 and has not
  been opened there (`docs/platform/PLAYTEST.md` lists what to try). There
  is still one fixed layout with no remapping.

## Exact next actions (post-Wave 94)

1. **Finish native Apple execution (simulator proof exists, see the addendum above):**
   on the Mac launch the macOS app (`platform/apple/scripts/macos_build.sh
   app` built the shell there; `play --bundle <tarball>` links the game and has
   not been run, though the same configuration built by hand with Ninja),
   play the newest build by hand on the iPhone with the trace on and read
   where the thumbs land (`platform/apple/scripts/touch_report.py`), also
   folded and with a physical controller (`ios_device_build.sh` builds, signs
   and installs the playable app there; `phone_field_tour.script` and
   `phone_folded_tour.script` are rehearsed routes for it that have run only
   on Linux),
   listen to the audio, drive the Import picker, exercise a guest trap,
   and verify the guest-wide safe points so `D2R_APPLE_GAME_LAUNCH` can stop
   being experimental. The simulator recipe is
   `platform/apple/scripts/ios_sim_build.sh` with
   `priv/transfer/game-bundle-20261207T124908Z.tar.gz`.
2. **Extended 1.14d gameplay progression & branch hygiene:**
   Optionally run multi-act / Blood Moor combat / waypoint activation loops on
   1.14d `libgame114d.a`, retire the 4 orphaned `runtime/*/excel_{guest_callbacks,parsed_input,preflight,schema_input}.*`
   files, and merge `t3/configure-recurring-scheduler-tick` into `main` when
   approved.

## Wave 93 verified milestone (2026-12-07 — REPOINT_114D Steps 2–5a + CD intake + Clang 23 gates)

Roster: `docs/fleet/FLEET_WAVE93.md`. Five coordinated lanes (`w93-patch`,
`w93-lift114d`, `w93-addr114d`, `w93-shims114d`, `w93-gates`) + root fixes; no
active background jobs or subagents remain. Single round dir `build/w93-114d/`.

- **1.14d CD-base `patch_d2.mpq` & `--cd` restore (`w93-patch`):**
  `tools/fleet/g2_delta.py --cd-dir` + `tools/first_run/restore_game_data.py --cd`
  (39/39 tests OK, `--cd --verify-only` 20/20 OK). Report:
  `docs/fleet/PATCH_D2_FROM_CD.md`, `docs/fleet/status/w93-patch.md`.
- **1.14d Win32 contracts & shims (`w93-shims114d`):**
  `metadata/win32-import-contracts.json` expanded 343 → 380 (+37 verified x86
  stdcall contracts: 16 existing `kernel32_w` + 21 new shims in
  `runtime/src/win32_114d_adapters.c`). `import_contracts.py audit priv/game/1.14d/Game.exe`:
  **371/371 imports, 0 unverified, 0 unknown, cleanup known 371/371**.
  `tests/w93/win32_114d_adapters_test.c`: PASS all 21 shims on GCC 16, Clang 23,
  and Clang 23 ASan+UBSan+LSan. `docs/fleet/status/w93-shims114d.md`.
- **1.14d whole-program lift & first native Rogue Encampment boot (`w93-lift114d`):**
  - Fresh Ghidra 12.1.4 seeded export: 14,549 functions (14,413 non-thunk + 136
    thunks), 3,785,370 ops, 0 `PCODEFAIL`.
  - Verified `metadata/boot/boot_path_114d.toml` + `metadata/boot/required_imports_114d.txt`
    (`boot_trace.py check`: 31 stages, 1,170 functions, 228 imports, 0 errors,
    1 known warning `0x0069004a` covered by gaps).
  - Tracked 1.14d inline world jump-table seeds:
    `metadata/indirect/world-target-seeds-114d.jsonl` (`0x00555368`, `0x006bdfbe`).
  - Lifted archive `build/w93-114d/lift/game/libgame114d.a` (61,387,104 B,
    SHA256 `68c61c693cf0d8b311a5e4e50315da04d7f7f1a9acf60704e7f8bc883867c26c`):
    14,886 dispatch targets, 74 shards, 3,800,854/3,800,882 ops lifted (99.999%),
    Clang 23.1.5 `-O1` **0 errors, 0 warnings**.
  - `run_boot.py --game-version 1.14d --require-bound all`: **371/371 IAT bound,
    0 unbound, 0 `LEVEL-MISMATCH`**; `cookie114d` (`0x68c8a5`) returned cleanly
    (`eax=9c6bb9d2`, 5 imports); `entry114d` (`0x682985`) rendered LoD main menu
    **`V 1.14D`** (501 GDI presents, `build/w93-114d/lift/boot-114d-full/entry114d.frame.png`,
    0 unresolved, 0 traps); `entry114d` + `single-player-create.txt` executed
    39/39 input steps, 1,082 GDI presents, 81,125,292 imports, 0 unresolved, 0 traps,
    entering **Rogue Encampment** (`build/w93-114d/lift/boot-114d-world/entry114d.shots/05-world-or-blocker.png`)
    and writing checksum-valid `Save/FleetHero.d2s` (335 B, v96, checksum `0x5152c521`).
    Report: `docs/fleet/status/w93-lift114d.md`.
- **1.14d Game-Control & server-unit address table (`w93-addr114d`):**
  50/50 entries (34 `.text`, 15 `.data`, 1 `.rdata`) body-verified across
  `/Game.exe-11e940` (1.14b) and `/Game114d.exe-af0ea9` (1.14d) — 0
  `RULE-CANDIDATE` rows left. Caught piecewise `.data` shift (`+0x7f78` on
  `0x79xxxx` vs `+0x7fc0` on `0x87xxxx`/`0x96xxxx`) and two stale plan typos
  (`client_unit_hash_base` `0x7a5e70`, `object_class_desc_array` `0x96d470`).
  Versioned module `tools/fleet/game_control_addrs.py` + 13/13 tests OK +
  `docs/fleet/GAME_CONTROL_API_114D.md`.
- **Clang 23.1.5 fix & `w90-gates` P1–P5 regressions (`w93-gates` + root):**
  Fixed Clang 23 `-Wunused-but-set-global` in `runtime/src/user32shim.c`, landed
  all P1–P5 regression fixes + pin cascade (`glm_wave66`, `glm_wave75`,
  `astra_wave66`), updated `tests/glm_wave1/abi_contract_test.py` (343 → 380).
  Root combined-worktree verification: GCC 16 `make poc test runtime` exit 0
  (36/36 `PASS runtime/`), Clang 23 `make CC=clang runtime` exit 0 (36/36
  `PASS runtime/`, 0 warnings), 36/36 patched `check_all` rows PASS, `repo_guard`
  clean (0 violations). Report: `docs/fleet/status/w93-gates.md`.

## Exact next actions (post-Wave 93)

1. **REPOINT_114D V6 + V7 (live 1.14d game-control audit + save/reload):**
   Wire `tools/fleet/game_control_addrs.py` into `platform/host/boot_probe.c`
   (version-selected `CTL_*` for 1.14d) and `tools/fleet/gamectl.py`
   (`--game-version 1.14d`), boot `build/w93-114d/lift/game/libgame114d.a` into
   Rogue Encampment, live-verify `GetPlayerUnit`/`GetUnitX`/`GetUnitY`, unit
   hash (`0x7a5e70`), hover (`0x7a6a78`), click-mode (`0x7a27c0`), and object
   descriptors (`0x96d470`), then run a full 1.14d walk + save-and-exit + reload
   cycle and Blood Moor transition/combat parity check.
2. **REPOINT_114D V8 + Apple 1.14d bundle:**
   Run the 1.14d corpus smoke subset against `priv/game/1.14d/Game.exe`, verify
   `platform/apple/scripts/export_game_sources.sh` against the 1.14d shards +
   Apple CMake Linux-side link/ctest, and update `tools/first_run/smoke.sh` to
   recognize the proven CD-assembled 1.14d `patch_d2.mpq` (`55174040…`).
3. **Native macOS / iOS execution (requires user decision on Mac host):**
   Build and run the 1.14d Apple Silicon macOS app (gaps A3/A4) on
   the Mac once approved, then iOS/iPadOS deployment.
4. **Remaining open repo hygiene (non-blocking):**
   Decide P6 (orphaned `d2r_excel_*` tests), P7 (`test_adapter_contracts.py`
   synthetic unknown row), P8 (`test_shift_flags.py` vs widened detector), and
   keep `main` / branch merge hygiene up to date.

## Historical milestones and limits (1.14b baseline, retained for provenance)

- See `docs/fleet/INTEGRATION_STATE.md` v1.9 and status reports
  `impl-{d2lng,contracts,ingame,ingame2,reload,parity2,actexit,walkfix,savepos}.md`.
- Retained Linux boot evidence: world entry; 334/334 import preflight; walking,
  NPC dialogue, inventory/menu, save-and-exit, reload, and crossing from Rogue
  Encampment to Blood Moor. The crossing is a within-Act-I area transition,
  **not travel between acts**.
- Save/reload evidence is from runtime-generated saves. No retail-written
  reference save exists in the cited fixture set. Camp-spawn reload is
  consistent with the documented v96 format; independent retail comparison is
  still open. See `docs/fleet/SAVE_POSITION_ENCODING.md`.
- Current preserved archive `build/game/libgame114b.a` SHA256
  `c4b272536294c60767f48ce2f0037a169622c1a5c3ea991b450b776b64ccbea1`
  rechecked this invocation. It is the bounded historical re-seal with overlays;
  do not overwrite it with a plain rebuild or claim it represents all HEAD code.
- Original-code dependency: gameplay still executes lifted original Game.exe
  code from this archive, using PE/data inputs and adapters. Native platform
  replacements do not imply every original routine has an independent source
  reconstruction or parity proof. Original MPQ assets are a separate dependency.
- Apple device execution, full five-act gameplay, broad save compatibility,
  complete audio/cinematics and multiplayer release acceptance remain open.

## Current corpus evidence

`docs/fleet/CANONICAL_CORPUS_REPORT.md` table, checked against retained family
artifacts by `tests/glm_wave2/canonical_corpus_report_test.py`:

- 7,827 unique rows: 7,492 VERIFIED, 248 VERIFIED-DEADFLAG, 8 ORACLE-REPLEAK,
  **0 UNTRIAGED**, 75 RECORD-ARTIFACT, **0 DIVERGED**, 4 INCON, 0 UNSUPPORTED
  — **the UL-fold campaign is COMPLETE (refresh-71, 5e8c326a): every row
  verified, explained, or named-classified; UL 217 -> 0 across
  refreshes 42-71, every fold x2-verified, ZERO pass->X**
  (refresh-42: zero DIVERGED via the unary flag rule; refresh-43: 28
  widen6 UL rows re-cited under the verified-deadflag policy via the
  promoted wrapper — 27 VD + 0x6fb84940 RA confirmed; refresh-44: 19 of
  d2cmp-widen2's 20 UL rows re-cited the same way — 14 VD + 5 RA;
  refresh-45: all 11 d2common-w2 UL rows re-cited the same way — 9 VD +
  2 RA; refresh-46: all 5 d2client-widen2 UL rows re-cited the same
  way — 5 VD; refresh-47: all 3 fog-widen2 UL rows re-cited the same
  way — 3 VD; refresh-48: d2gfx-widen2's last UL row 0x6faa68ac re-cited
  the same way — verifies RECORD-ARTIFACT; refresh-49: the M1/M2
  memory-form cmp policy lands in run.py (2adbbe26) and d2cmp-widen2's
  0x6fe210fb — the budget-edge placement row — verifies RECORD-ARTIFACT
  x2; refresh-50: d2vidtst-widen2's last UL row upgrades §11 UL -> VD
  at the 60000 window x2; refresh-51: the three w1 families fold
  (d2cmp-w1 9 UL, d2gdi-w1 3 UL, d2net-w1 3 UL — 10 VD + 5 RA);
  refresh-52: d2direct3d-w1's 5 UL rows fold — 4 VD + 1 RA;
  refresh-53/53b: d2sound-widen2 (6 UL) + fog-w1 (11 UL) fold, all VD;
  refresh-56: d2launch-w1's 9 UL rows fold — 7 VD + 2 RA, the lane
  pin cascade closed (dc91224a PROBE_MOVES + 8-seed RUN1_SEEDS;
  c3b19f0b test_refresh56_fold);
  refresh-57: d2client-widen4's 8 UL rows fold, all VD;
  refresh-58: the doc/test pin reconciliation completes (fog-widen2
  VD 7, d2glide-widen2 RA pin); refresh-59: d2lang-widen1's 8 UL rows
  fold via the promoted wrapper (7 VD + 0x6fc45f80 RA, x2,
  w83-ulfold/d2lang-widen1-r1/r2); refresh-60: d2common-w1's 6 UL rows
  fold (5 VD + 0x6fd6a210 RA, x2, w83-ulfold/d2common-w1-r1/r2);
  refresh-61: d2direct3d-widen2's 6 UL rows fold (5 VD + 0x6f8ad2ad
  RA, x2, w83-ulfold/d2direct3d-widen2-r1/r2, fresh runs);
  refresh-62: storm-widen1's 5 UL rows fold (3 VD + 2 RA, x2,
  w83-ulfold/storm-widen1-r1/r2, fresh runs);
  refresh-63: d2client-widen5's 5 UL rows fold (4 VD + 0x6fb56920 RA,
  x2, w83-ulfold/d2client-widen5-r1/r2, fresh runs);
  refresh-64: d2ddraw-w1's 5 UL rows fold (3 VD + 2 RA, x2,
  w83-ulfold/d2ddraw-w1-r1/r2, fresh runs);
  refresh-65: d2game-widen3's 4 UL rows fold (all 4 VD, x2,
  w83-ulfold/d2game-widen3-r1/r2, fresh runs);
  refresh-66: gameexe114d-widen4's 3 UL rows fold (all 3 RA, x2,
  w83-ulfold/gameexe114d-widen4-r1/r2, fresh runs);
  refresh-67: d2sound-w1's 3 UL rows fold (all 3 VD, x2,
  w83-ulfold/d2sound-w1-r1/r2, fresh runs);
  refresh-68: d2gfx-w3's 3 UL rows fold (all 3 VD; 0x6faa1970 via the
  40001-window probe x2 — the documented placement class,
  w83-ulfold/d2gfx-w3-r1/r2 + probe40001-p1/p2);
  refresh-69: d2vidtst-w1's 3 UL rows fold (1 VD + 2 RA, x2,
  w83-ulfold/d2vidtst-w1-r1/r2, fresh runs);
  refresh-70: gameexe114d-widen2 (1 VD + 0x512930 RA) + d2game-widen4
  (2 VD) fold, x2, w83-ulfold/*-r1/r2, fresh runs;
  refresh-71: THE FINAL NINE FOLD — the last 12 UL rows across 9
  families re-cite (10 VD + 2 RA; storm-gated/gameexe-gated with their
  gated supplements);
  see docs/fleet/CANONICAL_CORPUS_REPORT.md Refresh-42..71, ULFOLD_W83.md,
  docs/fleet/MEMFORM_FIX.md, and
  tools/recomp/difftest/wrappers/verify_deadflag.py).
- Classified divergence: NONE — the corpus's historical DIVERGED class is
  empty; FLAG_POLICY_DIVERGENCE.md records the root-cause closure.
- These are bounded isolated-body comparisons under the harness policies.
  They are not whole-game coverage or an overall completion percentage.
- Current root checks (2026-10-11):
  `nice -n 10 python3 tests/glm_wave2/canonical_corpus_report_test.py`
  -> 38 tests OK;
  `nice -n 10 python3 tests/glm_wave2/branchind_closure_test.py`
  -> 11 tests OK.
- Root aggregate gate `nice -n 10 make -j1 poc test runtime` exited 0
  on 2026-10-11; log `/tmp/d2-resume-20261011-gates.log` (36
  `PASS runtime/` module lines plus extra targets). Session 68615 completed.
  This gate does not cover every optional target or prove full-game parity.
- `git diff --check` and `python3 tools/repo_guard.py tree` passed.
  Save-state tests independently rerun by root as described below.

## Latest increment: live ordinary-input channel

2026-10-11, starting revision72813e4f. Root with two coordinated agents.
Detailed interface, evidence hashes and limits: `docs/fleet/LIVE_INPUT_RESUME.md`.
No active boot/build jobs or agents remain.

- `platform/host/boot_probe.c` adds --input-fd for nonblocking pipe/FIFO input
 after the initial script drains. Existing ordinary command grammar,255byte
 line limit,256byte poll budget,4096 lifetime steps; invalid-line rollback.
 No simulation pause or guest-memory injection. Initial scripts stay supported.
- Root and agent verified REAL late FIFO click opens FleetHero selection after
 viewing menu frame.12/12 steps, unresolved0; watchdog4 at90.034s; saves unchanged.
 Session60123 finished; evidence `build/live-input-resume/run1/`.
- Private probe e287a865 rebuilt only host object atop frozen walkfix objects;
 image0680e266, seed11 bundle. Full build argv: `build/live-input-resume/build.json`.
 Not a full HEAD-source/target1.14d/Apple gameplay build.
- Tests `tests/astra_live_input/README.md`:GCC/Clang plain+ASan/UBSan11 cases
 each pass; root independently reran sanitized variants. Required aggregate
 `nice -n 10 make -j1 poc test runtime` exit0, session49358,
 log `/tmp/d2-live-input-gates.log`. Repo/whitespace checks clean.
- Previous Blood Moor movement verified in MOOR_EXPLORATION.md; identical
 fixed inputs produce endpoint variability. Live input enables fresh decisions
 but does not establish deterministic movement, full RNG equivalence or travel.

## Historical jobs (wave 90, 2026-10-28 — superseded by Wave 93 above)

**Environment loss first.** On 2026-10-25 a host cleanup deleted this worktree,
and it was re-created from git on 2026-10-28. `priv/` and `build/` are gone,
and so are both `Installer Tome.mpq` files (dangling symlinks). Every
`build/...` and `priv/...` evidence path below is historical until it is
regenerated. Game.exe 1.14b and 1.14d survive byte-exact in the Ghidra gzfs.

Roster: `docs/fleet/FLEET_WAVE90.md`. Workflow run `wf_5762af08-928` has five
lanes: w90-pe, w90-gates, w90-kit, then w90-lift and w90-apple. Each lane has
an independent verifier. Status files are `docs/fleet/status/w90-*.md`.

Blocking on the user:
- re-supply the two installer tomes;
- decide whether the Mac may be used as the Apple build host.

## Active jobs (wave 80, launched 2026-10-12 ~05:20 UTC by root)

Roster and ownership: `docs/fleet/FLEET_WAVE80.md`. T3 delegated tasks of thread
ffb754f8 (task ids `node:delegated-task:command%3Amcp%3Aff432fe5-e98d-45b9-828d-96ebc2382158%3Adelegate-task%3Awave80-*`):

- **w80-tcpip** (Opus 5.5 xhigh): DONE, committed 25db5bb9 2026-10-12. First
  native recomp↔recomp TCP/IP session (two processes, real Winsock, isolated
  netns loopback; join/party viewed, streams identical, teardown clean).
  Evidence build/w80-tcpip/session1/; write-up docs/fleet/TCPIP_SESSION.md.
  Root re-verified all listed verify commands (15/15 x4, 3/3 x2, wslog
  violations=0, aggregate gates EXIT=0).
- **w80-moor** (Opus 5.5 high): run2 in build/w80-moor/ ended in timeout
  (rc=4 at 3600 s, 2026-10-12 08:36 UTC+2) after 50 audited adaptive sends
  (legs r1..r50, SW road/shore), 2606 steps, 230 shots, unresolved=0. No
  kill/XP/waypoint claim analyzed yet; status file silent since 07:10. Root
  left a blocking note in docs/fleet/outbox/root.md; lane owns the analysis
  and any run3. Do not treat run2 as a completed scenario.
- **w80-apple** (GLM-5.3-Flash high): DONE, committed a872c9a8 2026-10-12.
  Mac/iPhone first-run kit (docs/platform/MAC_FIRST_RUN.md, A1..A9 gap table,
  export/macos_build/ios_install scripts) and Linux proof: Apple CMake graph
  builds game114b from the REAL 68-shard bundle + 7 world_* overrides and
  links d2r-game-link-check; ctest 7/7. Root independently reproduced build +
  ctest (hashes build/w80-apple/verify-root.sha256). Scripts remain
  UNVERIFIED-ON-MAC (no Apple SDK here) — gaps A1..A9 have owners.

Scheduler ticks while these run: do not launch duplicates. Check
`docs/fleet/status/w80-*.md`, verify and commit READY TO COMMIT items, relay
blockers, and report SKIPPED_BUSY/RUNNING.

## Active jobs (wave 81, launched 2026-10-12 ~07:50 UTC by GLM root)

2026-10-12 ~10:15: an environment instability interrupted all three round-1
w81 tasks (terminal status `interrupted`, zero files written). All three were
relaunched as round-2 tasks with write-early instructions (task id suffixes
`glm-w81-flagpolicy-r2`, `glm-w81-untriaged-r2`, `glm-w81-moorpost-r2`).
Round-1 ids are dead; do not task_status them.

Roster and ownership: `docs/fleet/FLEET_WAVE81.md`. GLM-5.3-Flash delegated
tasks of THIS thread (task id suffixes `glm-w81-flagpolicy-r1`,
`glm-w81-untriaged-r1`):

- **w81-flagpolicy** (GLM-5.3-Flash high): DONE, committed 4a64793e
  2026-10-12. Root-caused the only classified DIVERGED row
  (d2client-widen6 `0x6fb9d08d`): producer is register-form `dec ebx`
  @`0x6fb9d094` (1.14b D2Client; the old "memory-form" prose was
  imprecise); `run.py flag_image_check` lacks a dec/inc/neg branch and
  the record's PF/OF claims are UNSAT for their own images. Blast
  radius 1 row / 1 family; fix proposed to run.py owners in
  docs/fleet/FLAG_POLICY_DIVERGENCE.md (analysis only — nothing
  edited).
- **w81-untriaged** (GLM-5.3-Flash high): DONE, committed c1cb285b
  2026-10-12. Triaged ALL 28 d2client-widen6 UNTRIAGED rows first-hand
  (x2-stable reruns, frozen d2l6-run recipe): 27 VERIFIED-DEADFLAG,
  1 RECORD-ARTIFACT (`0x6fb84940`, proven FLAG_POLICY class), 0
  real-divergence suspects. Root reproduced run.sh verdicts. Proposal filed
  to fold counts into the canonical report (UL 217→189) — owner decision.
  Remaining UNTRIAGED clusters: d2cmp-widen2 (20), d2common-w2 (11).
- **w81-moorpost** (GLM-5.3-Flash high): DONE — committed 00c6e184, then
  corrected re-verification committed 4144df8e. Final findings: kills PROVEN
  (exp 162 in .d2s; panel XP 180, Life 42/66 @ r28), all 50 legs landed by
  06:05:29Z then ~31 min idle with no save-and-exit; r50 net movement ZERO
  (shore loop had stalled); paths.txt is a registry trace, not positions;
  34/34 automap shots "Blood Moor" — Cold Plains blocked at the NE wall
  (map-r22). Run3 plan §7 drives w82-run3.

## Active jobs (wave 82, launched 2026-10-12 ~10:35 UTC by GLM root)

Roster: `docs/fleet/FLEET_WAVE82.md`.

- **w82-run3** (root-driven): runs 3–7 all DONE and committed (f23c22d1,
  228d3c5e, c4913293, adddd77c, 1e3dfdd6). Kills+tails proven in 4 of 5
  runs (exp 69/69/66/18); run6 zero-kill. **Waypoint claim still
  NEGATIVE after 5 runs** (block all-zero in every save). Progress on
  the blocker: run7's j04 CROSSED the moor gate and fought inside the
  camp fence line (first transient interior entry), but blind clicks
  slide the hero back out — the interior hold needs automap-anchored
  clicks or a prefix extension ending inside the interior (both
  documented in RUN3_SESSION.md run7).
- **w82-memform** (root-owned; delegation cancelled pre-write): DONE —
  repro (build/w82-memform/repro.py: the memory operand dword at
  [ebp+0xc] has NO covering write in the record's 907-entry write log —
  the value predates the trace window), plan (docs/fleet/MEMFORM_FIX.md:
  the --cases args/mem overlay already provides the seeded page — no
  harness change), and the landed M1/M2 memory-form cmp policy
  (refresh-49, run.py 2adbbe26: d2cmp 0x6fe210fb verifies
  RECORD-ARTIFACT x2).
- **w83-ulfold** (delegation stalled 70 min; **root ran the folds
  directly**): refresh-51 DONE — d2cmp-w1 (9 UL: 6 VD + 3 RA),
  d2gdi-w1 (3 UL: 2 VD + 1 RA), d2net-w1 (3 UL: 2 VD + 1 RA), all x2
  via the promoted wrapper (w83-ulfold/*-r1/r2), ZERO pass->X.
  Campaign record + remaining-cluster recipe:
  docs/fleet/ULFOLD_W83.md. Corpus after refresh-51: 7,492 V + 139 VD
  + 133 UL + 51 RA, ZERO DIVERGED.
  **REPRO DONE** (build/w82-memform/repro.py + probe
  build/w82-run3/memform-probe/probe-0x6fe210fb.jsonl): the memory
  operand dword at [ebp+0xc] has NO covering write in the record's
  907-entry write log — its value is the caller's argument, seeded by
  the harness BEFORE the trace window. **The M1/M2 fix requires a
  harness capability first** (log the harness's stack-argument setup
  writes into the record's write log — preferred, zero new surfaces —
  or snapshot the seeded stack page), then the comparator's memory
  branch is straightforward (repro.py proves the address derivation +
  write-log scan). docs/fleet/MEMFORM_FIX.md records the mechanics,
  plan, and blast radius; committed this tick. The harness change
  belongs to the dt-harness lane.
- **verify_deadflag.py PROMOTED** (6120c2c5): tools/recomp/difftest/
  wrappers/verify_deadflag.py (ROOT depth fixed for the new location);
  first-hand equivalence proven — the widen6 28-row slice reproduces
  27 pass-deadflag + 1 record-artifact under the promoted copy (25.1 s,
  seeds 8, prefix 20001). Lanes should cite the tracked path; build/
  copies remain as historical evidence.

## Active jobs (wave 82, continued 2026-10-12 ~11:20 UTC)

- **w82-flagfix** (GLM-5.3-Flash high, implementation): delegation cancelled
  at 20 min (zero output; third stalled delegation); **root landed the fix
  directly** — unary branch committed db604c74, re-classification x2-proven,
  refresh-42 fold committed 38ae1aa1. DONE: the canonical corpus stands at
  ZERO DIVERGED (see Current corpus evidence). Remaining proposal only:
  memory-form flag coverage (gaps M1/M2) — a separate, larger lane.

Both lanes own only their docs/status/outbox/build files; they must not edit
source, tests, or wave-80-owned paths. Scheduler ticks: monitor
`docs/fleet/status/w81-*.md`, verify READY TO COMMIT items, do not relaunch
while a lane's status file is fresh (<~2 h).

## Exact next actions

1. DONE (ad9d69bc): the campaign-complete record in ULFOLD_W83.md +
  the aggregate gate green (36 PASS runtime/, exit 0).
2. DONE (22ee917e): the lane-test pin debt cleared — d2common_w3,
  d2direct3d x2, d2gfx_widen2 all green (frozen-generation splits per
  the b1669f1e hygiene pattern).
3. M1/M2 COMPLETE (refresh-75: the write-log operand source; see docs/fleet/MEMFORM_FIX.md) — the wiring + instrumentation LANDED (refresh-73/74,
   e777ed5a/6e194542/046ca255): the branch fires correctly on the real
   row (probe5: pc 0x6fb86e4b, the covered sub decodes, 56 pages, idx
   30) but the theorem never runs — the successor state is beyond both
   cut traces at the boundary index. LAST UNKNOWN: first_divergence's
   record convention (where the lifted PF=1 image lives; the oracle's
   et[31] holds the true post state) — read the walk + the rec()
   convention, then land the classification. The D2R_MEMDEBUG
   instrumentation is committed (env-gated).
4. WAYPOINT: run11 negative (039f6d4b) — the .d2s waypoint section
   byte-identical to seed11; the gate march also failed outside the
   fence. 7 negative runs by open-loop driving: the capability gap is
   DEFINITIVE, scripted/interactive driving retired for the waypoint.
   The waypoint needs anchored pathfinding — the bot lane decision
   (d2bs/kolbot on a 1.14d copy, docs/fleet/RESEARCH_BOT_FRAMEWORKS.md)
   is now the blocking question for this milestone.
5. Bot lane per the pending decision (1.14d copy for d2bs/kolbot).
5. BOT LANE (user-requested 2026-10-13): research note
  docs/fleet/RESEARCH_BOT_FRAMEWORKS.md — d2bs/kolbot-SoloPlay
  (1.14d-supported, offline-intended) as the self-play bug-hunting
  lane on a COPY of the live install patched to 1.14d; DECISION
  PENDING (root/user): patch a copy to 1.14d for the bot lane, or
  stay 1.14b and implement our own collision-map pathfinding.
6. RESEARCH (user-flagged 2026-10-13): jhaizhou-ops/d2r-mobile
  assessed — docs/fleet/RESEARCH_D2R_MOBILE.md. Same-ISA D2R Switch
  compatibility layer; NOT a code source for this project (different
  game/binaries; ISA luck vs our recompilation); adopt its strict-HLE
  registry validation and Metal record/replay template at the
  winshim/rendering milestones. Multiplayer stays our differentiator.
2. DONE: ALL lane-test pin debt cleared — the full wave2 sweep is
  GREEN at 231b9715 (15 inventoried suites fixed via the
  documented-moves pattern; MEMFORM_FIX.md has the closed inventory).
3. DONE: the aggregate gate green (36 PASS runtime/, exit 0) at the
  final harness (run.py fd8c3ed5 / compare.py cb097eed).
4. DONE: M1/M2 COMPLETE (refresh-75: the write-log operand source; see
  docs/fleet/MEMFORM_FIX.md).
4. Waypoint campaign: implement one of the three documented fixes for
  the camp-interior navigation (docs/fleet/RUN3_SESSION.md), then
  run10.

## Superseded next actions (wave-80 era, kept for history)

1. Check ownership/load. Create NEW private live-input run using private probe
 e287a865, documented seed11 bundle, moor baseline prefix, and a suitably bounded
 longer watchdog. Reuse runner under `build/live-input-resume/` without overwriting
 run1. Preserve frozen shared archive and original files.
2. After current-run Blood Moor capture, send a short ordinary movement command
 through control.fifo; wait for its shot, inspect, then decide the next command.
 Audit each send in sent.jsonl. Simulation continues during inspection. Check
 process liveness before writing; after timeout sends are undelivered.
3. In-world adaptive control is the immediate integration test. Cold Plains exit
 remains unlocated; no new waypoint/travel/save-reload claim until demonstrated.
4. Keep target1.14d/native Apple, broad parity and reproducible source builds
 separate from this retained1.14b Linux experiment. No edited unlock flags.

## 1.14d provenance CLOSED (2026-10-15, the G-campaign)

The patched-data provenance for the 1.14d target is now fully proven —
this was the flagged open uncertainty gating milestone 2:

- **G1 CLOSED** (876f59fa): clean re-extraction of patch_d2.mpq from the
  external LODPatch_114d.exe (5ee5b6f0…, hash-verified) with the fixed
  reader — deterministic reproduction of the wave-4 rebuild (410e37ac…);
  corrupt armor/weapons live-layer members healed; every excel member
  machine-validated. docs/fleet/PROVENANCE_114D_G1.md.
- **G2(a) CLOSED** (39843ede + 3cbfe4ea + 200ab5a0 + 1da6af97 +
  bac2b148 + f52e176f): the BNUpdate BSDIFF delta decoder finished and
  byte-exact against the patcher's own behavior; ALL 1,232 patch.lst
  targets now have proven 1.14d bytes (1,068 full payload + 164
  delta-terminal; 0 decode failures, 0 unresolved). Validated 112/112
  against retail ground-truth pairs. docs/fleet/PROVENANCE_114D_G2.md.
- **G3 CLOSED** (2a35287a + eb0521d3): independent retail references pin
  our Game.exe 1.14d 631066c1… exactly (byte-identical CDN distribution;
  live Blizzard patcher origins; installer MD5 cross-pinned by ModDB
  2016 + archive.org 2025). docs/fleet/PROVENANCE_114D_G3.md.

Consequence: milestone 2 (re-pointing integrated boot evidence from the
1.14b Game.exe at the 1.14d candidate) is now provenance-clean. The
remaining work is mechanical: docs/fleet/REPOINT_114D_PLAN.md (stage 1
landed: aca7e67c) — the pin inventory, the game-control address table
re-derivation for 1.14d, and the verification sequence.
