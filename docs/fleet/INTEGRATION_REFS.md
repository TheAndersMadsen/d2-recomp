# INTEGRATION_REFS — upstream & local precedent for module assembly/replacement (wave-44)

Status: v1, 2026-10-10, agent `integr-C` (read-only survey; sole write is this file). Facts
only; uncertain items tagged **[H]**. No local D2MOO/OpenDiablo2 clones exist today (checked
/srv/dev and the worktree); local claims cite the repo's own research notes.

## 1. Local prior art (what the repo already records)

- `docs/research/prior-art/reimplementations.md` — 29-project survey. D2MOO ≈220K LOC (D2Game
  147K, D2Common 70K), ~11,055 `//1.10f: <module>.0x…` address comments, 1,308 named D2Common
  ordinals, **361 typed Storm prototypes** in `Storm/include/Storm.h`; D2Win/D2Lang partial;
  Storm/D2Sound/D2MCPClient stubs; **no D2Client/D2Launch/D2Multi/Bnclient public anywhere**.
- `docs/research/prior-art/render-wrappers.md` — the 1.14b D2Gfx **54-slot driver table is
  verified [V] at 0x7C0D48**, per-mode selector 0x72C0D0 (GDI 0x747E00, OpenGL slot 0x72C0E4
  NULL); D2MOO arities match all 54 slots. `docs/research/opend2.md` — OpenD2 (GPL-3, dormant
  2021): Quake-style engine, modules = shared libs behind a `D2ModuleImportStrc` vtable.
- `docs/reversing/LOADER.md` + `docs/reversing/BOOT.md` — this runtime's 4 GiB flat arena +
  `runtime/src/pe_image.c` PE loader (shadow page table, 4 KiB); 1.14b entry 0x6854F2; 65 C++
  static constructors needing relocation-driven seeding.
- `docs/fleet/IMPORT_CENSUS.md` — 1.14d Game.exe imports 19 DLLs / 371 thunks; 263 bound, 46
  stub-known, 62 missing (82.5% known). `docs/fleet/STORM_INTEGRATION_VERIFICATION.md` — real
  Storm `SFileOpenFile`/`SFileOpenFileEx` reads verified byte-for-byte vs `mpq.c`.
  `docs/fleet/INTEGRATION_QUEUE.md` — boot reached initial-save creation; blocked at
  `LoadLibraryExA("D2.LNG")` → 126 → "Unable to start LNG manager."

## 2. D2MOO — github.com/ThePhrozenKeep/D2MOO

- MIT, branch `master`, created 2020-12-25; local research pin **5596f5c (2026-09-15)**; base
  **1.10f**; assets/binaries required, not shipped. Coverage: D2Common + D2Game ("contain
  most of the game logic"); a built **D2Common.dll can now directly replace the retail DLL**
  (per-ordinal status in
  [D2Common.patch.cpp](https://github.com/ThePhrozenKeep/D2MOO/blob/master/D2.Detours.patches/1.10f/D2Common.patch.cpp));
  all other DLLs **cannot** be swapped wholesale ("Can I replace the game .dll files? NO!").
- Loader/entry: not a new exe — [D2.Detours](https://github.com/Lectem/D2.Detours) (submodule)
  injects patch DLLs into the retail process via `D2.DetoursLauncher [Game.exe]` (patch DLLs
  under `./patch`, env `DIABLO2_PATCH`); rule: **one patch DLL per original DLL**
  ([AdvancedBuildAndRun.md](https://github.com/ThePhrozenKeep/D2MOO/blob/master/doc/AdvancedBuildAndRun.md),
  [issue #20](https://github.com/ThePhrozenKeep/D2MOO/issues/20)). Reuse relevance:
  per-ordinal replacement with "unpatched ordinal forwards to original" mirrors this corpus's
  row-level verification; MIT permits reuse; 1.10f logic ≠ 1.14 behavior — spec, not oracle.

## 3. OpenDiablo2 — github.com/OpenDiablo2/OpenDiablo2

- **GPL-3.0**, repo **ARCHIVED** (created 2018-11-22; last commit 7f92c57, 2021-10-21 per
  [pkg.go.dev](https://pkg.go.dev/github.com/OpenDiablo2/OpenDiablo2)); split into
  [AbyssEngine](https://github.com/AbyssEngine); successor
  [AbyssEngine/OpenDiablo2](https://github.com/AbyssEngine/OpenDiablo2) also archived.
  Approach: **full clean-room reimplementation in Go** (ebiten + akara ECS) — runs *no*
  original code; requires the user's legally owned MPQs
  ([README](https://github.com/OpenDiablo2/OpenDiablo2)). Runnable but shallow (menu flow +
  Act-1 town walk; no AI/combat/save parity) per `opendiablo2-go.md`.
- Proves: assets alone (MPQ/DC6/DCC/DT1/DS1/txt) suffice for a runnable Linux/macOS program —
  and that its clean-room gameplay parity died before arrival; reconstruct the modules instead.

## 4. Module-replacement loaders (what each proves)

- **PlugY** ([ChaosMarc/PlugY](https://github.com/ChaosMarc/PlugY), GPL-3;
  [plugy.free.fr](http://plugy.free.fr/en/), v14.03 supports 1.14d): PlugYRun writes a
  LoadLibraryA stub into Game.exe via WriteProcessMemory with **per-version offsets
  (1.07→1.14d, incl. V114b `loadCallerAddr += 0x1BCB`)**, then calls the module's `Init` at
  **ordinal 10000** / `Release` at 10001
  ([PlugYRun.cpp](https://github.com/Speakus/plugy/blob/master/PlugYRun/PlugYRun.cpp)) —
  post-boot module insertion against a fixed `Init(hInst)` entry, retargeted per version.
- **D2DX** ([bolrog/d2dx](https://github.com/bolrog/d2dx), GPL-3; v0.99.529/d95d19a local):
  drop-in `glide3x.dll` + Microsoft Detours; supports 1.09d/1.10f/1.12/1.13c/1.13d/1.14d
  (README) — an *entire external API module* (Glide backend) replaced without touching
  internal code, but version-scoped; it refuses 1.14b. **D2GL**
  ([bayaraa/d2gl](https://github.com/bayaraa/d2gl), GPL-3): same seam ×2 — glide3x **and**
  ddraw.dll, hooking 13 D2Gfx + 10 D2Win functions (`render-wrappers.md`).
- **jaenster D2OpenGL** ([jaenster/D2OpenGL](https://github.com/jaenster/D2OpenGL), MIT for
  slots/install): builds a full 54-slot replacement driver table and installs it into the
  **NULL OpenGL selector slot (mode 5)** on 1.10f–1.14d, patching the mode-selection site —
  the only public precedent for replacing a whole backend *at the table level*; 1.14b's slot
  0x72C0E4 (equivalent) is verified NULL.
- **Storm/MPQ face**: [StormLib](https://github.com/ladislav-zezula/StormLib) (MIT) implements
  SFile* for MPQ v1–4 (file I/O only, no SMem/SStr/SReg/SNet); ShadowFlare's SFmpq
  ([WinMPQ](https://github.com/ShadowFlare/WinMPQ)) "emulates the interface of … Storm MPQ
  functions … as a replacement … without even needing to recompile" — a drop-in Storm API
  precedent. Counter-precedent: Storm's MPQ crypt tables are set up by a static constructor
  whose behavior differs between static-link and `LoadLibrary` load modes, so a swapped Storm
  fails downstream until re-initialized
  ([Phrozen Keep #66851](https://d2mods.info/forum/viewtopic.php?t=66851)).
- **Fog/D2Net at ordinal granularity**: jaenster [libd2](https://github.com/jaenster/libd2)
  (MIT) `d2fog` (2,236 LOC: allocator, bin-file linker, bitstream) and `d2net` (the 11 D2Net
  ordinals; replacing D2Net removes 31 Fog ordinals);
  [d2-dedicated-server](https://github.com/jaenster/d2-dedicated-server) (MIT) runs retail
  D2Game/D2Common headless against those Zig replacements — periphery substitutable.

## 5. Synthesis for the load-and-dispatch integration (precedent-backed)

1. **Assembly is per-module behind export surfaces, never whole-exe.** Prior art replaces one
   module/ordinal at a time (D2MOO ordinals, PlugY Init@10000, D2DX glide3x); nothing replaces
   Game.exe — this project is the inverse: Game.exe is itself one of the 22 verified PEs, so
   replacement reduces to wiring dispatch-table entries; D2MOO's "one patch DLL per original
   DLL" rule becomes one adapter/registration boundary per family.
2. **Load order = constructor order; it must be executed, not skipped.** Retail boot runs 65
   C++ static constructors recovered by relocation seeding (`docs/reversing/BOOT.md`), and the
   Phrozen Keep record shows Storm breaking when its constructor-time table setup is bypassed.
   The boot lane's LNG failure (`LoadLibraryExA("D2.LNG")` → 126) is the same class: fix the
   adapter surface in retail order; do not bypass the load.
3. **The Storm (BFTP/MPQ) face is proven substitutable, and already verified here.** StormLib
   + SFmpq prove SFile* reimplementable; `STORM_INTEGRATION_VERIFICATION.md` proves this
   runtime's `mpq.c` matches real Storm reads byte-for-byte. SMem/SStr/SReg/SNet have **no
   open implementation** (`reimplementations.md` §5): the corpus's verified Storm rows are
   the only implementation available; D2MOO's 361 Storm prototypes are the naming reference.
4. **Vtables are the proven swap points; the D2Gfx driver table is verified in this binary.**
   D2OpenGL (table-level swap) + D2DX/D2GL (backend-level swap) bracket the approach; 1.14b's
   54-slot table at 0x7C0D48 and selector 0x72C0D0 are mapped with a NULL OpenGL slot, so a
   host render backend attaches exactly where D2OpenGL did. **[H]** whether GDI cel slots
   32–38 self-rasterize vs. delegate to D2CMP is unverified (`render-wrappers.md` §0.5).
5. **Import binding, not import guessing.** PlugY's per-version offset tables and D2DX's
   version-scoped support list show hardcoded addresses rot across builds (1.14b is supported
   by *nothing* upstream; SGD2FreeRes is the only project with 1.14b patch sites). This repo
   replaces that practice with `IMPORT_CENSUS.md` (371 thunks, 82.5% known): extend the
   census; do not copy community offsets.
6. **What is NOT available upstream — and therefore already owned here.** D2Client, D2Launch,
   D2Multi, Bnclient, D2Sound have no public reconstruction (`reimplementations.md`); this
   corpus has D2Launch 233/233 and D2MCPClient 162/162 fully closed, the rest verified by
   family docs (RECOMP_STATE.md): periphery per StormLib/libd2, logic from verified rows,
   boot path driven by `metadata/boot/boot_path.toml` stages.
