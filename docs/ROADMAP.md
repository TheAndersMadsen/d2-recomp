# d2-recomp — Roadmap

> **Live progress is tracked in `docs/fleet/VERIFIED_MILESTONES.md`** (20
> verified milestones, evidence-linked) and `docs/fleet/FLEET_STATUS.md`.
> The milestone list below is the original plan; the fleet's dispatch+adapter
> runtime path has been overtaking it since wave ~30 — treat this file as the
> strategy map and those two as the truth.

Milestones with exit criteria. Effort notes are honest: after M1 this is a
months-scale, community-style project. "User install" below always means the
user's own legally-owned Diablo II files. The current native chain proof
uses 1.14b; the intended product target is 1.14d Lord of Destruction.

## M0 — Spike: prove the emit model ✅ (session 1)

- [x] Stdlib-only PE32 parser (`tools/recomp/pe.py`) + self-test
- [x] x86→C lifter spike (`tools/recomp/lift_poc.py`): hand-assembled x86-32
      program (recursive fib) → recursive-descent recovery → C11 with flat
      arena + emulated stack + native calls → compiles & runs **on aarch64**
- [x] Address-space runtime skeleton + self-test
- [x] Architecture, roadmap, legal docs; fleet research docs in `docs/research/`
- Exit criterion: `make poc` prints `fib(10) = 55` and a self-verifying PASS.

## M1 — Real binary through the pipeline (selected native chains ✅)

- [x] MPQ tooling and candidate extraction of the user's pack into
      ignored `priv/game/`; 1.14d Game.exe matches its full patch payload.
      Retained delta-terminal data remains unverified (see
      `docs/research/mpq-notes.md`).
- [x] Ghidra headless validated on real PEs; P-code export
      (`tools/ghidra/export_pcode.py`)
- [x] Seeded 1.14b `Game.exe`: 13,226 recovered functions plus 127 thunks
      compile to a native static archive. Emission covers 3,582,701 of
      3,582,720 P-code operations; 19 intentional INT3/UD2 traps remain.
      Emission coverage is not functional game completion.
- [x] Three selected real function chains run natively on Linux aarch64
      and match the x86 Unicorn reference (191 output lines), using
      deterministic import/TEB test doubles. This excludes production shim
      fidelity, full x87 equivalence and CRT-to-menu startup. See
      `docs/reversing/LIFTER.md` and `X87_VERIFICATION.md`.
- Exit criterion unchanged: a harness runs one lifted `Game.exe` function
  chain natively and matches expected output.

## M2 — Window, MPQ, first pixels

- [x] DC6/DCC/palette decoders and a Linux SDL asset viewer render menu
      background/logo assets; menu controls and game logic are not running.
- [ ] Original game reaches CRT startup and the first menu frame through
      real runtime import adapters (`docs/reversing/BOOT.md`).
- [ ] Compile and exercise the native display shell with an Apple SDK.
- Metal (macOS) video driver implementing the D2 video ABI; SDL3 shell.
- Decide Storm-recomp vs native MPQ reader (ADR-002).
- `Fog.dll` + `D2GFX`-equivalent path alive enough to show the D2 splash/logo
  from the user's MPQs.
- Exit criterion: original splash + main-menu background renders in a native
  macOS window at selectable scale.

## M3 — Main menu → gameplay loop

- Recomp `D2Client`, `D2Common`, `D2CMP`, `D2Win`, `D2Lang` far enough for:
  menu navigation, single-player character select, entering act 1 town.
- Data tables (txt/bin) load from user MPQs.
- Exit criterion: walk around Rogue Encampment at interactive framerate.

## M4 — Sound & cinematics

- D2Sound ABI → CoreAudio/SDL3; Bink/Smacker via FFmpeg for cinematics.
- Exit criterion: intro cinematic + in-game music/SFX.

## M5 — Save/load & full single-player

- `.d2s` savegames (compatible with the original format), quests, waypoints,
  death/rebirth; all five acts as reachable-by-testing smoke tests.
- Exit criterion: a saved character resumes exactly; normal playthrough
  plausible without crash.

## M6 — Multiplayer (TCP/IP)

- D2Net recomp or native reimpl (ADR-003); LAN/TCP/IP hosting & join.
- Exit criterion: two machines play one game.

## M7 — macOS product

- Universal app, notarization,DMG, asset-picker for the user's install,
  graphics options (integer scale, filters), Game Mode/controller support.
- Exit criterion: external testers play on Apple Silicon macs.

## M8 — iOS / iPadOS

- Static iOS app, Files-app provisioning of MPQs, touch controls (direct touch
  + virtual cursor), Game Controller, App Store or TestFlight distribution
  (policy per `docs/research/apple-targets.md`).
- Exit criterion: playable on iPad with the user's own files.

## Standing workstreams

- **Reversing support:** Ghidra MCP annotations → manifests, so function
  knowledge accumulates in-repo (no Blizzard code, just facts).
- **Verification:** differential harnesses vs the original for RNG-sensitive
  systems (item drops) once M3 lands, running under wine on x86 CI.
- **Research refresh:** keep `docs/research/` living documents; re-validate
  OpenD2/DevilutionX-adjacent findings each milestone.
