# d2-recomp — Architecture

Status: **draft v1** (session 1, 2026-10-06). Research inputs live in `docs/research/`
and refine the details below; decisions recorded here are binding until an ADR says otherwise.

---

## 1. Mission

Translate Diablo II's Win32 x86 modules into portable C11 that compiles for
macOS (arm64) and iOS/iPadOS as fully static, first-party apps. The result should
be *the original game* — not a reimplementation — with OS-specific layers replaced
by native ones.

Non-goals (for now): Battle.net, anti-cheat interop, binary-perfect bug
compatibility with patch-era exploits, multiplayer with unmodified Windows clients.

## 2. Strategy (ADR-001)

| Option | Summary | Verdict |
|---|---|---|
| A. Recompile *everything* | Recomp even D2GDI/D2Sound/BinkW32 | Maximum fidelity, maximum work; rasterizer/CPU-heavy HAL code is useless on iOS |
| **B. Recomp game logic, reimplement HAL** | Recomp D2Game/D2Client/D2Common/Storm/Fog/…; native video/sound/codec drivers behind the original ABIs | **Chosen.** Standard recomp practice (UnleashedRecomp replaced the Xbox kernel; Zelda recomp replaced the RSP/OS) |
| C. Port OpenD2 | Ship the incomplete C reimplementation | Fallback; blocked on its completeness — see `docs/research/opend2.md` |
| D. Clean-room reimplementation (DevilutionX-style) | Years of work for D2's scope | Rejected for this goal |

Track kept alive: mine OpenD2 + opendiablo2-go for file-format knowledge
(DC6/DCC/DT1/DS1, MPQ) and, if a recompiled module proves intractable (candidates:
D2Net), reimplement that module natively behind the same exported ABI.

## 2a. Decision ADR-004 (owner, 2026-12-08): Blizzard's Battle.net version module is translated, not emulated

When the game logs on to Battle.net, the server sends `CheckRevision.mpq`,
which holds `CheckRevision.dll`: Blizzard's own signed 32-bit module whose
`CheckRevision` export computes the version hash the client reports. The
game checks the signature, loads the module and calls it. To work as the
retail client does, this project runs that module too. Options weighed and
the choice:

| Option | Summary | Verdict |
|---|---|---|
| **A. Translate it ahead of time with the game's pipeline** | The module is lifted to C11 and built as a second translated image, exactly like `Game.exe`; Blizzard's logic runs natively | **Chosen by the owner.** MIT-clean, runs on iOS; probe: 99.97 % of it lifts and compiles unchanged |
| B. Emulate it | Unicorn in the app | Rejected: GPL-2, JIT-only (no iOS) |
| C. Reimplement the check | Our own code for the version hash | Rejected: the owner's requirement is "work as intended"; it also breaks when Blizzard changes the algorithm |

Binding conditions:

1. **Only a translated module runs.** The runtime loads the downloaded
   module only when its bytes hash to a build that was translated. Anything
   else fails the game's `LoadLibrary` as today, and the host says why.
   Untranslated bytes are never executed — the project's principle is
   unchanged.
2. **The signature is verified for real.** Before the module is loaded, the
   runtime verifies Blizzard's Authenticode signature with a real verifier —
   for the game's own check (`0x516de1`) and for the module's imports. There
   is no "trust on hash" shortcut for the signature itself.
3. **Provenance as for the game.** The translated module derives from
   Blizzard's code: it is built from the player's own downloaded copy and
   stays under `build/` or `priv/`; nothing derived from it is committed.
4. **Off by default.** It runs only under the host's `--battlenet` opt-in.
5. **Proved, not assumed.** The translated module is compared with the
   original x86 under Unicorn (a development tool), and end to end by the
   server's answer to the logon.

When Blizzard changes the module's code (its link date has been
2020-02-25 while the wrapper was rebuilt in 2026), it is translated again.
Facts and evidence: `docs/fleet/FLEET_WAVE95.md`.

## 3. Target and module disposition

Target version: **1.14d Lord of Destruction** — the version the project owner
actually owns (supplied pack: 1.14b installers + 1.14d patchers). In 1.14a–d
Blizzard statically linked all module code into one monolithic `Game.exe`,
which removes the cross-DLL ABI reconstruction problem entirely: one PE in,
one recompiled unit out. Tradeoff: the richest public offset corpus targets
the older DLL-based builds (1.13c/d), so metadata curation leans more on our
own Ghidra analysis. Version survey: `docs/research/d2-binary-anatomy.md`.

> The disposition table below describes the **1.13d DLL layout** for clarity.
> Under **1.14d**, every "Recomp" row collapses into `Game.exe`; only the
> codec/HAL sidecars (`BinkW32.dll`, `SmackW32.dll`, `ijl11.dll`, DirectX
> redists) remain separate files.

| Module | Role | Disposition |
|---|---|---|
| `Game.exe` (+ `Diablo II.exe` launcher) | Shell, cmdline, module loading | **Recomp** `Game.exe`; replace the launcher with a native one |
| `Storm.dll` | Heap, MPQ archives, crypto, strings | **Recomp** (its semantics are pervasive) |
| `Fog.dll` | Core services: memory, error handling, versioning | **Recomp** |
| `D2Common.dll` | Shared data tables, bin/txt, item/monster/skill core | **Recomp** |
| `D2Game.dll` | Server-side simulation | **Recomp** |
| `D2Client.dll` | Client-side simulation, UI glue | **Recomp** |
| `D2CMP.dll` | Render core (cel/clip), DC6/DCC | **Recomp** |
| `D2Win.dll`, `D2Lang.dll` | Windowed UI controls, fonts, localization | **Recomp** |
| `D2Net.dll` | Transport | **Recomp** (TCP/IP); Battle.net paths stubbed |
| `D2GFX.dll`, `D2GDI.dll`, `D2DDraw.dll`, `D2Direct3D.dll`, `D2Glide.dll` | Rasterizers / video backends | **Native reimpl**: one Metal driver implementing the D2 video-driver ABI |
| `D2Sound.dll` | Audio driver (Blizzard's own DirectSound wrapper, *not* Miles) | **Native reimpl** (CoreAudio/SDL3) |
| `BinkW32.dll`, `SmackW32.dll` | Cinematic codecs | **Replace with FFmpeg** (LGPL build) |
| `ijl11.dll` / `ijl15.dll` (version-dependent) | Intel JPEG | **Replace with libjpeg-turbo** |
| Win32 kernel/user/gdi surface | Heaps, events, files, registry, messages, TEB/TLS | **Shims** in `runtime/` |

## 4. Memory & execution model

- **Flat 4 GiB address space.** Recompiled code sees the original linear addresses.
  Implementation: one large `mmap` arena (macOS/iOS handle 4 GiB reservations fine);
  guard pages around reserved regions; accesses go through `rd8/16/32` helpers at
  `-O0/-O1` (compiler discipline per §8).
- **Emulated stack, native call graph.** `ESP` lives in the arena; recovered
  functions are real C functions, so a native call mirrors each emulated `call`
  1:1. The spike in `tools/recomp/lift_poc.py` demonstrates exactly this model.
- **Registers/flags.** A per-thread context struct holds GPRs; flags are
  materialized by arithmetic helpers (`cmp32`, `sub32`, …) as in the spike.
- **Calling conventions.** Exports are `__stdcall`-flavored per PE export table;
  internal conventions (VC6: cdecl/stdcall/MS fastcall) are recovered per function
  by the analyzer and declared on emitted functions. Marshaling happens only at
  native/shim boundaries.
- **TEB/FS segment.** Per-thread TEB struct at the magic linear address; FS base
  selects it; TLS slots are an array inside it.
- **Cross-module calls.** PE import tables are resolved at *link time*: imports
  bind to recompiled symbols (module-to-module) or to shim thunks (module-to-OS).
  Exports keep both name and ordinal.
- **Computed control flow.** Jump-table targets recovered by Ghidra become
  `switch`-dispatch; indirect *calls* through function-pointer tables (D2's video/
  sound driver structs!) become calls through emitted thunk tables. Unknown
  indirect targets trap loudly in debug builds.

## 5. Recompiler pipeline (`tools/recomp`)

```
PE files ──► pe.py (headers/imports/exports/relocs)          [session 1 ✅]
        ──► Ghidra headless: import + analysis, function
            recovery, jump tables; export boundaries + P-code JSON
        ──► pcodelift.py: P-code → RIR → C11 per function    [next]
        ──► ABI manifests (YAML): which exports are shimmed natively
        ──► per-module static libs + runtime + platform shell → app
```

- Ghidra (Apache-2.0) is the function-recovery engine: `~/.local/bin/ghidra`
  wraps `GHIDRA_INSTALL_DIR=~/.local/share/ghidra-agent/ghidra_12.1.4_PUBLIC`
  on this machine, and a Ghidra MCP service is available for interactive
  renaming/annotation that feeds back into lift manifests.
- The **spike** (`lift_poc.py`, session 1) skips Ghidra: it ships a tiny
  documented decoder for an x86 subset, runs recursive-descent function
  recovery, and emits C in the production shape (flat arena, emulated stack,
  native calls, flag helpers). It proves the emit model end-to-end.
- Local decoder tools (capstone) are *optional* conveniences only; the
  production semantic source is Ghidra P-code.

## 6. Runtime (`runtime/`)

| Area | Content | State |
|---|---|---|
| `address_space` | Flat arena, guarded loads/stores, trap hook | skeleton (session 1) |
| `winshim` | Heap*(Storm calls it)*, critical sections, events, files, time, registry→defaults store, TEB/TLS | headers/stubs |
| `video` | Metal driver implementing the D2 video-driver ABI: 8-bit palettized surfaces, palette as 256×1 texture + indexed texture, dirty-rect uploads, integer + filtered scaling | design |
| `audio` | D2Sound ABI → SDL3/CoreAudio mixer | design |
| `codecs` | Bink/Smacker → FFmpeg; JPEG → libjpeg-turbo | design |
| `crt` | The slivers of msvcrt the recompiled modules actually import | stubs |

## 7. Platform shell (`platform/`)

- **Shell:** SDL3 (zlib) for window/input/audio on macOS; iOS backend of SDL3 +
  UIKit glue; Game Controller support; touch → game cursor mapping on iOS.
- **Renderer:** Metal, palette-indexed pipeline (see `docs/research/apple-targets.md`).
- **Apps:** macOS app + iOS app, both thin static shells around the same core;
  Xcode projects generated from CMake (or xcodegen).
- **Assets:** never bundled. The user drops their own MPQs into the app's
  Documents (Files app / file sharing); MPQ mount order follows the original,
  `Patch_D2.mpq` last (highest precedence).

## 8. Compiler discipline for recompiled code

- Compile emitted C at `-O0` (debug) / `-O1 -fno-strict-aliasing` (release);
  no LTO across recompiled modules; `volatile`-grade helpers for memory access.
- Function-level `traps()` for every unrecoverable semantic edge; debug builds
  log original addresses for correlating with Ghidra.

## 9. Risks / open questions

1. **Calling-convention recovery** for non-exported functions — mitigated by
   Ghidra analysis + manual manifests for hot/wrong-guess functions.
2. **In-recomp MPQ path vs native reader (ADR-002)** — under 1.14d the Storm
   code lives inside `Game.exe`; our clean-room reader (`tools/mpq.py`,
   built for extraction) can back a fully native asset layer if recompiled
   archive code fights the shim layer. Decision at M2, informed by
   `docs/research/mpq-notes.md` and the MIT-licensed StormLib as oracle.
3. **D2Net/Battle.net** — TCP/IP only at first; LAN-style play.
4. **x87/SSE state** in D2's math — P-code covers semantics; verify precision
   against original for gameplay-affecting RNG (D2 RNG is integer-based, good).
5. **App Store policy** for user-supplied-file games — see apple-targets
   research; TestFlight/sideload always available as fallback.
