# OpenD2 — Research Notes

Study of [eezstreet/OpenD2](https://github.com/eezstreet/OpenD2) (cloned to `reference/OpenD2`,
shallow clone, HEAD `0578244`).

## 1. Project meta

| Item | Value |
|---|---|
| License | **GPL-3.0** (`LICENSE`, full text; README: "open-source Diablo 2, under the GNU General Public License") |
| Created | 2017-08-20 |
| Last commit | **2021-05-30** ("Try to load level from LvlPrest.bin if the DRLGType is 2 (not working)") — dormant ~5 years |
| Activity | 214 commits total (GitHub API), 605 stars, 88 forks, 18 open issues |
| Language | **C++** (`CMAKE_CXX_STANDARD 14` on Windows, `11` elsewhere — inconsistent). *Not C.* |
| Own-code LOC | ~30,400: `Engine/` 14.2k, `Shared/` 7.4k, `Modcode/` 6.7k, vendored pkware/huffman/adpcm 2.1k. The repo-wide 93k figure is inflated by a vendored copy of the SDL2 headers under `Libraries/sdl/`. |

GPL-3 is a hard compatibility problem for shipping on the App Store (Apple's terms are widely
read as incompatible with GPLv3); fine as a read-only reference.

## 2. Architecture — clean-room reimplementation, Quake-style engine + modules

OpenD2 is a **from-scratch reimplementation** (not a wrapper/hook of the original DLLs). It is
organized to mirror the original D2 module layout:

| Original DLL | OpenD2 counterpart | Notes |
|---|---|---|
| game.exe (core) | `game` executable, `Engine/` (`diablo2.cpp` main loop) | Window, filesystem, MPQ, memory, logging, network, sound, renderer |
| Storm (SNDFILE/file/hash) | `Engine/MPQ.cpp`, `Engine/FileSystem*.cpp`, `Libraries/pkware`, `Libraries/huffman` | Own MPQ reader, own hash table, PKWARE explode decompressor |
| Fog (D2 graphics/utils) | `Engine/Renderer_GL.cpp`, `Engine/GraphicsManager.cpp` | OpenGL 3.3 core, GLEW |
| D2Win (UI) | `Modcode/Client/UI/` (Menus/Panels/Widgets) | Most complete gameplay-adjacent part |
| D2Lang (text/fonts) | `Engine/TBL_Font.cpp`, `TBL_Text.cpp`, `Engine/INI.cpp` | TBL string tables |
| D2Common | `Modcode/Common/` → built as shared lib `D2Common` | DRLG, data tables, math, tile cache — mostly skeletons |
| D2Game (server) | `Modcode/Server/` → shared lib `D2Server` | 87 lines; `RunFrame` is empty |
| D2Client | `Modcode/Client/` → shared lib `D2Client` | 444 lines + packets + UI |
| D2CMP (cell/anim) | `Engine/DC6.cpp`, `DCC.cpp`, `COF.cpp`, `DT1.cpp`, `DS1.cpp` | Format loaders |
| D2Net / Bnet | `Engine/Network.cpp` (SDL2_net TCP) + `Shared/D2Packets.*` | TCP/IP client only, no Battle.net (explicit non-goal) |
| Bink/Smacker video | — | **Absent by design** (README: will not support cinematics) |

Module coupling is a Quake-style vtable: the engine passes a `D2ModuleImportStrc` (renderer,
filesystem, etc. — `Shared/D2Shared.hpp` ~line 830) into a module's `D2ModuleExportStrc*
ModuleAPI(...)` export. Modules are built as **shared libraries loaded at runtime** via
`LoadLibrary` / `dlopen` (`Engine/Platform_Windows.cpp`, `Engine/Platform_Linux.cpp` ~line 229).

### What it requires from the user
- A **legit Diablo II install's MPQs** (`+basepath=`): `d2data.mpq`, `d2char.mpq`, `d2sfx.mpq`,
  `d2speech.mpq`, `d2music.mpq`, `d2video.mpq`, `d2delta.mpq`, `d2kfixup.mpq`, `d2exp.mpq`,
  `d2XVideo.mpq` (`Engine/FileSystem_MPQ.cpp`). Targets **patch 1.10** data.
- **Original DLLs are NOT required** — everything is reimplemented.
- Quirk: to actually play you must host a TCP/IP game in the vanilla 1.10 client and join from
  OpenD2, because there is no server side yet.

## 3. Build system & dependencies

- CMake ≥ 3.4, pure `file(GLOB_RECURSE)` source lists. Three targets: `game` (exe),
  `D2Common`/`D2Server`/`D2Client` (SHARED libs); toggles `BUILD_GAME/D2CLIENT/D2SERVER`.
- Windows: vendored SDL2 import libs (`Libraries/sdl/x86|x64`), vendored GLEW + GLM, links
  `dbghelp.lib psapi.lib`, `/SUBSYSTEM:WINDOWS`. No DirectX anywhere (grep for d3d/dinput/directx
  is empty) — rendering is GL even on Windows.
- Linux/macOS: system `find_package(SDL2, GLEW, GLM)`, links `m dl`. **Bug for us: non-Windows
  branch hardcodes `set(CMAKE_CXX_COMPILER g++)`** (`CMakeLists.txt:17`).
- Renderer: **OpenGL 3.3 core** (`#version 330 core` inline shaders in `Engine/Renderer_GL.cpp:1262+`),
  GLEW-loaded. SDL2 for window/input/audio; SDL2_mixer for sound; SDL2_net for TCP.
- Vendored mini-libs: pkware `explode.c` (inflate PKWARE sectors), huffman, ADPCM. No zlib/bzip2.

## 4. Subsystem status

Legend: ✅ implemented · 🟡 partial · 🟠 stub · ❌ absent

| Subsystem | Status | Evidence |
|---|---|---|
| MPQ archive reading | 🟡 | `Engine/MPQ.cpp` (827 L): hash tables, sector reads, EXE-key decryption; **PKWARE decompression only** (`MPQ.cpp:637` maps a single compression method) — no zlib/bzip2 sectors |
| Virtual filesystem / search paths | ✅ | `Engine/FileSystem.cpp` (647 L), `FileSystem_MPQ.cpp` (paths, mod overwrite dir) |
| D2 file formats (DC6/DCC/DS1/DT1/COF/palette) | 🟡 | `Engine/DC6.cpp` 350 L, `DCC.cpp` 1704 L, `DT1.cpp` 311 L, `DS1.cpp` 606 L, `COF.cpp` 200 L (parse-only; anim blending incomplete) |
| Graphics / rendering | 🟡 | `Engine/Renderer_GL.cpp` 1474 L, `GraphicsManager.cpp` 1230 L; 2D sprites + rects with GL 3.3 shaders; enough for menus, no isometric world rendering of a real level |
| Video playback (Bink/Smacker) | ❌ | No `bink`/`smk` references; README explicitly excludes cinematics |
| Audio | 🟡 | `Engine/Audio_SDL.cpp` via SDL2_mixer: WAV chunks + music, volume, pause; no 3D/panning, no speech pipeline |
| Input | ✅ | `Engine/Input.cpp` (169 L) + SDL events; widgets handle clicks/drag/scroll |
| Window / platform | ✅ | `Engine/Window.cpp`, `Platform_Windows.cpp`, `Platform_Linux.cpp` (paths, sysinfo, module load) |
| UI / menus | 🟡 (best part) | `Modcode/Client/UI/`: Main, Trademark, TCPIP, OtherMultiplayer, CharSelect, CharCreate, Loading, Ingame menus; Panels; Widgets (Button, Checkbox, Scrollbar, SlideControl, TextEntry). README: "Most of the main menu works" |
| Data tables (.txt → .bin) | 🟠 | `Modcode/Common/DataTables.cpp`: `BIN_Compile()` is **empty**; `BIN_Read()` consumes pre-compiled `.bin` from MPQs; ~125 L total |
| Core game logic (items/monsters/skills/quests) | ❌ | Struct definitions only in `Shared/D2DataTables.hpp` / `D2Common_DataTables.hpp`; `Modcode/Server/D2Server.cpp` `RunFrame` empty; no AI, no combat, no inventory code |
| DRLG (map generation) | 🟠 | `Modcode/Common/DRLG_Main.cpp`: maze & outdoors cases empty; preset path loads a DS1 — **last commit says "(not working)"**; `DRLG_DS1.cpp` 40 L; `TileCache.cpp`/`Random.cpp` 0 L |
| Save games (.d2s) | 🟠 | `D2SaveHeader` struct + char-select header reading (`Modcode/Client/UI/Widgets/CharSelectSave.cpp`); full save parse/write absent |
| Multiplayer | 🟡 | `Engine/Network.cpp` (689 L, SDL2_net TCP server+client sockets), `Shared/D2Packets.*`, `Modcode/Client/D2Client_Packets.cpp` (243 L); README: connects, then "stalls on loading"; no server logic, no Battle.net |

## 5. Portability to macOS / iOS

**macOS — low effort.** Everything is already POSIX-ish: CMake, SDL2/GLEW/GLM via Homebrew,
`Platform_Linux.cpp` mostly reusable, `dlopen` legal, GL 3.3 core supported. Work: fix the
hardcoded `g++` compiler setting, add a `Platform_macOS.cpp` for homepath (`~/Library/Application
Support`), source-compile the vendored mini-libs.

**iOS blockers, ranked by effort:**

1. **No game to port.** The core game logic, DRLG, and server simply do not exist — this dwarfs
   every platform issue and is years of work by itself (not a port problem, but disqualifying
   for "playable port from this base").
2. **Runtime `dlopen` module loading** (`Platform_Linux.cpp:229`): iOS forbids loading code
   outside the signed bundle; the module split must be collapsed into a static monolith.
   *Mitigated:* the `D2ModuleImportStrc` vtable makes static linking trivial — small effort.
3. **OpenGL 3.3 core renderer:** iOS has only OpenGL ES 3.x (deprecated) / Metal. All
   `#version 330 core` shaders and GLEW must be swapped for a GLES3 (moderate) or Metal
   (large) backend. Renderer is behind an `IRenderer` interface (`Shared/D2Shared.hpp`), which helps.
4. **GLFW/GLUT/GLEW assumptions:** GLEW doesn't work on ES; SDL2 has an official iOS port, but
   SDL2_mixer/SDL2_net must be built as frameworks. Small-moderate.
5. **Windows-era assumptions:** `MAX_PATH`-style fixed buffers, `My Documents` homepath default,
   `dbghelp/psapi` (Windows-only, already excluded). Small.
6. **MPQ/data logistics:** app must ship/obtain the user's MPQs (App-Store distribution is
   practically impossible anyway given GPL + Blizzard IP; sideloading/TestFlight only).

## 6. Verdict

**Score: 2/5 as a base for a native macOS/iOS D2 port** (4/5 as a *reference* for file formats
and engine/module decomposition).

OpenD2 is a clean-room C++ reimplementation, not a decompilation/recompilation — it shares no
code approach with a static-recomp project and never recovered the original game logic. Its
value to d2-recomp is as reading material: the MPQ reader, DC6/DCC/DS1/DT1/COF loaders, palette
handling, and the engine/module vtable design are compact and understandable. It cannot serve as
the executable skeleton of a playable port.

**Five biggest gaps:**

1. No gameplay logic at all — no items, monsters, skills, quests, AI, or combat; server frame
   loop is empty.
2. DRLG non-functional (maze/outdoor unimplemented, preset-DS1 path flagged "not working" in the
   final commit) — no playable maps even outdoors of combat.
3. No authoritative server; multiplayer depends on the vanilla 1.10 client hosting.
4. Desktop-only GL 3.3-core renderer; no GLES/Metal path for iOS.
5. Data pipeline depends on original `.bin` tables plus original MPQs, and the `.txt→.bin`
   compiler (`BIN_Compile`) was never written.

---

*All facts above verified against the clone at `reference/OpenD2` (HEAD `0578244`, 2021-05-30)
and the GitHub REST API on 2026-10-06.*
