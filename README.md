<p align="center">
  <img src="docs/readme/hero.svg" width="804" alt="d2-recomp. Your own Diablo II 1.14d, recompiled to native code. No emulator at run time. Bring your own game files. Open source, MIT. Marked experimental.">
</p>

<div align="center">

**Diablo II: Lord of Destruction 1.14d, translated ahead of time into a native program.**<br>
Experimental. Built from source, with game files you supply. Not available in any app store.

[Preview](#preview) · [Features](#features) · [What's New](#whats-new) · [Status](#status) · [Information](#information) · [For developers](#for-developers) · [Legal](#legal)

</div>

<p align="center">
  <img src="docs/readme/facts.svg" width="804" alt="At a glance. Game: 1.14d, Lord of Destruction. Lifted: 100 percent, 3,800,882 operations. Imports: 371 of 371 bound. Functions: 14,638 in 77 translation units. Updated: Wave 94, 8 December 2026. License: MIT, code only.">
</p>

<p align="center"><sub>
  "Lifted" counts P-code operations that lower to C. It does not mean every function has been run
  or verified. See <a href="#status">Status</a>.
</sub></p>

## Preview

<p align="center">
  <img src="docs/readme/touch.svg" width="804" alt="Made for thumbs. A drawing of the touch layout on a device in landscape: the game picture from edge to edge, a movement stick on the life globe at the lower left, the main button on the mana globe at the lower right, four skill keys on an arc around it with a pick-up key above them, four belt keys and four system keys along the right edge. It is an illustration, not a screenshot.">
</p>

d2-recomp takes the `Game.exe` you own and translates its x86 code into portable C11 before
anything is built. A normal compiler turns that C into a static library, and the app links it like
any other code. What runs on the device is native. There is no x86 emulator, no Wine and no JIT at
run time.

The Windows services the game expects come from a small runtime in this repository, and video,
input and sound go through SDL3. The game's data is read from your own MPQ archives. None of it is
stored in this repository or shipped inside the app.

This is a research project in progress, not a finished port. [Status](#status) says what has been
run, where, and what has not.

## Features

<p align="center">
  <img src="docs/readme/flow.svg" width="804" alt="How it works. Your game files, Game.exe 1.14d and the MPQ archives, are never committed and never bundled. At build time the recompiler turns Game.exe from P-code into C11 and a static library. At run time the runtime, with its PE loader, Win32 adapters and MPQ reader, reads the archives. Both meet in one native app that uses SDL3 for video, input and sound, with a touch layer on iOS. The original x86 code is never executed.">
</p>

**Recompiled ahead of time.** Ghidra recovers the functions of `Game.exe` as P-code. The lifter
writes a C function for each of the 14,638 it finds, and all 3,800,882 operations now lower to C
with no hooks and no traps left. At run time a PE loader maps the image for its data, 371 of 371
imports bind to native adapters, and the game's own code runs as compiled C. More under
[How it works](#how-it-works).

**Made for thumbs.** On a phone in landscape the picture keeps the whole screen and the controls
lie on it. A stick under the left thumb walks. The main button fights the nearest enemy, or talks
to and opens what stands next to the hero. Four skill keys sit on an arc around it, a pick-up key
appears while loot lies near, and the belt runs up the right edge. The stick's ring and the main
button rest on the game's own globes and are drawn hollow, so the globes stay readable.

The game was made for a cursor, so the keys do not rely on one. Each press tells the game which
monster, person or piece of loot is meant. The pick-up key takes an item that lies behind a figure,
where a click would land on the figure instead. Stairs and cave mouths are at hand the same way:
near one, the main button says Enter and the game writes where it leads.

The control layer has been driven against the real game on Linux at a phone's window size: walking,
attack, a cast key, picking up loot, the belt and the panels. On one iPhone a script took it on a
short tour of the camp, and it has since been played there by hand: fights in the Blood Moor with
the main button and the skill keys, loot with the pick-up key, the map, the game menu. That play
showed three faults (a keyboard that stayed up, touches between the keys that sent the hero
walking, a pick-up key that vanished under the thumb). They are fixed, and the build with the fixes
was opened on the phone once, for 40 seconds. Leaving it showed a fourth: the swipes meant for iOS
reached the game, where one drank a potion and one talked to a townsperson. The build with that
fixed is on the phone since the evening of 8 December and has not been played yet. The layout modes
and the full key tables are in
[docs/platform/apple.md](docs/platform/apple.md#controls).

<p align="center">
  <img src="docs/readme/controller.svg" width="400" alt="Mapped for a gamepad. A drawing of a plain gamepad: the left stick walks, the D-pad is the belt, the right stick moves the cursor, the lower face button is the main button, other buttons are skills. Tagged: played by a scripted pad. No real pad has been connected yet.">
  <img src="docs/readme/files.svg" width="400" alt="Bring your own game. Game.exe 1.14d, nine MPQ archives and D2.LNG go into GameData, the app's own folder. Use the files you own. The repository and the app contain no game data.">
  <img src="docs/readme/verified.svg" width="400" alt="Checked against the original. Two rows of 29 cells compare the x86 reference in Unicorn 2.1.4 with the recompiled C running natively on ARM64 Linux: 29 of 29 functions, 116 of 116 seeds, 0 mismatches. This is the latest sample on 1.14d.">
  <img src="docs/readme/multiplayer.svg" width="400" alt="Two players, one game. A host screen and a join screen show the same two heroes, joined by three connections: 3 of 3 connections matched byte for byte. Two native 1.14d processes shared one game on Linux. Not wired into the Apple app yet.">
</p>

**Mapped for a gamepad.** In the world the left stick walks and the right stick moves the cursor.
The lower face button is the main button, further buttons are skills, and the D-pad is the belt.
Held, the Back button turns the others into a second set (character sheet, skill tree, quest log,
inventory, the other weapons, run, the skill list) and shows them on screen laid out as the
controller is. The touch keys step aside while a controller plays, and a small prompt says what
the main button would do with what is at hand. A scripted controller has played the real game this
way through SDL on Linux: the menus, the map, the panels, a fight in the Blood Moor and its loot,
and into a cave and out of it. No physical controller has been connected yet, and there is one
fixed layout: nothing can be remapped.

**Bring your own game.** The app needs `Game.exe`, `D2.LNG` and nine MPQ archives from a 1.14d
installation. The two movie archives are optional. It checks the files on every launch and starts
the game once they are complete. The in-app import picker has not been driven yet, so the build
scripts copy the files into the app's folder directly.
[Required files](docs/platform/MAC_FIRST_RUN.md#6-provision-game-data-into-the-app).

**Checked against the original.** Lifted functions run beside the original x86 in the Unicorn
emulator, from the same random states, and the results are compared. The latest run on 1.14d: 29 of
29 functions, 116 of 116 seeds, 0 mismatches. That is a sample, not coverage of the game. The
larger corpus across all compared modules stands at 7,827 rows: 7,492 verified, 248 verified under
the dead-flag policy, 87 otherwise classified and none diverged
([report](docs/fleet/CANONICAL_CORPUS_REPORT.md)). These are bounded comparisons of single function
bodies. Unicorn is a development tool and not part of the app.

**Two players, one game.** Two native 1.14d processes on Linux, one hosting and one joining, stood
in the same camp and listed each other on the party screen. All three TCP connections matched byte
for byte. This is not wired into the Apple app.
[Session report](docs/fleet/REPOINT_114D_CORPUS_AND_MP.md).

## What's New

**Wave 94 · December 2026**

- **Every operation lifts.** Coverage went from 3,800,854 to all 3,800,882 P-code operations:
  14,638 functions in 77 translation units, compiled with no errors and no warnings.
- **First Apple build.** The app builds with Xcode 27.1. In the iOS 27.1 simulator it went from the
  title screen to the Rogue Encampment with a newly created character, and loaded that character
  again after a relaunch.
- **First phone.** A signed build was installed on a physical iPhone and seen running the game.
- **A control layer for touch.** A stick, a main button that picks its own target, skill keys, a
  pick-up key and belt keys replace the first key pads. The landscape layout leaves the picture
  whole.
- **A controller plays it.** A scripted gamepad went from the title screen to a fight in the Blood
  Moor and picked up its loot, through the same SDL path a real one would use.
- **A controller alone is enough.** Two other projects on the same `Game.exe` were read side by
  side with this one ([comparison](docs/RELATED_PROJECTS.md)). What a player holding only a
  controller could not reach is now on the buttons, and the way into a cave is on the main button
  for thumbs as well. In the Linux lab a scripted pad walked to the Den of Evil, went in and came
  out.
- **Its own look.** The app's icon, emblem, key plates and stone backdrop are original artwork
  generated by one script. Nothing comes from the game's files.
- **A clean way out.** "Exit Diablo II" now ends the app with status 0. Two defects behind it were
  fixed, along with a crash on relaunch and a keyboard that did not reach the game.
- **1.14d verified on Linux.** Live play with save and reload, the differential sample of 29
  functions, and the first 1.14d session over TCP/IP.

Sources: [the lane report](docs/fleet/status/w94-lift100.md) and
[RECOMP_STATE.md](RECOMP_STATE.md).

## Status

What has been run, where, and what has not.

<p align="center">
  <img src="docs/readme/timeline.svg" width="804" alt="Milestones. 6 October 2026, first lift: x86 to C to native, fib(10) = 55. By 8 October 2026, in the world: walk, talk, fight, save and reload, on 1.14b. 12 October 2026, over TCP/IP: two native processes in one game, on 1.14b. 15 October 2026, 1.14d pinned: Game.exe matched to retail copies. 7 December 2026, 1.14d runs on Linux, in the iOS simulator and on one iPhone. Next, still open: Mac launch, a real gamepad, sound, safe points.">
</p>

The October milestones in the world and over TCP/IP were reached with 1.14b, the build the project
started on. 1.14d is the target, and everything dated December refers to it.

<p align="center">
  <img src="docs/readme/platforms.svg" width="804" alt="Where it runs today. Linux ARM64: runs, the reference host, built with GCC and Clang. iOS simulator: runs, new hero, save, relaunch and load. iPhone: runs, played with the touch overlay on one phone. Mac: builds, never launched. iPad: not run, the same universal app, no run recorded.">
</p>

### What runs

- **Linux ARM64**, built with GCC 16.1.1 and Clang 23.1.5. All 371 imports bind, the game shows its
  `v 1.14d` main menu, creates a character and enters the Rogue Encampment. Walking, the inventory
  and character panels, Save and Exit with a clean `ExitProcess(0)`, and a reload were verified.
  The 980-byte save round-trips byte for byte through [`runtime/src/d2s.c`](runtime/src/d2s.c).
  ([audit](docs/fleet/REPOINT_114D_LIVE_AUDIT.md))
- **iOS 27.1 simulator.** Title screen, main menu, a new character named on the on-screen keyboard,
  the Rogue Encampment, walking. The game wrote a valid save and loaded it after a relaunch.
- **A physical iPhone.** Built, signed and installed. The game was played on it by hand with the
  first touch overlay. On 8 December 2026 a
  [script](platform/apple/scripts/phone_camp_tour.script) ran the current controls there, opened
  out and in landscape: load a hero, the main button on a townsperson, the stick, the More list,
  the inventory and the character sheet, Save and Exit from the game menu. Its log and the app's
  own pictures of each layout were read back from the phone. The same build was then played by
  hand for about eight minutes, and its log read: 175 taps on the main button and 109 on skill
  keys in fights, the pick-up key taking loot, a new hero named on the keyboard, the game's video
  options, Save and Exit.
- **The touch layer**, against the real game on Linux at a phone's window size: walking out of the
  camp into the Blood Moor, attack, a cast key, picking up loot, the belt, the panels.
- **A scripted controller**, through SDL against the real game on Linux: menus, map, inventory, a
  fight and its loot; with Back held, the character sheet, the skill tree, the quest log and the
  skill list; across the Blood Moor into the Den of Evil and out again
  ([route](platform/apple/scripts/lab_cave_tour.script)), and in once more by the touch layer's
  main button.
- **TCP/IP** between two native 1.14d processes on Linux.

### Not verified, or not there yet

- The newest controls under a finger. The build before this one was opened by hand for 40
  seconds. What was written since then is installed on the phone and has not been opened there;
  it has run only in the checks and in the Linux lab: a swipe from the screen's edge is left to
  iOS, the cursor moves out of the pause menu's way, the main button takes stairs and cave
  mouths, and a controller has its second set of buttons. No item has been read, lifted or
  dragged in a panel on a phone with any build, and there are no measurements yet of where a
  thumb lands on a key. [What to try by hand](docs/platform/PLAYTEST.md).
- The phone folded. Its folded window was read once, in portrait at the start screen. No game has
  been seen in it.
- The macOS app beyond building it. It has never been launched.
- The Makefile build and its tests on macOS. On GitHub's macOS runners they do not compile yet.
- iPad. The app is universal, but the repository records no run on one.
- A physical game controller. Only a scripted one has played, and the sheet and prompt it brings
  up have been seen only as the Linux lab draws them. Nothing can be remapped.
- The in-app import picker, and choosing or binding a skill in the skill fly-out in play. On the
  phone the list has come up once and was closed again.
- Sound as heard by a person. It is on by default and the audio threads run.
- Backgrounding, interruptions and suspension. Guest-wide safe points are unverified, which is why
  the build marks the app as experimental.
- A guest trap's return to the start panel.
- Structured exception handling. It is not implemented: a fault inside one of the game's own
  `__try` blocks would not reach its handler.
- Multiplayer in the Apple app. It is not wired in.
- Battle.net. In scope since 2026-12-08, by the owner's decision
  ([ADR-004](docs/ARCHITECTURE.md)). The host has an off-by-default
  `--battlenet` opt-in, and the game reaches Blizzard's gateway and exchanges
  its first logon packets with its own, unmodified code. The logon does not
  work yet: the server's version check is a signed program of Blizzard's that
  must be translated first. [Guide](docs/platform/BATTLENET.md),
  [state](docs/fleet/FLEET_WAVE95.md).
- All five acts, broad save compatibility, complete audio and cinematics, and multiplayer to
  release standard.

### Out of scope

- Multiplayer with unmodified Windows clients.

The live checkpoint is [RECOMP_STATE.md](RECOMP_STATE.md). The exact list for the Apple app is in
[docs/platform/apple.md](docs/platform/apple.md#not-verified).

## Information

| Item | Detail |
|---|---|
| Game supported | Diablo II: Lord of Destruction 1.14d |
| Game files | Not included. You supply `Game.exe`, `D2.LNG` and nine MPQ archives |
| Platforms | Linux ARM64 (reference host) · iOS simulator and iPhone (experimental) · macOS (builds, not launched) · iPadOS (not run) |
| Minimum OS | iOS 16 · macOS 13 (deployment targets) |
| Multiplayer | TCP/IP between native processes on Linux. Not in the Apple app. Battle.net: in progress, not logging on yet (off by default) |
| Controllers | Mapped. Played by a scripted controller on Linux, no physical one yet |
| Distribution | Source only. Not on the App Store |
| License | MIT for the code in this repository ([LICENSE](LICENSE)) |
| Updated | 8 December 2026, Wave 94 |

---

## For developers

### How it works

1. **Recover.** Ghidra 12 analyses your `Game.exe` and exports raw P-code for every recovered
   function ([tools/ghidra](tools/ghidra), [PIPELINE.md](docs/reversing/PIPELINE.md)). From 1.14
   on the game is one executable rather than a set of DLLs, so there is one image to translate.
2. **Lift.** [`pcodelift.py`](tools/recomp/pcodelift.py) lowers each function to a C11 function.
   [`build_game.py`](tools/recomp/build_game.py) shards them into translation units, writes the
   address-to-function dispatch table and the import thunks, compiles everything and archives a
   static library ([LIFTER.md](docs/reversing/LIFTER.md),
   [BUILD_GAME.md](docs/reversing/BUILD_GAME.md)).
3. **Run.** The [runtime](runtime) gives the translated code a flat 4 GiB address space in which it
   sees the original linear addresses, an emulated stack under a native call graph, a PE loader,
   and adapters for the Win32 surface the game imports: files, threads, registry, windows, GDI,
   sound and Winsock. The MPQ reader, the format decoders and the save-file code are native C too
   ([ARCHITECTURE.md](docs/ARCHITECTURE.md), [LOADER.md](docs/reversing/LOADER.md),
   [SHIMS.md](docs/reversing/SHIMS.md)).
4. **Present.** [platform/host](platform/host) is the SDL3 host and boot driver on Linux.
   [platform/apple](platform/apple) is the macOS and iOS app with its touch layer.
5. **Check.** [tools/recomp/difftest](tools/recomp/difftest) runs a function's original x86 in
   Unicorn beside the lifted C from identical random states and compares registers, flags, memory
   and calls out ([DIFFTEST.md](docs/reversing/DIFFTEST.md)).

Lifted code is derived from the game binary. It stays under `build/` or `priv/`, which git ignores,
and is never committed.

### Repository layout

| Path | Contents |
|---|---|
| [`tools/recomp/`](tools/recomp) | PE parser, the P-code lifter, the whole-game build, boot runner, differential tests |
| [`tools/ghidra/`](tools/ghidra) | Headless Ghidra export scripts for metadata and P-code |
| [`tools/`](tools) | MPQ tooling, asset and import censuses, the first-run kit, repository and documentation guards |
| [`runtime/`](runtime) | Portable C11 runtime: address space, CPU and x87 helpers, PE loader, Win32 adapters, MPQ and format decoders, saves |
| [`platform/host/`](platform/host) | SDL3 desktop host, boot driver and game-control interface |
| [`platform/apple/`](platform/apple) | macOS and iOS app: CMake graph, touch and controller layer, artwork, build scripts |
| [`metadata/`](metadata) | Manifests that steer the lifter: names, ABIs, import contracts, boot plans |
| [`tests/`](tests) | Regression and acceptance tests, grouped by the wave that added them |
| [`third_party/softfloat/`](third_party/softfloat) | The only vendored source: Berkeley SoftFloat 3e, for 80-bit floating point |
| [`docs/`](docs) | Architecture, build, platform, reversing and fleet documentation |
| `build/`, `priv/`, `reference/` | Ignored by git: build output, your game files and anything derived from them, third-party clones for study |

### Requirements

- `python3`, GNU `make` and a C11 compiler (GCC or Clang), with pthreads, zlib and bzip2.
- SDL3 with `pkg-config` for the host. FFmpeg development packages for the cinematic tests.
- CMake 3.24 or newer for the Apple graph, which also configures on Linux for its portable checks.
- For an Apple build: a Mac with Xcode, CMake and Ninja. SDL3 is fetched and built by CMake.
- To lift the game yourself: your own Diablo II: Lord of Destruction 1.14d and Ghidra 12.
- For differential tests: Unicorn in `build/venv`, set up as described in
  [tools/recomp/difftest/README.md](tools/recomp/difftest/README.md). Ghidra and Unicorn are
  development tools and are not part of the app.

Details and version notes: [docs/BUILD.md](docs/BUILD.md).

### Build and test

Checks on synthetic inputs:

```sh
make poc        # hand-assembled x86 → lifted C → native binary, prints fib(10) = 55
make test       # Python self-tests: PE parser, import contracts, MPQ and boot tools
make runtime    # builds and runs every runtime/src/*_test.c
make host       # SDL3 host and its input tests (needs pkg-config sdl3)
```

The whole suite, with GCC and Clang, sanitizers, the Apple portable checks and the repository
guard, each run in its own snapshot:

```sh
tools/check_all.sh
```

Build output goes under `build/`. Give each round of work its own directory there
(`BUILD_DIR=build/<round-name>` for `make`) and read [AGENTS.md](AGENTS.md) before building on a
shared machine. A few older tests also expect generated fixtures; [docs/BUILD.md](docs/BUILD.md)
lists them.

On GitHub, every push runs the Linux lanes of [the workflow](.github/workflows/ci.yml) and the
repository guard. Its macOS lanes are started by hand, because the Makefile build is not ported to
macOS: it does not compile there yet. The Apple app is built with CMake and is not part of that
workflow.

The Apple app, from a Linux lift to a simulator or a phone:

```sh
# Linux: pack the translated game for the Mac (private, never committed)
platform/apple/scripts/export_game_sources.sh --version 1.14d \
    --src <lift output>/src --image <your Game.exe>

# Mac: check the toolchain, your game folder and the bundle
tools/first_run/smoke.sh --game-dir <folder with Game.exe, D2.LNG and the MPQs>

# iOS simulator
platform/apple/scripts/ios_sim_build.sh --round <round-name> \
    --bundle priv/transfer/game-bundle-<UTC>.tar.gz \
    --udid <simulator UDID> --game-dir <game folder> --launch

# iPhone, signed with a development profile the Mac already has
platform/apple/scripts/ios_device_build.sh --round <round-name> \
    --bundle priv/transfer/game-bundle-<UTC>.tar.gz \
    --udid <device UDID> --game-dir <game folder> --launch

# macOS: builds the app bundle, which has not been launched yet
platform/apple/scripts/macos_build.sh app
```

The numbered procedure, the expected output of each step and the pitfalls are in
[docs/platform/MAC_FIRST_RUN.md](docs/platform/MAC_FIRST_RUN.md). To drive the touch layer on Linux
without a phone, see
[docs/platform/apple.md](docs/platform/apple.md#looking-at-it-without-a-phone).

### Documentation

| Document | What it covers |
|---|---|
| [RECOMP_STATE.md](RECOMP_STATE.md) | The live checkpoint: target, verified state, open work |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Strategy, module disposition, memory and execution model |
| [docs/BUILD.md](docs/BUILD.md) | Building and testing, dependencies, the fleet verification runner |
| [docs/platform/apple.md](docs/platform/apple.md) | The Apple app: layout, controls, look, limits |
| [docs/platform/MAC_FIRST_RUN.md](docs/platform/MAC_FIRST_RUN.md) | Step by step from a Linux lift to a Mac, a simulator and a phone |
| [docs/platform/HOST.md](docs/platform/HOST.md) | The SDL3 desktop host |
| [docs/reversing/](docs/reversing) | Lifter, loader, adapters, formats, saves, differential testing, multiplayer |
| [docs/fleet/](docs/fleet) | Lane reports and evidence; [VERIFIED_MILESTONES.md](docs/fleet/VERIFIED_MILESTONES.md) records the 1.14b era |
| [docs/research/](docs/research) | Prior art: OpenD2, opendiablo2, recompilation toolchains, binary anatomy, Apple targets |
| [docs/ROADMAP.md](docs/ROADMAP.md) | The original milestone plan, M0 to M8 |
| [docs/FLEET.md](docs/FLEET.md) | The rules the work is coordinated under |
| [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md) | Third-party code, build dependencies and design references |
| [docs/RELATED_PROJECTS.md](docs/RELATED_PROJECTS.md) | Two other projects on the same `Game.exe`, side by side with this one, and what changed here because of them |

## Legal

This repository contains no Blizzard code, assets or data, and neither does the app. You need your
own legally owned copy of the game. The recompiler works on the files you provide, and everything
derived from them stays on your machine. What may never be committed is set out in
[docs/LEGAL.md](docs/LEGAL.md).

The illustrations on this page are original drawings. They are not screenshots, and they use no
artwork from the game.

d2-recomp is not affiliated with, endorsed by or sponsored by Blizzard Entertainment or Apple.
Diablo II is a trademark of Blizzard Entertainment; the name is used only to say what the project
is compatible with. Apple, iPhone, iPad, Mac and Xcode are trademarks of Apple Inc. The code
in this repository is released under the MIT License ([LICENSE](LICENSE)). Third-party components
and design references are listed in [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).

Created in [T3 Code](https://t3.codes).
