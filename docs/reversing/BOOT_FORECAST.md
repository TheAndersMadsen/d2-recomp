# Boot forecast: 1.14b native startup and the next interactive gate

Owner: **boot-forecast**, wave 10. Updated 2026-10-07 16:14 UTC.
Facts only: names, addresses, structure offsets and observed behavior. Raw
Ghidra output, translated code, images and extracted assets remain in ignored
`build/boot-forecast/`. Machine-readable companion:
[`steps.toml`](../../metadata/boot_forecast/steps.toml).

The brief's `registry_install` stop is superseded. My fresh empty-sandbox run
reaches **mpq_load (#15)** and calls **ExitProcess(0)**; it does not reproduce
the old Halt/invalid-parameter failure. With boot-lead's installed corpus,
my independent **native D2Gfx** run produces **239 presents at 800×600** in
15 seconds. I inspected its captured frame: the complete expansion main menu,
including Single Player, Other Multiplayer and **v 1.14b**, is visible.

**A successful input-triggered transition is still unproven by this agent.**
The current gate is input delivery and a screen change, then persistent saves.
The earlier startup failure forecasts below are retained as regression and
conditional-path requirements, not presented as 25 current blocking defects.

## Evidence and interpretation

* **E01:** `build/boot-forecast/probe-1/report.json`: 25,760 import calls,
  310/334 imports bound, no frame, ordinary guest exit. Command below.
* **E02:** `build/boot-forecast/probe-native-1/report.json`: stable frozen inputs,
  22,807,633 import calls, no unresolved dispatch, native table `0x7F800000`,
  239 frames/presents, timeout rc=4. `entry.frame.ppm` was converted losslessly
  to `entry.frame.png` for inspection. This is a frame claim, not gameplay,
  audio, multiplayer or interaction acceptance.
* **E03–E16:** exact MCP queries and private artifact paths in the TOML.
  Ghidra binary `/Game.exe-11e940` reports analysis and both indexes complete.
  Its live analysis nevertheless lacks several seeded callback definitions;
  canonical exports and `build/game/src/targets.c` contain them. A Ghidra
  listing requested at `0x4312B0` skipped to `0x431330`; that output must not
  be mislabeled as the Single Player callback body.
* The report's stage label **intro (#27)** is a first-import lower bound.
  It does not contradict the inspected main-menu frame. Timeout in the
  active idle loop is not a crash. Import counts also include busy polling.
* Current names were read from `metadata/names/game114b_names.toml`:
  `SFileOpenArchive` (`0x417200`, high confidence), `SFileOpenFileEx`
  (`0x414AA0`, medium), `D2GFX_Initialize` (`0x4F2870`, high), and
  `UIMENU_MainMenu` (`0x42ECE0`, medium). Address and direct binary evidence
  take precedence over names transferred from other versions.
* Prior-art files read: `reimplementations.md`, `render-wrappers.md` and
  the local fleet's AbyssEngine research. The 54-slot driver terminology is
  useful; an independently reimplemented menu is not evidence that these
  original-game callbacks or networking paths work.

## Ordered checklist

Checked items mean the end-to-end frame run passed the selected path, not
that every branch or API edge case was tested. Each corresponding `[[step]]`
in the TOML records anchors, imports, adapter source files, present support,
predicted failure, owner, acceptance condition and evidence references.

1. [x] **BF-00 — CRT, CPU/OS, FS/TEB and x87.** Entry `0x6854F2` reaches
   WinMain through constructors. Keep each guest thread's arena stack/TEB;
   `dispatch.c` initializes FS_OFFSET per worker. The current CPUID profile
   has FPU/TSC/CX8/CMOV, no SSE/SSE2; OS adapters report NT 5.1 build 2600.
   Changing the profile can select new CRT/diagnostic paths. Owners:
   **lifter, adapters, seh, x87**. E02/E11 and current runtime source.
2. [x] **BF-01 — WinMain/service/process setup.** `0x402040`, `0x401FB0`,
   `0x401B80`, `0x401E40`: ordinary non-service startup needs faithful
   service absence and dynamic-export failure. Fabricated success can
   select unsupported branches. Owner: **adapters**. E02/E03/E09.
3. [x] **BF-02 — Fog profile/log paths and timers.** `0x40AAF0` uses
   CSIDL_PERSONAL + `Diablo II\GameLogs\`; parent directories must exist.
   Fog initializes pools, critical sections, its log thread and QPC scaling
   (`0x40CC20`, frequency divided by 1000 and 1000000). Current QPC uses
   nanoseconds/frequency 1GHz. Wrong directory errors or fake threads can
   turn logging into a fatal path. Owners: **adapters, x87**. E05/E11.
4. [x] **BF-03 — command line and modstate.** Use explicit `Game.exe -w -ns`
   and default launcher state4. `UseCmdLine` defaults0 and is reset0.
   Writing a stored `CmdLine` with ` -skiptobnet` does **not** append that
   switch to the current explicit arguments. Reusing the stored line can
   enter online navigation. Owners: **boot-lead, adapters**. E03/E09.
5. [x] **BF-04 — InstallPath.** `0x402500` validates attributes, falls back
   to the executable directory and ensures a trailing separator. Missing
   HKLM `Diablo II Beta` is normal. A bare module filename can produce
   malformed derived paths. Owners: **boot-lead, adapters**. E01/E03.
6. [x] **BF-05 — INI and ignorelist.** `0x401060` reads executable-relative
   `D2.ini`; `0x401480` applies arguments afterward. Preserve all requested
   defaults, including AMAZON=1 and ACT=1. Executable-relative `ignorelist`
   is optional; Persistent Ignore defaults1. Owners: **adapters, lifter**.
   E05/E06/E14; all 57 option rows verified directly against the PE.
7. [x] **BF-06 — Storm/Fog async setup.** `0x405AE0` creates 256 Fog
   events; `0x415FF0` lazily creates Storm's worker/wake event. The native
   frame run records 346 event creations, two threads and 856 ReadFile
   calls. Workers must execute and signal completion; handle-only success
   is insufficient. Owners: **adapters, boot-lead**. E02/E05/E13.
8. [x] **BF-07 — initial MPQs.** `0x4F8160`: exact order and required
   handles below. Ordinary reads use CreateFile/ReadFile/seek/size, not an
   unconditional file-mapping prerequisite. Owners: **boot-lead, adapters**.
   Empty sandbox fails this gate; installed corpus passes. E01–E06/E13.
9. [x] **BF-08 — expansion classification.** `0x406370` caches whether
   `InstallPath\d2exp.mpq`, then bare `d2exp.mpq`, exists. If present, its
   archive handle is required and LoD assets/resolution are selected.
   Mismatched InstallPath/CWD/module directories can silently select
   classic. Owners: **boot-lead, adapters**. E03/E04.
10. [x] **BF-09 — secondary archives.** `0x4F8490` requires d2char/music
    and, on LoD, d2Xmusic/talk/video. **-ns does not waive these gates.**
    Case-insensitive resolution already exists in `winshim.c` and passes
    lowercase installed names. Owners: **boot-lead, adapters, audio-adapters**.
    E02/E03.
11. [x] **BF-10 — mode1 and D2Gfx init.** Selection priority is 3dfx→4,
    else window→1, else d3d→6, else DirectDraw→3. `0x4F2870` initializes
    slots12,0,1; slot1 receives settings/helpers. Native table installation
    is observed, not merely proposed. Owners: **boot-lead, win-ui, lifter**.
    E02/E04/E11; VIDEO_SEAM.md supplies the slot ABI.
12. [x] **BF-11 — window/surface lifecycle.** Register WndProc `0x4F70E0`,
    create window, show/update/focus, create surface. LoD res2 produces
    800×600. A working surface does not validate focus or input coordinates.
    Owner: **win-ui**. E11/E12.
13. [x] **BF-12 — graphics defaults/palette.** Gamma155, GDI Contrast100,
    Fixed Aspect Ratio1. Do not invent zero-valued registry entries in
    place of absent ones. Owners: **adapters, win-ui**. E04/E08.
14. [ ] **BF-13 — sound-on branch, conditional.** -ns skips `0x5126E0`.
    DSOUND #1/#2 are unbound in the measured snapshot. Enabling sound
    needs real COM/mixer support or a verified error fallback. Owner:
    **audio-adapters**. E08/E15; no audible-output claim.
15. [x] **BF-14 — launcher interface.** Modstate4 table entries
    `0x70749C/0x7074A0`, interface `0x7089E8`, run `0x430FC0`. Existing
    seeded targets cover callbacks missing from the live Ghidra function
    database. Owners: **lifter, boot-lead**. E09/E12.
16. [x] **BF-15 — locale/fonts/cursor.** `data\local\use` supplies the
    language byte; >12 falls back to0. Initial English font is **Font16**
    (index1), with DC6 and TBL metrics. Also MonsterIndicators and Pentspin.
    Owners: **boot-lead, lifter**. E07/E16.
17. [x] **BF-16 — item and act palettes.** Eight named item palettes are
    loaded before act1 pal.dat/pal.pl2. A visible-color palette alone omits
    required PL2 remap/blend tables. Owners: **boot-lead, lifter, win-ui**.
    E07/E16. See exact filenames below.
18. [x] **BF-17 — localized string tables.** Actual order is default.map,
    string.tbl, **patchstring.tbl**, then expansionstring.tbl on LoD.
    Missing patch/expansion string tables take fatal paths. Owners:
    **boot-lead, adapters, lifter**. E06.
19. [x] **BF-18 — frontend DC6 preloads.** `0x429EC0` loads much more
    than currently visible menu art, including character/TCP-IP/dialog
    screens. The TOML lists common and branch-specific paths. UI calls
    force the `.dc6` extension despite CompressedData's default1. Owners:
    **boot-lead, lifter**. E06/E07.
20. [x] **BF-19 — communication object.** `0x436D40` obtains the interface
    from `0x516950`, stores it at config+0x221 and `0x772C78`, then calls
    slot0. Only five diagnostic Winsock ordinals appear in this frame run.
    This proves neither network connection nor TCP/IP. Owners:
    **net-winsock, lifter**. E02/E09/E15.
21. [x] **BF-20 — title and main menu.** GDI/native slot13 returns0, so
    the movie branch is skipped. Title sky palette loads are now followed
    through `0x42AA00 → 0x4F8AF0 → 0x4F87C0`, beyond the older string-only
    inference. Title callback `0x4303B0` calls `0x42ECE0`. Owners:
    **boot-lead, win-ui**. E07/E10/E12/E13/E16. The exact stimulus causing
    the title-to-menu transition in the recorded run was not captured.
22. [x] **BF-21 — repeated completed frames.** `0x4F7C10` uses a 40ms
    frame budget and normally sleeps at most20ms; global `0x72C258`
    forces Sleep(0). Control callbacks at +0x20/+0x1C and driver slots6/7/8
    run. Owners: **win-ui, x87, lifter**. E02/E10/E11. Snapshot idle
    imports are not a gameplay performance benchmark.
23. [ ] **BF-22 — interactive action, current priority.** Prove normal
    queue → GetMessage/Translate/Dispatch → WndProc → game callback →
    changed screen. Single Player descriptor index0x10 at `0x709050`
    carries callback `0x4312B0`; Other Multiplayer index0x13 at `0x7090E0`
    carries `0x42C350`. Both targets are already generated. Owners:
    **win-ui, boot-lead, lifter**. E12. Do not count a direct callback call
    as input acceptance.
24. [ ] **BF-23 — next screen's save path.** HKCU-only NewSavePath,
    exact missing-value error2, legacy Save Path migration, directory
    creation/enumeration and persistence across restarts. Owners:
    **adapters, boot-lead**. E08/E10/E13. The preferred known-folder
    identifier and the whole migration branch still need focused review.
25. [ ] **BF-24 — guarded signature/resource path.** Mapping/resource
    imports in `0x412B70` remain unbound but are not needed for the
    measured ordinary menu. Implement faithfully if reached; do not
    fabricate verification success. Owner: **adapters**. E02/E10.

## Sandbox files and search order

Use an install directory such as `C:\Diablo II`, a fully qualified module
path `C:\Diablo II\Game.exe`, and a consistent InstallPath. Supply profile
parents for `C:\Users\Player\My Documents` and the app-data paths returned
by the current folder shim. A persistent save directory is separate from
the current runner's disposable per-run sandbox.

`D2.ini` and `ignorelist` are executable-relative. `0x51536E` first tries the
archive's **bare filename**, then **executable directory + filename**;
`0x515214` reconstructs that executable-directory path again, then tries
available CD-ROM roots. It does **not** directly substitute InstallPath for
the archive-open search. InstallPath is used by expansion detection and
other path helpers. CWD and module path therefore remain meaningful.

Initial open order, `0x4F8160`, with Storm priorities:

1. `d2data.mpq` — 1000, required.
2. `d2sfx.mpq` — 1000, required, including -ns.
3. `d2speech.mpq` — 1000, required, including -ns.
4. `d2delta.mpq` — 1000, optional at this gate.
5. `d2kfixup.mpq` — 1000, optional at this gate.
6. `patch_d2.mpq` — 5000, optional handle at this gate; later required
   members, particularly patchstring.tbl, must resolve from the archive set.
7. `d2exp.mpq` — 3000, required when expansion is detected.

Secondary order, `0x4F8490`: `d2char.mpq`, `d2music.mpq` (1000), then on
LoD `d2Xmusic.mpq`, `d2Xtalk.mpq`, `d2Xvideo.mpq` (3000). Applicable handles
are required. The alternate config callback can select the classic branch;
the ordinary LoD launcher uses the expansion branch. `d2video.mpq` priority100
belongs to the cinematic branch, skipped by mode1's slot13=0.

The successful fixture also contains `D2.LNG`. It is not named as one of
the archive gates above; this research has not proven its necessity before
the main menu. The fixture has 11 MPQs plus D2.LNG. Missing delta/kfixup did
not prevent the measured frame. Boot-lead records a 1.14b installer-derived
patch; this research has not independently proven all archive provenance.

## Registry and INI details

Fog helpers `0x410450/0x4105A0` with flags0 read **HKCU then HKLM** beneath
`Software\Blizzard Entertainment\<subkey>` and write **HKCU**. Missing reads
leave caller-provided defaults intact. Values generally accept REG_DWORD or
numeric REG_SZ; path/command values use strings.

* `Diablo II`: InstallPath; UseCmdLine=0; CmdLine; SvcCmdLine (service only);
  TraceUnfreedMemory=0; Fixed Aspect Ratio=1; Gamma=155; GDI Contrast=100;
  Persistent Ignore=1; diagnostic NoStackDump=0.
* **HKCU-only** `Diablo II\CompressedData`: initial1; its extension selector
  uses `.dc6` for UI requests that pass0, `.dcc` only when both conditions
  select compressed data. Do not globally force this registry value to fix
  a guessed frontend suffix.
* **`Internal`**, not `Diablo II`: Debug Memory=0 and Protect Memory=0.
  This corrects the earlier broad BOOT.md list.
* `Skip To Open=0` is read in the explicit -skiptobnet branch; it is not a
  normal offline-menu prerequisite. Aux Battle.net has a helper-written
  default on the cinematic path; do not seed it merely for offline boot.
* HKCU-only NewSavePath; optional old Save Path migration. Missing key/value
  errors are meaningful. A successful read with an empty or invalid path is
  not equivalent to ERROR_FILE_NOT_FOUND.
* Sound-on defaults: Sound Mixer=0, Master Volume=100, Music Volume=50,
  Positional Bias=50, NPC Speech=2, Options Music=1.

The TOML contains all **57** INI records from `0x706000`, stride0x5C:
section +0, key +0x1B, switch +0x36, type +0x51, config offset +0x54,
numeric default +0x58. Only CHARACTER/AMAZON and INTERFACE/ACT have numeric
default1; the rest are0 (strings use empty default). VIDEO/GAMMA=0 is
distinct from the later registry Gamma=155. The unaligned packed config
contains 0x3C9 bytes. The empty run observed 51 integer and six string INI
calls. No D2.ini is needed for the explicit -w -ns profile.

## First-screen assets

Exact case-preserving paths, including the full frontend preload inventory,
are under `[[asset_group]]` in the TOML (77 path entries across conditions).
These are names, not copied asset bytes. For English startup:

* Locale: `data\local\use`; font `DATA\LOCAL\Font\Latin\Font16.dc6` and
  `Font16.tbl`; `DATA\GLOBAL\UI\Font\MonsterIndicators.dc6`;
  `DATA\GLOBAL\UI\CURSOR\Pentspin.dc6` and later `ohand.dc6`.
* Item color tables: `Data\Global\Items\Palette\` + `grey`, `grey2`,
  `gold`, `brown`, `greybrown`, `invgrey`, `invgrey2`, `invgreybrown`, each
  with `.dat`. Then `DATA\GLOBAL\palette\act1\pal.dat` and `pal.pl2`.
  Title setup loads the corresponding `palette\sky\` pair.
* Language: `data\local\font\LATIN\default.map`, then
  `data\local\lng\ENG\string.tbl`, `patchstring.tbl`,
  `expansionstring.tbl`. The last is conditional on expansion; patchstring
  is loaded first, contrary to the order suggested by older prose.
* Visible LoD art includes gameselectscreenEXP, four D2logoBlack/Fire
  left/right cels, WideButtonBlank, WideButtonBlank02, NarrowButtonBlank
  and ShortButtonBlank. Preloading also reaches realm/character creation,
  TCP-IP, dialogs, credits and cinematics-selection art before first frame.

The font-name table includes 14 names; Font16 is the directly established
initial font. Additional first-menu font selection/order is not exhaustively
traced. No general claim that gameplay `.bin` tables are all loaded before
this menu: that work belongs to the later game-entry forecast.

## Verification and refresh protocol

Commands actually run:

```sh
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 120 \
  --out build/boot-forecast/probe-1
nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 15 \
  --install-data build/boot-lead/data114b --d2gfx native \
  --out build/boot-forecast/probe-native-1
nice -n 10 python3 metadata/boot_forecast/verify.py \
  --image priv/game/1.14b/PC/Game.exe --evidence
nice -n 10 python3 tools/repo_guard.py tree
```

Verifier output:

```text
PASS schema: 25 steps, 24 registry values, 13 archive entries, 57 INI rows
PASS owners, evidence links, adapter source paths and import catalogue identities
PASS 1.14b image hash, 57 INI rows, 8 pointer/default facts, 15 name facts
PASS private evidence exists; 310/334 imports bound in frozen native probe
PASS native probe: stable inputs, timeout in loop, 239 presents, 800x600; this check does not prove menu interaction
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`verify.py` without options validates tracked schema, owners, source paths and
import catalogue identities without private game data. With --image it checks
interpreted data-table facts against the exact owned PE hash; with --evidence
it checks private records and frozen bindings. It does not automatically prove
every prose inference, API implementation or pixel match. Reproduce static
queries using the E03–E16 MCP arguments; query outputs belong under build/.

Required full check: a private source snapshot at
`build/boot-forecast/checks-1/tree`, run with `nice -n 10 make -j2 poc test runtime`,
returned **exit2**. The only failing runtime module was winshim:
`winshim_test.c:2317/:2328`, reserve/commit and release of **600000 bytes at
0x00400000** in the overlapped-socket test. Full log:
`build/boot-forecast/checks-1/make.log`. Routed to adapters/build-steward;
no runtime code was changed by this agent and no full-suite green claim is made.

Before refreshing: read `docs/reversing/BOOT_PROGRESS.md` and
`docs/fleet/status/boot-lead.md`; run
`grep -n "TO boot-forecast" docs/fleet/outbox/*.md` about every30 minutes
and while waiting. Keep existing measured runs immutable; use a fresh
`build/boot-forecast/probe-*` output. Prioritize boot-lead requests and
observed blockers. Update facts and owner requests when a probe selects a
new path, rather than treating the old 536 static hazards as live failures.
