# Research index (session-1 fleet)

Living documents produced by the research fleet. Refresh each milestone;
every claim should carry a link or a file-path citation.

| Doc | What it covers | Fleet verdict |
|---|---|---|
| [opend2.md](opend2.md) | eezstreet/OpenD2: C++ reimpl mirroring D2's DLL layout | **2/5 as a base** (dormant 2021, GPLv3, gameplay shell). 4/5 as format/engine-design reference |
| [opendiablo2-go.md](opendiablo2-go.md) | opendiablo2/opendiablo2: Go engine | **3/5, reference only** (GPLv3, dormant). Gold: DC6/DCC/DT1/DS1 decoders + d2records schema dictionary |
| [recomp-toolchains.md](recomp-toolchains.md) | Prior art + lifting options | Chosen pipeline: Ghidra headless P-code → custom C lifter + TOML metadata + Unicorn differential validation |
| [d2-binary-anatomy.md](d2-binary-anatomy.md) | Module map, versions, MPQ set, save format, reversing resources | Target-version analysis; corrections to folk wisdom (ijl11, no D2Video.dll, D2Sound not MSS) |
| [apple-targets.md](apple-targets.md) | macOS/iOS specifics | SDL3+Metal palette pipeline; BYO-files App Store path is viable (Delta precedent); FFmpeg-LGPL for Bink |
| [mpq-notes.md](mpq-notes.md) | Our clean-room MPQ reader notes + extraction log | *written by extraction agent* |

## Decisions driven by this research

- **Reference-only rule:** OpenD2 and opendiablo2 are GPLv3 → read for facts,
  never copy code into this MIT repo (see docs/LEGAL.md).
- **Primary recomp target: 1.14d** — the user's supplied files; Blizzard
  statically linked all module code into one monolithic `Game.exe` in 1.14a–d,
  which removes the cross-DLL ABI reconstruction problem entirely. 1.13d
  remains the documented alternate if the DLL seam is ever needed.
- **HAL stays native:** D2GDI/D2DDraw/D2Direct3D/D2Glide/D2Sound/BinkW32/
  SmackW32/ijl11 are never recompiled — Metal/CoreAudio/FFmpeg/libjpeg-turbo
  reimplement their ABIs.
