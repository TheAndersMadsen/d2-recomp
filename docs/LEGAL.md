# Legal & licensing

## What may never be committed here

- Blizzard Entertainment binaries (`Game.exe`, `Storm.dll`, `D2*.dll`, …) or any
  byte-derived artifacts of them (no lifted-code outputs in git; lift outputs are
  build artifacts).
- Blizzard assets: MPQ contents, art, sound, video, text, fonts, save files.
- Registry dumps, CD keys, or anything that enables piracy.

The recompiler consumes **the end user's own legally-owned copy** of Diablo II.
Derived recompiled objects stay on the user's machine, exactly like
Zelda 64: Recompiled / UnleashedRecomp handle original ROMs/ISOs.

## This repository's code

`d2-recomp` tooling, runtime, and platform shells: **MIT** (see `LICENSE`).
Copyright holders: the project contributors (Anders Madsen et al.).

## Third-party components (planned)

| Component | Use | License | Notes |
|---|---|---|---|
| Ghidra | function recovery / P-code | Apache-2.0 | analysis runs offline; no Ghidra code shipped in apps |
| FFmpeg (LGPL build) | Bink/Smacker decode | LGPL-2.1+ | keep GPL bits off; App Store mechanics in apple-targets research |
| libjpeg-turbo | JPEG (replaces ijl15) | BSD-3 / IJG | |
| SDL3 | window/input/audio shell | zlib | permissive, App Store safe |
| Metal / MetalKit | renderer | Apple SDK terms | |
| OpenD2, opendiablo2 | **reference reading only** | see their repos | no code copied until licenses + provenance are cleared in an ADR |
| DevilutionX, D2DX (GPL-3.0), Zelda64Recomp, UnleashedRecomp | prior art / inspiration | various | inspiration and technique references; D2DX cited read-only, no code reuse |

## Apple distribution

User-supplied-files games have App Store precedent (Delta, 2024) but the safe
pattern is: **no bundled game data**, files enter via the Files app / file
sharing, and the app never URLs users to pirated content. TestFlight and EU
sideloading are fallbacks. Details: `docs/research/apple-targets.md`.

## Trademarks

Diablo II is a trademark of Blizzard Entertainment. This project is unaffiliated;
the name is used descriptively.
