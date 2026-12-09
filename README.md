<div align="center">

<img src="docs/readme/icon.png" width="128" height="128" alt="D2 Recomp icon">

# D2 Recomp

**Diablo II: Lord of Destruction, natively recompiled for Apple Silicon, iPhone, iPad, and Linux — with working Classic Battle.net.**

MIT · macOS 13+ · iOS 16+ · Linux ARM64 / x64 · Bring your own 1.14d game files

<a href="#get-d2-recomp"><img src="docs/readme/get.png" width="220" alt="Get D2 Recomp"></a>

<br><br>

<img src="docs/readme/hero.svg" width="840" alt="D2 Recomp overview">

<img src="docs/readme/facts.svg" width="840" alt="D2 Recomp project facts">

</div>

| | |
| :--- | :--- |
| **Platforms** | macOS 13+ (Apple Silicon), iPhone & iPad (iOS 16+), Linux (ARM64 / x86_64) |
| **Graphics** | Metal GPU pipeline (ProMotion 120 fps, MetalFX Spatial Upscaling, EDR Bloom) + Perspective Mode |
| **Audio & Cinematics** | Native 3D/streaming sound + hardware-smooth Bink cinematics via dynamic LGPL FFmpeg |
| **Controls** | Custom touch HUD & radial skill wheel (iOS), MFi / console controllers, keyboard & mouse |
| **Multiplayer** | Direct TCP/IP LAN & opt-in Classic Battle.net 1.14d (`--battlenet`) |
| **Privacy & Legal** | 100% local & offline by default · Zero telemetry · MIT code ([docs/LEGAL.md](docs/LEGAL.md)) |

---

## What's New

- **One-Command Installer** — Paste a single command, drop your legal Diablo II 1.14d folder into Terminal, and let `setup.sh` verify MPQs, lift `Game.exe` to AOT C11, build, and launch.
- **Diablo II Rune `II` Artwork** — Hand-hewn obsidian rune emblem with molten twin pillars across macOS, iOS, and repository badges.
- **Metal & Perspective Mode** — Full Metal Glide3 GPU path with Perspective rendering, LUT palette/gamma decoding, MetalFX upscaling, and ProMotion display pacing on Apple Silicon and iOS.
- **Streaming Bink Cinematics** — Full-screen Act intro and transition playback powered by an automated, sandbox-safe LGPL FFmpeg build on iOS and Linux.
- **Battle.net 1.14d & Mobile Polish** — Translated `CheckRevision.dll` / Warden Maiev verification (`--battlenet`), encrypted retail MPQ CD-key writer (`tools/bnet/cdkey.py`), proper iOS background suspend/resume handling, clipboard paste, and CoreHaptics feedback.

---

## About

**D2 Recomp** statically recompiles **Diablo II: Lord of Destruction 1.14d** directly from your own `Game.exe` into standard C11 source code. There is no x86 emulator, no Wine translation layer, and no runtime JIT — just ahead-of-time native machine code running straight on Apple Silicon, iPhone, iPad, and Linux.

<p align="center">
  <img src="docs/readme/platforms.svg" width="840" alt="Supported platforms">
</p>

Because Sanctuary runs natively without emulation overhead, D2 Recomp stays whisper-quiet and battery-friendly while driving crisp retina scaling, optional MetalFX spatial upscaling with EDR bloom, and full touch or controller play anywhere.

<p align="center">
  <img src="docs/readme/flow.svg" width="840" alt="How static recompilation turns your local Game.exe into native code">
</p>

### Built for Touch, Controller, and Desktop

- **iPhone & iPad**: Ergonomic thumb stick, belt & skill quick-slots, one-tap panels, keyboard entry, clipboard paste, and CoreHaptics combat/UI feedback.
- **Controllers**: Instant play with Backbone, DualSense, Xbox, and MFi controllers alongside seamless touch handoff.
- **macOS & Linux**: Native windowing with Retina/HiDPI crispness, Perspective Mode toggle, keyboard shortcuts, and optional Battle.net networking.

<p align="center">
  <img src="docs/readme/touch.svg" width="415" alt="iOS touch controls">
  <img src="docs/readme/controller.svg" width="415" alt="Controller support">
</p>

---

## Get D2 Recomp

### One-command install (macOS & Linux)

Open Terminal, paste this line, and press **Return**:

```bash
curl -fsSL https://raw.githubusercontent.com/TheAndersMadsen/d2-recomp/main/install.sh | bash
```

1. **Paste & run** — `install.sh` checks your OS/tools and downloads `d2-recomp` into `~/d2-recomp`.
2. **Drop your Diablo II 1.14d folder** — Drag your Diablo II install folder (or `Game.exe`) into the Terminal window when prompted.
3. **Play** — `setup.sh` verifies your archives, lifts `Game.exe` into native C11 once, compiles the app, installs **D2 Recomp.app** into Applications (or `play-d2.sh` on Linux), and opens the game.

> You need your own legal copy of **Diablo II: Lord of Destruction (patch 1.14d)**. No copyrighted assets or game binaries live in this repository.

<details>
<summary><strong>Install to iPhone or iPad (Xcode + Apple Silicon Mac)</strong></summary>

1. Connect your iPhone/iPad via USB (with Developer Mode enabled) or boot an iOS Simulator.
2. Find your device or simulator ID:
   ```bash
   xcrun devicectl list devices       # physical iPhone / iPad
   xcrun simctl list devices available # iOS Simulator
   ```
3. Run `setup.sh` (or pass flags straight through `install.sh`):
   ```bash
   ./setup.sh /path/to/DiabloII --target ios-device --udid <YOUR_DEVICE_UDID>
   # or for Simulator:
   ./setup.sh /path/to/DiabloII --target ios-sim --udid <YOUR_SIM_UDID>
   ```
`setup.sh` packages the lifted C11 shards, cross-compiles the minimal LGPL FFmpeg slice for iOS cinematics, signs the Metal app bundle, copies your MPQs straight into `Documents/GameData`, and launches on your device.

</details>

<details>
<summary><strong>Linux setup options &amp; dependencies</strong></summary>

Install build dependencies for your distro if not already present:

- **Ubuntu / Debian**: `sudo apt install build-essential cmake ninja-build python3 pkg-config zlib1g-dev libbz2-dev libsdl3-dev`
- **Arch Linux**: `sudo pacman -S base-devel cmake ninja python pkgconf zlib bzip2 sdl3`
- **Fedora**: `sudo dnf install @development-tools cmake ninja-build python3 pkgconf-pkg-config zlib-devel bzip2-devel SDL3-devel`

If system FFmpeg development headers (`libavformat`, `libavcodec`, `libavutil`, `libswscale`, `libswresample`) are installed, Bink cinematics enable automatically (`--no-ffmpeg` disables them). Missing `sdl3` falls back to fetching SDL3 3.4 statically via CMake.

Launch later using `build/setup/play-d2.sh`.

</details>

<details>
<summary><strong>Classic Battle.net 1.14d &amp; CD keys (<code>--battlenet</code>)</strong></summary>

<p align="center">
  <img src="docs/readme/multiplayer.svg" width="840" alt="Multiplayer and Battle.net opt-in">
</p>

Networking is **off by default**. To enable online Battle.net realms:

```bash
# Install your own 16- or 26-character Classic + LoD keys into your local MPQs:
python3 tools/bnet/cdkey.py install --game-dir /path/to/DiabloII

# Build / launch with Battle.net opted in:
./setup.sh /path/to/DiabloII --battlenet
```

See [docs/platform/BATTLENET.md](docs/platform/BATTLENET.md) for full details on translated `CheckRevision.dll`, Warden verification, and `--battlenet` flags.

</details>

<details>
<summary><strong>Already cloned the repo?</strong></summary>

```bash
git clone https://github.com/TheAndersMadsen/d2-recomp.git
cd d2-recomp
./setup.sh --check-only /path/to/DiabloII   # verify your 1.14d files first
./setup.sh /path/to/DiabloII                # lift once, build, and play
```

Useful flags: `--target mac|linux|ios-sim|ios-device`, `--round <name>`, `--jobs <N>`, `--bundle <tgz>`, `--no-ffmpeg`, `--no-open`, `--help`.

</details>

---

## Information

| Field | Details |
| :--- | :--- |
| **Target Version** | Diablo II: Lord of Destruction `1.14d` (`Game.exe` SHA-256 `631066c1...adaaf`, 371/371 IAT imports wired) |
| **Lifted Surface** | Whole-binary P-code IR lift (`14,638` recovered functions into standalone C11 shards) |
| **Dependencies** | CMake 3.24+, C11 compiler, SDL3, zlib, bzip2; Ghidra 12.1.4 + JDK 21 (auto-fetched on first lift unless cached or `--bundle` is supplied) |
| **License** | MIT ([LICENSE](LICENSE)) |

---

## App Privacy

- **Local by default**: Networking is disabled unless you pass `--battlenet` (or add `--battlenet` to iOS `Logs/launch-options.txt`).
- **Your files stay yours**: Your MPQs, `Game.exe`, saves (`.d2s`), and CD keys never leave your device and are never included in source control or builds.
- **No analytics**: Zero tracking, telemetry, or crash-reporting servers.

---

## Questions

<details>
<summary><strong>What files do I need to get started?</strong></summary>

Your legal Diablo II: Lord of Destruction `1.14d` folder containing `Game.exe`, `D2.LNG`, `d2data.mpq`, `d2char.mpq`, `d2exp.mpq`, `d2sfx.mpq`, `d2speech.mpq`, `d2music.mpq`, `d2xmusic.mpq`, `d2xtalk.mpq`, and `patch_d2.mpq` (plus optional `d2video.mpq` and `d2xvideo.mpq` for cinematics). Run `./setup.sh --check-only /path/to/folder` anytime to verify.

</details>

<details>
<summary><strong>Does D2 Recomp include any Diablo II artwork or code?</strong></summary>

No. The repository contains zero copyrighted assets, zero extracted game data, and zero original binaries. Everything builds strictly from clean-room runtime C11 code plus the C11 shards lifted locally from your own `Game.exe`.

</details>

<details>
<summary><strong>How long does first-time setup take?</strong></summary>

The one-time Ghidra baseline + whole-game C11 lift and shard compilation takes roughly 5–15 minutes depending on CPU cores and RAM. Every subsequent run reuses the cached shards under `build/<round>/lift/` and compiles in seconds.

</details>

<details>
<summary><strong>What if my CD/digital install needs patching to 1.14d?</strong></summary>

See [tools/first_run/restore_game_data.py](tools/first_run/restore_game_data.py) (`--help`) and [docs/platform/MAC_FIRST_RUN.md](docs/platform/MAC_FIRST_RUN.md).

</details>

---

## For developers

| Topic | Reference |
| :--- | :--- |
| Architecture & 3-layer split | [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| Whole-binary P-code -> C11 pipeline | [docs/reversing/PIPELINE.md](docs/reversing/PIPELINE.md) |
| Apple / Metal / iOS / macOS host | [docs/platform/apple.md](docs/platform/apple.md) & [docs/platform/MAC_FIRST_RUN.md](docs/platform/MAC_FIRST_RUN.md) |
| Battle.net 1.14d wiring (`CheckRevision`, Warden) | [docs/platform/BATTLENET.md](docs/platform/BATTLENET.md) |

Run the test & validation suite:

```bash
make -j4 poc test runtime
python3 tests/glm_wave2/apple_shell_test.py
python3 platform/apple/checks/validate.py
python3 tools/repo_guard.py
```

---

## Credits and legal

Diablo II® and Diablo II: Lord of Destruction® are registered trademarks of Blizzard Entertainment, Inc. This project is an independent, clean-room static recompilation runtime and toolchain and is not affiliated with or endorsed by Blizzard Entertainment. You must own legal copies of the game files to run D2 Recomp.

Released under the [MIT License](LICENSE). Full clean-room policy, third-party notices, and legal guidelines are in [docs/LEGAL.md](docs/LEGAL.md).
