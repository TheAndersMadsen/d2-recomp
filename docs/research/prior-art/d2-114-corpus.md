# Prior art: the community D2 1.14 corpus, and how to reuse it on our 1.14b

Status: v1.1 (2026-10-07), research agent `prior-art/d2-114-corpus`.
v1.1 adds the macOS-build evaluation requested by the orchestrator (§3.6) and
`__FILE__`/`__LINE__` anchoring (§4.6).
Machine-readable companion: [`metadata/prior-art/d2-114-sources.toml`](../../../metadata/prior-art/d2-114-sources.toml)
(source catalogue + every 1.14b address verified below).
Sibling docs: [render-wrappers.md](render-wrappers.md) owns the D2Gfx driver
slot names in detail; [recomp-tooling.md](recomp-tooling.md) covers lifting
toolchains. [../d2-binary-anatomy.md](../d2-binary-anatomy.md) is the module
background and is not repeated here.

Rules: facts only (names, addresses, ordinals, struct offsets) with attribution
and licence. No code was copied from any project, and there are no Blizzard bytes
here. Clones are shallow and sit under the gitignored `reference/prior-art/`.
Tags: **[V]** verified against *our* binaries in this session (method in §4);
**[C]** community claim, not re-verified; **[I]** inference.

---

## 0. TL;DR

1. **No one has published a name database for our exact binary.** That is
   LoD `Game.exe` 1.14b, FileVersion 1.14.1.68, PE TimeDateStamp `0x56FC78A8`,
   entry RVA `0x2854F2` [V, matches SGD2MAPI's signature table]. No PDB has
   leaked for any D2 version. The Mac builds are stripped too: the 1.14b
   Mach-O in the user's own tome has one defined symbol [V], and the 1.14d one
   has imports only [C]. There is no devilution-style D2 decompilation.
2. **1.14b ≈ 1.14c, not 1.14d** [V]. 1.14d was rebuilt with frame pointers:
   the `55 8B EC` prologue occurs 9,040× in 1.14d versus 475× in 1.14b. Byte
   signatures from 1.14d therefore mostly fail on 1.14b (4/25 unique). 1.14C
   community addresses map onto 1.14b with **piecewise-constant deltas**:
   - code **+0** below ≈0x510000 and **+0x410** above;
   - data **+0x1000** for ≈0x70F000–0x7CD000 and **+0x10B8** for ≈0x879000–0x982000.

   I confirmed this function by function against 1.14d caller and xref counts:
   **62/66 of Mir's table resolved, and the other 4 are ambiguous, not
   contradicted.**
3. **Mapping 1.14d → 1.14b is still cheap without byte matching.**
   - Data globals: the xref-count fingerprint of the ±32-byte neighbourhood
     ports 27/41 data entries uniquely.
   - Functions: high-fan-in functions port by caller count inside an anchored
     window. Prototypes ported 16/42 of D2GL's and 42/121 of PlugY's 1.14d
     functions.

   - **`__FILE__`/`__LINE__` keys (best):** matching unique
     (source file, line) pairs gives **545 one-to-one function pairs**
     1.14d↔1.14b. They are 100 % monotone in link order, and 507/545 agree on
     caller count (§4.6).

   A Ghidra Version Tracking / BSim run seeded with these anchors should port
   most of the ~700 public 1.14d names.
4. **The large naming source is D2MOO** (MIT). It has about 10,900 functions
   annotated with **1.10f** DLL addresses and named in `MODULE_Verb` style:
   D2Game ≈6.4k, D2Common ≈3.65k, D2Win ≈0.5k, D2Gfx ≈0.2k, D2Net ≈0.1k.
   D2Client is not covered. It also has 1.10f `.def` ordinal→name files and
   struct layouts with static offset asserts.
   - The bridge **1.10f ordinal → 1.13c/1.13d ordinal → 1.14d RVA → 1.14b**
     exists in **PlugY `Commons/D2Funcs.h`** (GPL-3, about 120 functions
     carrying a 1.14d RVA) and in **D2GL** (GPL-3).
   - The 1.14d→1.14b step is §4's method.
5. **The D2Gfx driver table is fully named.** D2MOO's
   `D2GraphicsInterfaceStrc` has **exactly 54 `__fastcall` slots**:
   0 Detect, 1 Init, 2 Close, 3 CreateSurface, 6 StartDraw, 7 EndDraw,
   8 Blit, 9 ChangeRes, 12 SetOption, 20 GetDimensions, 22 SetGamma,
   28 SetPalette, 49 ClearScreen, 50 OutputString, 53 ClearCaches, and the rest.
   This agrees with every role BOOT.md §3.1 verified, with one wording
   difference on slots 13–15 (see §5). D2Gfx's own globals are now named in
   1.14b [V]:

   | VA | Name |
   |---|---|
   | `0x7C0D38` | VideoMode |
   | `0x7C0D3C` | IsWindowedMode |
   | `0x7C0D40` | ResolutionMode |
   | `0x7C0D44` | hWnd |
   | `0x7C0D48` | active driver table (BOOT.md) |
   | `0x72C098` | perspective flag |
6. **Correction to a premise: the Windows builds *do* keep source-file
   strings** [V]. Windows 1.14b references 278 `__FILE__` paths (2,491 code
   refs) from **1,430 functions**, mostly the
   `push __LINE__; push "file"` arguments of Fog allocator and error calls.
   What 1.14d Windows lacks is the assert *expressions*. The Mac 1.14b build
   (**same version 1.14.1.68, present in the user's LoD tome**) adds full
   `Module/Src/File.cpp` paths for module attribution (§3.6).

## 1. "Use this first": top 5 actions

| # | Action | Effort | Expected payoff |
|---|---|---|---|
| 1 | **Import `metadata/prior-art/d2-114-sources.toml` `[[ported]]` into the Ghidra project / metadata naming layer.** There are 110 entries: **98 verified** (two independent checks agree), 3 probable and 9 candidates. They include Fog alloc/free, Storm SFileOpen/CloseArchive, D2Win text/cel/MPQ, D2Lang GetStringByIndex, D2Common inventory/belt getters, `GetUnitStat`/`GetUnitState`, all D2Gfx/D2GDI/D2DDraw display globals, client globals (player, game type, difficulty, screen shift, unit table, area), and item/affix/string tables. | hours | It names the highest-fan-in hubs. Every one of `GetStringByIndex`'s 1,335 call sites, `GetUnitStat`'s 972, `FreeClientMemory`'s 323 and `DrawCelContext`'s 321 becomes self-describing. It also serves BOOT (D2Gfx/GDI globals) and VIDEO_ABI directly. |
| 2 | **Seed the 1.14b↔1.14d version map with `__FILE__`/`__LINE__` anchors (§4.6), then run Ghidra Version Tracking / BSim, then transfer all public 1.14d name sets.** 545 one-to-one function pairs come from shared unique (source file, line) keys. They are 100 % monotone in link order and 507/545 agree on caller count. Pair list: `build/prior-art/fl_pairs_d_b.tsv`, for the `build/version_map/` agent. The name sets to transfer: PlugY (≈120 fns + ordinals), D2GL (≈40), D2DX (≈17), d2bs `D2Ptrs.h` (111 fns + 70 vars), Charon (68 fns), d2bsng, SGD2MAPI 1.14D, jaenster/d2-dedicated-server's **320 named Windows-1.14d addresses** (MIT), and D2MOO's 53 `//1.14d:` notes. | 1–2 days | A dense, verified anchor skeleton (545 + 79) makes VT's call-graph correlators reliable despite the frame-pointer codegen change. Expect 500+ more names. Once a function's **1.13c/1.13d ordinal** is known, D2MOO's 1.10f `.def` and source supply its D2MOO name and a reference C body. |
| 3 | **Build our own 1.14b translation-unit (source file) map, with modules taken from the Mac 1.14b build in the user's own tome (§3.6).** Windows 1.14b references 278 source paths from **1,430 functions** (1,422 single-file), and the TUs are contiguous: 268 files form 289 runs, with the splits nearly all headers or COMDAT-folded code. Windows keeps 233 of its `.cpp` paths only relative (`.\UI\inv.cpp`). The Mac i386 build `MAC\Diablo II.app` (**1.14.1.68, same version**) has full `Module/Src/File.cpp` paths for 255 basenames, 244 module-unique. | hours | Every anchored range gets `Module::File`, so each FUN_ lands in a known D2MOO source file (where to look for its body) and a known module (naming prefix and HAL-vs-game boundary). This is the best-yield, lowest-risk thing the Mac build gives us: string-level, no code matching. |
| 4 | **Adopt D2MOO as the game-logic reference and naming convention.** Use `MODULE_Verb`, `D2XxxStrc` and Hungarian globals. Use its struct headers (Unit, Room/ActiveRoom, DrlgLevel, Act, Inventory, Skill, StatList…) and `statictests/*_staticchecks.cpp` offset asserts as the starting layout. Cross-check against the 1.13c-era layouts in PlugY `D2UnitStruct.h` / d2bs `D2Structs.h` / d2bsng's corrected 1.14d structs; one 1.14b-era author reports 1.14b layouts follow 1.13c, not 1.10 [C]. | ongoing | Directly answers needs (c) and (d). D2MOO also provides differential-test oracles, because each function is known to be byte-faithful to 1.10f behaviour (441 D2Common ordinals already run in-game in place of the originals). |
| 5 | **Use 1.14b-native and 1.14C tables directly, with the §4.2 deltas plus a one-line count check.** 1.14b-native: Jarcho/d2-rs `v114b.rs` (GPL-3), DiabloInterface 1.14B (MIT), SGD2FreeRes `kLod1_14B` cases (AGPL), and the 2016 Phrozen Keep "1.14b D2 Information Ptrs" thread. 1.14C: Mir `LoD 1.14C.txt` (Unlicense), SGD2MAPI, D2MOO `//1.14c:` notes. Add the DLL-era **1.07** binaries in `priv/game/1.14b/PC-100x/` as a second, 1.14d-independent ordinal bridge. | hours | The cheapest correct names. Also gives 1.14b driver patch sites for resolution and cel bounds, which the video seam needs for 800×600 and arbitrary resolutions. |

**Mac build as a *name* source: low.** Both the Mac 1.14b (in the tome) and the
Mac 1.14d builds are stripped. 1.14b has one defined symbol (`start`), uses
Blizzard's own assert macro (no `__assert_rtn`, so no `__func__` strings),
and its CodeWarrior PEF predecessor has no traceback names. jaenster's Mac
database names were propagated onto it by hand and confirm at only 33 %. The
Mac build's value is file/module attribution (#3), exact function bounds from
`__eh_frame` (8,982 FDEs), and an independent compiler's view of the same
1.14b source for hard functions. Direct Mac→Windows function matching by
(file, line) gives 205 pairs from 247 shared keys. That is weaker than d↔b,
because Mac keys are mostly assert sites that Windows compiled out, and the
two platforms use different link orders, so the pairs can't be validated by
order. Leave that to a later Ghidra/BSim pass.

**Do not use:**
- bethington/D2VersionChanger's 1.14b `Game.exe.json`: 2,633 AI-guessed names,
  215 duplicated, hubs unnamed, `GetStringByIndex` called "ValidateStringId".
  The repo also redistributes Blizzard binaries.
- mojsior/diablo-2-access "1.14b" addresses (see §3).
- D2DX on 1.14b: it refuses that version.

## 2. Version identity (what "1.14b" means)

| Build | FileVersion | TimeDateStamp | Notes |
|---|---|---|---|
| 1.14a | 1.14.0.64 | — | PlugY `VersionInfo.cpp` [C] |
| **1.14b (ours, LoD)** | **1.14.1.68** | **0x56FC78A8** (2016-03-31) | entry RVA 0x2854F2, linker 8.0 (VS2005) [V]; Classic 1.14b differs: 0x56FC78AE, entry RVA 0x28FD92 [C, SGD2MAPI] |
| 1.14c | 1.14.2.70 | — | Mir: "most stable monolithic EXE before another code refactor" |
| 1.14d (ours) | 1.14.3.71 | 2016-05-31 | "after refactoring the code" (Mir); frame-pointer codegen [V] |

D2DX's 1.14b detector checks 1.14.**3**.68, which is wrong; it should be
1.14.1.68 (also noted by the render-wrappers agent). DLL-era
`priv/game/1.14b/PC-100x/` is **1.07** (Game.exe FileVersion 1.0.7.0, 2001-05)
[V].

## 3. Source catalogue

"Maps to" columns: **a** = names for 1.14b functions, **b** = boot path /
D2Gfx table, **c** = struct layouts, **d** = game-logic reference.

### 3.1 Naming / address corpora

| Source | Licence | Version(s) | Content | Quality | a | b | c | d |
|---|---|---|---|---|---|---|---|---|
| [ThePhrozenKeep/D2MOO](https://github.com/ThePhrozenKeep/D2MOO) | MIT | **1.10f** (+53 `//1.14d:`, 19 `//1.14c:`, 159 1.13c, 67 1.00 notes) | Reimplementation of D2Common, D2Game (near-complete), D2Win/D2Gfx/D2CMP/D2Lang/D2Net/Fog (partial), Storm/D2Sound (stubs), 1.10f Game.exe launcher. **No D2Client.** ≈10.9k `//Module.0x6Fxxxxxx` address comments, 757 still `sub_`. `.def` ordinal→name for 11 DLLs; `D2CMP.1.07.debug.def` = a debug D2CMPd with Blizzard's own export names (provenance undocumented). D2.Detours per-ordinal patch tables (441/1,154 D2Common ordinals replaced). `statictests` offset asserts. Last push 2026-09-15 | High; code is 1.10f-faithful, verified against asm | ★★★ via ordinals | ★★★ slot names | ★★★ | ★★★ |
| [mir-diablo-ii-tools/Diablo-II-Address-Table](https://github.com/mir-diablo-ii-tools/Diablo-II-Address-Table) | **Unlicense** | 1.00–1.13D, **LoD 1.14C, LoD 1.14D** (no A/B by policy) | 66 entries/version (D2GFX mode/hWnd, D2GDI/DDraw display bounds, D2Client UI globals, Fog alloc, Storm archive, D2Win text) with types/comments | High; documented method per entry | ★★ (62 ported, §4) | ★★★ | — | — |
| [SGD2MAPI](https://github.com/mir-diablo-ii-tools/SlashGaming-Diablo-II-API) | AGPL-3.0+ w/ exceptions | detects Classic/LoD 1.14A–D; **1.14B table empty**; full 1.14C/1.14D | Version signatures (FileVersion, TimeDateStamp, entry RVA), address tables | High | ★ | ★★ | — | — |
| [SGD2FreeRes](https://github.com/mir-diablo-ii-tools/SlashGaming-Diablo-II-Free-Resolution) | AGPL-3.0+ w/ exceptions | README 1.09D–1.14D excl. A/B, **but source has `kLod1_14B` cases** | Resolution patch sites per driver (D2GDI `0x2C8F8F`, `0x2C9710`; D2DDraw `0x10F35E`…; D2Direct3D `0x2B62C8`; D2Glide `0x1079B0`; perspective flag `0x32C098`) | High (perspective flag [V]) | — | ★★★ | — | — |
| [Jarcho/d2-rs](https://github.com/Jarcho/d2-rs) (d2fps, d2interface) | GPL-3.0 (bin_patch Apache/MIT) | 1.00–1.14d incl. **`v114a.rs`, `v114b.rs`** | 1.14b: player `0x39EAF8`, game_type `0x398698`, client_loop_globals `0x398508`, server_update_time `0x47BD98`, in_perspective fn `0xF2770`, hwnd fn `0xF2F50`, draw_menu `0xF6F30`, weather globals, sine_table `0x3078B8`, env_array_remove `0x2BE340`; d2fps patch sites with byte signatures; Entity/Room/DyPos struct defs | High (player, game_type [V]) | ★★ | ★ | ★ | — |
| [ChaosMarc/PlugY](https://github.com/ChaosMarc/PlugY) | GPL-3.0 | 1.09b–1.13d + **1.14d** (detects 1.14a/b/c, no addresses) | `Commons/D2Funcs.h`: ≈280 function/var rows, each with **ordinal per version 1.09b…1.13d + 1.14d RVA** (121 with a 1.14d code RVA); `D2UnitStruct.h`, `d2Struct.h`, `d2constants.h` | High; maintained and used by many players | ★★★ (ordinal bridge) | — | ★★ | ★ |
| [bayaraa/d2gl](https://github.com/bayaraa/d2gl) | GPL-3.0 | 1.09d–1.13d, **1.14d** | `d2/common.cpp`: ≈110 `getProc` rows, ordinal per version + 1.14d RVA (D2Gfx draw functions, D2Win text, D2Client unit/draw, D2Common stat/state) | High | ★★ | ★★ | — | — |
| [bolrog/d2dx](https://github.com/bolrog/d2dx) | GPL-3.0 | 1.09d–1.13d, 1.14d; **rejects 1.14b** | D2Gfx/D2Win/D2Client hook RVAs for 1.14d, Glide API semantics, `D2Types.h` | Medium | ★ | ★ | ★ | — |
| d2bs ([noah-/d2bs](https://github.com/noah-/d2bs)) | none stated | 1.14d | `D2Ptrs.h` ≈240 pointers, `D2Structs.h` ≈85 structs [C] | Medium; botting-oriented | ★★ | — | ★★ | — |
| [jaenster/d2-dedicated-server](https://github.com/jaenster/d2-dedicated-server) | MIT | 1.14d Windows + **Mac 1.14d**; DLL-era 1.06b–1.13c | `docs/mac-tu-map.md` (Mac TU layout, 1,146 assert-anchored fns), `docs/mac-address-map.md` (**320 named Windows-1.14d addresses**, 33 % confirmed on Mac), `tools/re/rosetta*.py` (fingerprint + monotone + arity matching), `docs/fog-abi-1.10f.md` | High rigour; explicit about error rates | ★★ (via §4.6) | — | ★ | ★ server |
| [blizzhackers/Charon](https://github.com/blizzhackers/Charon), [ResurrectedTrader/d2bsng](https://github.com/ResurrectedTrader/d2bsng) | none / MIT | 1.14d | Charon: 68 fns + refs, `headers/ghidra/main.h` D2MOO-style types from a 1.14d Ghidra project; d2bsng: Game.exe imports by old DLL, typed with D2MOO structs + 19 corrected 1.14d structs | Medium–high, active 2026 | ★★ | — | ★★ | — |
| [Phrozen Keep "1.14b D2 Information Ptrs"](https://d2mods.info/forum/viewtopic.php?f=8&t=62845) | forum ToS | **1.14b** (2016) | Grimz automap fns (RevealAutomapRoom `0x545D0`, AutomapLayer `0x39D1EC`, GetLayer `0x21E4A0`…), thaison list incl. GetUnitStat `0x2256E0` | GetUnitStat equals our independently found `0x6256E0` [V]; rest [C] | ★★ | — | — | — |
| [Lectem/D2.Detours](https://github.com/Lectem/D2.Detours) | MIT | any | Detours launcher + per-module patch DLLs by ordinal or RVA (works on monolithic Game.exe) | High | — | — | — | test harness idea |
| [squeek502/d2info](https://github.com/squeek502/d2info), [DiabloRun/DiabloInterface](https://github.com/DiabloRun/DiabloInterface), [oskros/MF_run_counter](https://github.com/oskros/MF_run_counter) | Unlicense / **MIT** / MIT | 1.13c/d, **1.14b**, 1.14c, 1.14d | DiabloInterface `src/D2Reader/GameMemoryTableFactory.cs`: 25 data globals/version (world, game id, unit table, area, pets, inventory tab, item/affix tables, string tables, load/in-game flags) | 19/25 1.14b values verified by equal xref counts vs their 1.14d values [V]. "PlayerUnit" `0x39DEFC` = unit table `0x39DEF8`+4 (0 direct xrefs in both builds, so consistent, but a different global from d2-rs `player`). Saving/Saving2/InMenu inconsistent | ★★ | — | — | — |
| [mojsior/diablo-2-access](https://github.com/mojsior/diablo-2-access) | none stated | claims 1.14.1.68 | ≈55 IDA-named front-end/UI functions and globals, notes "1.14b struct layout matches 1.13c" | **Does not match our binary**: 1/25 function VAs are function starts in our Ghidra export, no constant delta, its IAT entries are +8 from ours [V]. Probably another 1.14.1.68 build (Classic?) | ✗ until re-matched | — | ★ (claim) | — |
| [bethington/D2VersionChanger](https://github.com/bethington/D2VersionChanger) | MIT (code); **redistributes Blizzard binaries** | 1.00–1.14d | `data/function_index/LoD/1.14b/Game.exe.json`: 14,184 functions, 2,633 "human" names, callers/callees | **Low**: AI-guessed names, 215 duplicates, hubs unnamed [V] | ✗ (boundaries only) | — | — | — |
| [bethington/re-universe](https://github.com/bethington/re-universe), [d2-ghidra-analysis](https://github.com/bethington/d2-ghidra-analysis) | MIT / none | 1.00–1.14d (BSim DB) | BSim/Postgres setup, AI per-function notes, DLL ordinal@address lists | Low–unknown; **redistributes Blizzard binaries** | avoid | — | — | — |
| [dzik87/D2GridraTools](https://github.com/dzik87/D2GridraTools) | none | 1.14d | Ghidra scripts (thiscall/custom-register fixers, exporter); no DB | Useful *technique* for D2's custom-register functions | — | — | — | — |
| [jaenster/ghidra-reconstruct](https://github.com/jaenster/ghidra-reconstruct), [jaenster/libd2](https://github.com/jaenster/libd2) | MIT / unstated | 1.14d (+Mac 1.14d) | Ghidra→recompilable C++ pipeline; Zig clean-room of map/item gen, pathing | Unknown, very new (2026) | watch | — | — | ★ |
| [Franckrst/D2Vita](https://github.com/Franckrst/D2Vita) | GPL-3.0 | 1.14d | PE loader + dynarec running the original Game.exe on Vita | Different approach; shim list may be useful | — | ★ | — | — |
| Phrozen Keep threads: [1.14a ptrs & structs](https://d2mods.info/forum/viewtopic.php?t=62816), [1.14 monolith / COMDAT folding](https://d2mods.info/forum/viewtopic.php?t=62805), [1.14D code-edit wiki](https://d2mods.info/forum/viewtopic.php?t=67628) | forum ToS (cite, don't copy) | 1.14a / 1.14d | Function pointers (self-declared unverified), offsets | Mixed | ★ | — | ★ | — |

### 3.2 Decompilation / reimplementation projects

- **No full D2 decompilation exists.**
  [galaxyhaxz/d2src](https://github.com/galaxyhaxz/d2src) (no licence,
  dormant) is only the 1.00 launcher Game.exe. D2MOO's `source/Game` is
  based on it.
- [bethington/game-exe](https://github.com/bethington/game-exe) (GPL-3)
  targets the pre-1.14 launcher and is not useful for 1.14b.
- OpenD2 and OpenDiablo2 are covered in [../opend2.md](../opend2.md) and
  [../opendiablo2-go.md](../opendiablo2-go.md).

### 3.3 Symbols

- No Blizzard PDB or debug build of D2 is publicly known. The well-known
  leaks are Diablo 1 (Mac, Japanese PSX).
- The Mac 1.14d Mach-O symbol table is imports-only
  ([jaenster/d2mac-linux](https://github.com/jaenster/d2mac-linux)) [C].
- PowerPC Mac Classic/Carbon builds (1.06b–1.13d,
  [archive.org](https://archive.org/details/Diablo_II_Mac_Files)) use numeric
  PEF exports. Whether CodeWarrior traceback names are embedded is
  **unverified**. A cheap `strings` check is worth doing if the user owns one
  (traceback tables would give real Blizzard names for DLL-era code).
- D2MOO's `D2CMP.1.07.debug.def` is the only Blizzard-named export list seen.
- Mac builds in the user's own files: see §3.6. They are stripped, but have
  full source paths.

### 3.4 Mods and wrappers with low direct value for us

- **PD2** is 1.13c with closed core DLLs. Its public parts are BH (AGPL),
  a D2GL fork and the launcher.
- **Median XL Sigma** is 1.13c and closed.
- **D2SE** is a closed launcher with cores for 1.07–1.13c.
- **Sven's Glide wrapper and nGlide** are closed and implement the Glide API
  only.
- **D2HD/D2MultiRes** are legacy and closed.
- **D2RMM** is D2R-only.

Details are in [render-wrappers.md](render-wrappers.md).

### 3.5 Diablo II: Resurrected

- D2R runs the classic simulation under a new renderer: same excel `.txt`
  formats, no balance changes (VV interviews,
  [PCGamesN](https://www.pcgamesn.com/diablo-2-resurrected/fix-diablo-2)).
- [soarqin/D2RMH](https://github.com/soarqin/D2RMH) (MIT) generates D2R maps
  by running **classic 1.11–1.13d D2Common** with the D2R seed. That is strong
  evidence DRLG is unchanged.
- D2R structs keep classic field *order* but are x64, so offsets differ.
- **Transfers to us:** data-table semantics, formulas, DRLG behaviour, and
  field order as a cross-check. **Does not transfer:** addresses, offsets,
  rendering.

### 3.6 macOS builds (orchestrator request): what they give us

**Where they are.** The user's LoD 1.14b `Installer Tome.mpq` (the same tome
our `PC\Game.exe` came from) contains:
- `MAC\Diablo II.app\Contents\MacOS\Diablo II`: i386 Mach-O, 4,213,104 B,
  sha256 `79113c95…`, `CFBundleVersion` **1.14.1.68**.
- `MAC-100\DF/RF.Diablo II`: a PowerPC PEF data fork plus resource fork from
  the legacy classic-Mac release.

Both were extracted with `tools/mpq.py` into gitignored
`build/prior-art/mac/` [V]. We do **not** need the Mac 1.14d build that
jaenster analysed: we have the Mac build of our exact version.

**[jaenster/d2-dedicated-server](https://github.com/jaenster/d2-dedicated-server)**
(MIT, active 2026-10). It runs the 1.14d server engine under Wine and natively
on Linux through the Mac 1.14d Mach-O.
- `docs/mac-tu-map.md` reconstructs the Mac 1.14d `__text` translation-unit
  layout. 237 assert-path strings anchor 1,146 of 11,977 functions. The TUs are
  contiguous (236 files, 236 runs), so a TU's core range refutes misnamed
  functions outright.
- `docs/mac-address-map.md` maps 320 Windows-1.14d addresses, **with names
  from their own Windows 1.14d Ghidra DB** (e.g.
  `D2Game::Game::Server::QSERVER_TickAllGames 0x52FC20`), to the Mac build.
  Only 33 % confirmed. The Mac DB has 11,375 hand-propagated names with "a
  meaningful error rate".
- `tools/re/rosetta*.py` match functions under three constraints at once:
  fingerprint, monotone order and `ret N` arity. That is the right recipe for
  our version map too.
- `docs/fog-abi-1.10f.md` documents the Fog ABI.

**What each property buys us** (measured on our 1.14b):

| Property | Mac 1.14b | Windows 1.14b | Use |
|---|---|---|---|
| Symbols | 1 defined (`start`), 547 total | 70 exports (BNGateway) | No names from either |
| `__func__` / `__assert_rtn` | absent (Blizzard assert macro) | — | No names |
| Source paths | 272 full (`…/Source/DiabloAll/../D2Game/Src/Game.cpp`), 255 basenames, **244 module-unique** | 278, of which 233 `.cpp` relative only (`.\GAME\Game.cpp`); 238 basenames shared with Mac | **Module attribution** for Windows TUs (string join on basename + dir hint) |
| Functions anchored to a file | 799 found by my crude PIC scan (jaenster: 1,146 on 1.14d with Ghidra) | **1,430** (1,422 single-file) | Windows can build its own TU map |
| TU contiguity | proven by jaenster (1.14d) | holds: 268 files, 289 runs; splits are headers (`CmnItems.h` ×5, `stpl.h` ×3) and a few `.cpp` (`inv.cpp` ×4, `Skills.cpp` ×3; likely COMDAT/ICF folding) | Interpolate file membership for unanchored functions between anchors |
| Function bounds | `__eh_frame`: 8,982 FDEs (exact) | Ghidra: 13,226 | Cross-check of Ghidra boundaries for hard functions |
| (file, line) keys | 877 unique (mostly assert sites) | 1,136 unique (alloc/error sites) | Mac↔Win: only 247 shared, 205 pairs, unvalidated. **Win 1.14d↔1.14b: 972 shared, 545 pairs, 100 % monotone** |
| Second compiler's view | GCC/Clang i386, PIC | MSVC 8 | Decompile the Mac twin of a hard function, then compare |

**Transfer recipe (Mac TU → Windows 1.14d → 1.14b):**
1. **File → module, string level.** For each Windows path string, join
   basename (+ directory hint) to the Mac full path to get `Module/Src/File`.
   244/255 basenames are module-unique; the 11 collisions (`game.cpp`,
   `items.cpp`, `monster.cpp`, `player.cpp`, `archive.cpp` …) resolve via
   the Windows directory prefix (`.\GAME\`, `.\UNIT\`, `.\SRC\`).
2. **Windows TU map from Windows anchors.** Same contiguity method as
   jaenster, on our 1,430 anchored functions. Core ranges label every function
   inside them.
3. **1.14d ↔ 1.14b by (file, line)** (§4.6), then VT/BSim. Names keyed to
   Windows 1.14d (jaenster's 320, d2bs, PlugY…) land on 1.14b, and the TU map
   then refutes inconsistent ones (a name whose D2MOO source file disagrees
   with its TU).
4. **Mac → Windows function matching** (optional, later): Ghidra on the Mac
   1.14b build, then BSim against Windows 1.14b restricted to the same TU.
   The TU restriction cuts the candidate set from 13k to ≈10–100 per file.
   Use it for hard functions where the GCC output decompiles more readably.
   It is not a naming source.

**Coordination.** Two in-flight tools belong to other agents, and my results
should feed them rather than duplicate them:
- `tools/recomp/mac_twin.py` (+ `docs/reversing/MAC_TWIN.md`) implements
  steps 1–2 and 4 properly in Ghidra, from `priv/game/1.14b/MAC/`. My crude
  PIC-scan numbers above are an independent lower bound for it to beat.
- `tools/recomp/version_match.py` has no (file, line) layer. §4.6 shows that
  layer is the strongest cross-codegen signal between 1.14d and 1.14b (see
  PROPOSALS in the report).

**PowerPC PEF (`MAC-100`).** 3 sections, 707 imports, 0 exports, no
CodeWarrior traceback names (5 length-prefixed strings in code, all UI text),
212 `.cpp` basename strings. **Low value**; skip.

## 4. Porting names onto 1.14b: method and evidence

All prototypes are stdlib Python over the two PE files plus our Ghidra
function list (`build/ghidra/game114b_meta.json`). They are throwaway and
kept under gitignored `build/prior-art/`. A tracked tool is proposed in the
final report. Inputs: `priv/game/1.14b/PC/Game.exe` and
`priv/game/1.14d/Game.exe` (sha256 `631066c1…`).

**4.1 Byte signatures do not port 1.14d → 1.14b.** Signatures were the
first 48 bytes, with relocations masked and rel32 call/jmp operands masked.
Only 4/25 of Mir's 1.14D functions found a unique match. The cause is
codegen, not code: `55 8B EC` occurs 475× in 1.14b and 9,040× in 1.14d.
1.14d was built with frame pointers (`/Oy-`).

**4.2 1.14C ≈ 1.14b with piecewise deltas [V].** For each Mir 1.14C entry,
the candidate set is 1.14C + {0, 0x410} for code and + {0x1000, 0x10B8} for
data. The candidate is accepted only if exactly one delta gives a 1.14b
direct-caller count (code) or absolute-xref count (data) within 5 % of the
1.14d count for the same name. Result: **62/66 resolved**.
- The 4 unresolved are tie or tolerance cases: CloseCelFile, DrawRectangle,
  GetUnicodeTextDrawWidth, IsGameMenuOpen.
- The region rule gives DrawRectangle = `0x4F3910` (27 vs 25 callers), but it
  stays unverified.

Independent confirmations of resolved entries against facts BOOT.md
established from code reading:
- `0x7C11C0/0x7C11C4` (BitBlockWidth/Height) = BOOT §3.1 "resolution →
  0x7C11C0/0x7C11C4".
- `0x9821A8` (GDI CelDisplayLeft) sits next to the HBITMAP at `0x9821A4`.
- `0x515407` (D2Win LoadMpq) = BOOT stage 15's archive opener.
- `0x7C0D38..44` (VideoMode/IsWindowed/Resolution/hWnd) sit directly before
  the driver-table pointer `0x7C0D48`.
- d2-rs's independent 1.14b `game_type 0x398698` matches.

Mir's 1.14C `LoadMpq` (`0x514FF7`) is a call instruction in 1.14b. Under the
+0x410 rule it points to the true function, which suggests Mir's value is an
interior address.

**4.3 Data globals 1.14d → 1.14b by xref fingerprint.** For each address,
take the vector of absolute-reference counts at offsets −32…+32 step 4, then
find the unique identical vector in 1.14b `.rdata/.data`. Result: **27/41
unique hits, all agreeing with 4.2**. Failures are the very hot globals
(300+ refs), whose counts differ by a few between builds.

**4.4 Functions 1.14d → 1.14b by caller count in an anchored window.**
Estimate the 1.14b position from the nearest verified anchor delta. Accept
the unique function start within ±0x1000 whose caller count is within 5 %,
with a tie-break on distance.
- D2GL: 16/42.
- PlugY: 42/121.
- All 4 non-anchor D2GL results that overlap Mir agreed with 4.2.

The same idea globally finds the stat hubs:
- `GetUnitStat` 1.14d `0x625480` (972 callers) → 1.14b **`0x6256E0`** (972,
  unique in D2Common range).
- `GetUnitState` 1.14d `0x639DF0` (253) → **`0x63AF30`** (253).

This is a feasibility proof, not the production method. Use Ghidra Version
Tracking with these anchors as accepted matches, then the
"Combined Function and Data Reference" and "Function Reference" correlators,
or BSim on P-code. Both are robust to the frame-pointer change.

**4.5 Getting from D2MOO 1.10f names to 1.14b.** The chain is:
1.14b function → (VT) 1.14d RVA → PlugY/D2GL row → 1.13c/1.13d ordinal and
1.10f ordinal (same row) → D2MOO `.def` (1.10f ordinal → name) → D2MOO
source (C body, struct types).
- This works for exported ordinals: D2Common ≈1,300, D2Gfx 85, D2Win 211,
  Fog 267, Storm 380 in 1.10f.
- Non-exported internals need call-graph propagation from those anchors, or
  string/`__FILE__` anchors. Exact referenced-string sets alone give 276
  unique 1.14d↔1.14b function pairs.

**4.6 `__FILE__`/`__LINE__` anchors 1.14d ↔ 1.14b (best seed) [V].** Every
code reference to a source-path string whose operand is `push offset path`
is paired with the adjacent `push imm` (the `__LINE__` argument). The key is
(basename, line).
- Keys unique to one function: 1.14d 1,143, 1.14b 1,136, **shared 972**.
- Voting gives **545 one-to-one function pairs** (30 ties dropped; 160 pairs
  backed by ≥2 agreeing keys).
- Validation: **the pairs form a 100 % monotone chain** (545/545 in the same
  relative order in both builds, and random errors would break order), and
  507/545 agree on direct-caller count (±10 %).
- Deltas cluster at −3, −4, −5 and +1, +2 pages, matching the recompiled
  layout.
- Output: `build/prior-art/fl_pairs_d_b.tsv` (`va_114d va_114b n_keys
  n_votes`). It's the recommended seed set for the `build/version_map/` work.
- Those pairs sit in allocation-heavy code (D2Game/D2Common/D2Client/Fog). The
  leaf getters of §4.2 come from the other methods, so the two sets
  complement each other.

## 5. D2Gfx driver table (need b): what the corpus adds to BOOT.md §3.1

D2MOO's `D2GraphicsInterfaceStrc` (1.10f; MIT) has 54 `__fastcall` slots, the
same count as our GDI table at `0x747E00`.
- Slot names are listed in TL;DR item 5 and in full in
  [render-wrappers.md](render-wrappers.md) /
  `metadata/prior-art/d2gfx_slots_community.toml`.
- They match BOOT's verified roles: 0/1 probe/init → Detect/Init,
  2 Close, 3 CreateSurface (hwnd + resolution), 4 CloseSurface,
  6/7/8 StartDraw/EndDraw/Blit (= the "6 → 7 → 8 per frame" present
  sequence), 9 ChangeRes, 12 SetOption, 20 GetDimensions, 22 SetGamma,
  28 SetPalette, 50 OutputString (`DrawTextA`).
- **Discrepancy to resolve:** D2MOO calls slot 13 `PlayCutscene`, 14
  `OpenSmackCutscene` and 15 `CheckCutScene`. BOOT reads 13 as "cutscenes
  supported?", which GDI implements as `return 0`, and 14 as "play cutscene
  (path)". The likely explanation is a 1.10f→1.14 semantic shift for Bink, or
  D2MOO naming by caller context. Check the 1.14b slot-13/14 callers at
  `0x4F3340/0x4F3370`.

D2MOO's init sequence (`D2GFX_Initialize`) runs `SetOption(8, bWindowed)` →
`Detect(hInst)` → `Init(&settings, &helpers)`. `helpers` is a table of 7
function pointers (FillYBufferTable, DrawVisTile, ?, FloorTileDraw,
TileDrawLit, DrawBlendedVisTile, DrawRoofTile). That is consistent with
BOOT's "slot 12, slot 0, slot 1". The callback table BOOT saw at
`[0x7C11D4]` is likely this helpers struct [I].

Settings struct: {bPerspectiveEnabled, bPerspectiveCapable, bLowQuality,
nGamma, bVSync, bBlendedShadows} [C].

DisplayType enum: 0 none, 1 GDI, 2 software, 3 DDraw, 4 Glide, 5 OpenGL,
6 D3D, 7 Rave [C]. This matches BOOT's mode→table map (1 GDI, 3 DDraw,
4 Glide, 6 D3D, 5 compiled out).

## 6. Struct layouts (need c)

| Source | Version | Coverage | Licence |
|---|---|---|---|
| D2MOO `source/*/include` + `statictests` | 1.10f | Unit (+Player/Monster/Item/Object/Missile data), Room/ActiveRoom, DrlgLevel/DrlgRoom, Act, Inventory, Skill/SkillList, StatList, Path, Game, Client, data-table records (`D2DataTablesStrc`) with offsets and static asserts | MIT |
| PlugY `Commons/D2UnitStruct.h`, `d2Struct.h`, `d2BinFile.h` | 1.09–1.14d (version-switched) | Unit, Inventory, stats, `.bin` record layouts | GPL-3 |
| d2bs `D2Structs.h`; D2DX `D2Types.h`; D2RMH `d2mapapi/d2structs.h` | 1.13c/d, 1.14d | UnitAny, Path, Room1/Room2, Level, Act, Inventory | none / GPL-3 / MIT |
| d2-rs `d2interface` | 1.00–1.14d incl. 1.14a/b | Entity, Room, DyPos/StaticPos, client loop globals, env effects | GPL-3 |

Claim to verify early: "1.14b struct layout matches 1.13c, not 1.10"
(diablo-2-access [C]). The 1.11+ additions are plausibly the reason (Uber
content, ladder runewords; D2MOO notes `ItemMods` property table "1.10: 36
entries, 1.11–1.14: 37"). Prefer the 1.13c-era layouts and use D2MOO for
semantics and naming.

## 7. Game-logic reference (need d)

- **D2MOO is the only body-level reference**: D2Common and D2Game in C++ at
  1.10f.
- Known 1.10f→1.14 differences to expect:
  - 1.11 Uber Tristram / Pandemonium content. D2MOO already has `1.14d:`
    addresses for AITHINK_Fn145_UberBaal `0x5FD200`, QUESTSFX_UberPrimeEvil
    `0x5E0070`, ACT1Q4 portals `0x594270/0x594280`, DRLGOUTPLACE_LinkAct5Ubers
    `0x677030`.
  - 1.13 respec.
  - 1.14 save migration.
- jaenster/libd2 (map/item gen, 1.14d) and D2RMH (classic D2Common DRLG with
  D2R seeds) are independent cross-checks for DRLG.

## 8. Legal / hygiene notes

- **Safe to record in tracked files:** facts (addresses, names, ordinals,
  offsets) with attribution. Mir's table is Unlicense, D2MOO and D2.Detours
  are MIT, d2info is Unlicense.
- **GPL/AGPL sources** (PlugY, D2GL, D2DX, d2-rs, SGD2*): facts only, never
  code or header text.
- **Avoid entirely:** repos that redistribute Blizzard binaries
  (bethington/D2VersionChanger, re-universe). Do not clone them. The one
  metadata JSON fetched for this quality check lives only under gitignored
  `reference/`.
- **Mac binaries:** they were extracted from the user's own tome into
  gitignored `build/prior-art/mac/`. Never move them to tracked paths; if
  they're needed long-term, `priv/game/1.14b/MAC/` is the right home. Only
  counts and addresses derived from them appear here.
- **d2bs:** no licence stated, so treat it as all-rights-reserved and use
  facts only.

## 9. Reproduce

The clones and downloads are in `reference/prior-art/`. The prototype scripts
in `build/prior-art/` are `sigport.py`, `stranchor.py`, `dataport.py`,
`fnport.py` and `mir_to_114b.py`. Each docstring states its inputs.

```sh
G=priv/game; M=build/ghidra/game114b_meta.json; P=build/prior-art
python3 -I $P/mir_to_114b.py $G/1.14d/Game.exe $G/1.14b/PC/Game.exe \
  "reference/prior-art/Diablo-II-Address-Table/LoD 1.14C.txt" \
  "reference/prior-art/Diablo-II-Address-Table/LoD 1.14D.txt"   # 62/66 resolved
python3 -I $P/dataport.py $G/1.14d/Game.exe $G/1.14b/PC/Game.exe \
  "reference/prior-art/Diablo-II-Address-Table/LoD 1.14D.txt"   # 27/41 unique
python3 -I $P/fnport.py $G/1.14d/Game.exe $G/1.14b/PC/Game.exe $M \
  $P/anchors_d_b.tsv $P/plugy_114d_funcs.tsv                    # 42/121
python3 -I $P/flmatch.py $G/1.14d/Game.exe $G/1.14b/PC/Game.exe $M \
  $P/fl_pairs_d_b.tsv                                           # 545 pairs
python3 -I $P/fileline.py $G/1.14b/PC/Game.exe $M               # 1,430 anchored fns
# Mac 1.14b, extracted from the user's own LoD 1.14b tome:
T=".../Diablo.II.Lord.Of.Destruction.v1.14b/Installer Tome.mpq"
python3 tools/mpq.py extract "$T" 'MAC\Diablo II.app\Contents\MacOS\Diablo II' \
  build/prior-art/mac/DiabloII_macho_114b
python3 -I $P/macho_fl.py build/prior-art/mac/DiabloII_macho_114b $P/mac_keys.tsv
```
