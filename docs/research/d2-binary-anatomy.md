# Diablo II Binary Anatomy — Stock 1.13d LoD Install (Recomp Research)

Scope: what ships in a stock Diablo II: Lord of Destruction install at patch 1.13d (2011-10-27), what each
binary does, how modules depend on each other, embedded third-party tech, version landscape, engine data
flow, and DRM/anti-debug posture. Facts and offsets only; no copyrighted bytes or code reproduced.

## 1. File inventory (1.13d LoD, Windows x86)

Sizes are approximate, from a 1.13d-based install listing ([d2.lc index](https://d2.lc/); files dated 2019-07-11
are stock Blizzard binaries). Historical exact byte sizes for D2Client/D2Common/D2Game across 1.07–1.11b are
tabulated in the Phrozen Keep [code-editing tutorial](https://d2mods.info/resources/diablo_ii_code_editing%20v2.01.htm)
(e.g. D2Client 1.09 = 1,138,745 B; D2Common 1.09 = 692,281 B; D2Game 1.09 = 1,028,151 B).

"Recompile?" = contains game logic that must be statically recompiled; "Reimplement" = OS/hardware abstraction
that can be replaced natively.

| File | ≈Size | Responsibility | Recompile / reimplement |
|---|---|---|---|
| `Diablo II.exe` | 36 KB | Thin launcher stub; starts Game.exe, passes command-line args | Reimplement (trivial) |
| `Game.exe` | ~60 KB | Orchestrator only: loads all D2 DLLs dynamically (ordinal `GetProcAddress`), owns window/message pump and the top-level menu→game flow. No game logic | Reimplement (startup/loop host) |
| `Storm.dll` | 364 KB | Blizzard's shared stdlib: MPQ archive IO + compression/crypto (`SFileOpenArchive` ord 266, `SFileCloseArchive` ord 252), input manager, OS/CRT shims | Reimplement (MPQ format documented) |
| `Fog.dll` | 208 KB | OS-abstraction layer (Win/Mac portability): memory manager, file-system layer, networking layer, error/assert handling | Reimplement |
| `D2Client.dll` | 1.0 MB | **Client-side game logic**: input→actions, client world mirror, overhead/UI glue, automap | Recompile |
| `D2Game.dll` | 1.1 MB | **Game server simulation**: monsters/AI, drops, quests, pathing, party/PvP authority | Recompile |
| `D2Common.dll` | 688 KB | Shared client+server engine core: units, stats, skills, levels, items; excel/txt→bin data tables (`sgptDataTables`); exports ~thousands of ordinals (10xxx) | Recompile |
| `D2CMP.dll` | 160 KB | Sprite/tile engine: DC6/DCC/DT1 decode, palettes, render-list encoding (`InitCellFile`) | Recompile (formats documented) |
| `D2Lang.dll` | 76 KB | Localization: `.tbl` string tables, `GetLocaleText` | Reimplement interface; reuse data |
| `D2Net.dll` | 48 KB | Thin packet layer over Fog (`SendPacket`/recv; RVA 0x6F20/0x6020 in 1.13d) | Reimplement |
| `D2Sound.dll` | 96 KB | Sound driver wrapping **DirectSound** (no Miles/mss32 — see §3) | Reimplement |
| `D2GFX.dll` | 76 KB | Display abstraction; selects/loads the backend DLL below | Reimplement |
| `D2GDI.dll` | 52 KB | Video backend: Win32 GDI | Reimplement |
| `D2DDraw.dll` | 68 KB | Video backend: DirectDraw | Reimplement |
| `D2Direct3D.dll` | 108 KB | Video backend: Direct3D | Reimplement |
| `D2Glide.dll` | 96 KB | Video backend: 3dfx Glide API | Reimplement |
| `D2Win.dll` | 144 KB | UI widget toolkit, font/text drawing, MPQ mount helper (`InitMPQ` RVA 0x7E50), screenshots | Mostly reimplement; UI data formats matter |
| `D2CMP/…` siblings: `D2Launch.dll` 164 KB (main-menu flow), `D2Multi.dll` 124 KB (Battle.net lobby UI), `D2MCPClient.dll` 48 KB (realm chat/game-list protocol), `BNClient.dll` 136 KB (realm login/CD-key handling) | | Battle.net front-end stack | Reimplement only if B.net compat wanted |
| `D2VidTst.exe` | 176 KB | Video-mode test utility; writes the backend choice | Drop |
| `BinkW32.dll` | 196 KB | RAD Game Tools **Bink** codec for `.bik` cinematics | Third-party; replace decoder |
| `SmackW32.dll` | 93 KB | RAD Game Tools **Smacker** codec (legacy; still loaded at runtime) | Third-party; replace decoder |
| `ijl11.dll` | 176 KB | **Intel JPEG Library 1.1** — JPEG screenshot encoding | Third-party; trivially replaced |

Corrections to the task's assumed list: stock 1.13d ships `ijl11.dll`, **not** `ijl15.dll` (common confusion;
see [Necrolis' module rundown](https://d2mods.info/forum/viewtopic.php?t=65317) and the d2.lc listing), and there
is **no `D2Video.dll`** — video is `D2GFX` + the four backends above. A non-public `D2OpenGL.dll` backend existed
internally. `D2Server.dll` shipped accidentally only with v1.00 (ran the realm server with D2Game).

### MPQ archives (verified list)

Classic disc data: `d2data.mpq` (core data), `d2char.mpq` (character/animation), `d2sfx.mpq` (SFX),
`d2music.mpq` (music, Play CD), `d2video.mpq` (cinematics, Play CD), `d2speech.mpq` (voice acting, Play CD).
LoD adds: `d2exp.mpq` (expansion core), `d2xmusic.mpq`, `d2xtalk.mpq` (expansion speech), `d2xvideo.mpq`.
Updates: `patch_d2.mpq` (~30 MB at 1.13d). This matches the community-canonical load list
([OpenDiablo2 config](https://github.com/OpenDiablo2/OpenDiablo2/issues/170)). Note the expansion speech archive
is `d2xtalk.mpq`, not "d2xspeech.mpq". Mac renames: `Diablo II Music`, `Diablo II Expansion Music`, etc.
([PCGamingWiki](https://www.pcgamingwiki.com/wiki/Diablo_II)).

## 2. Module dependency / import graph

- `Diablo II.exe` → `Game.exe`.
- `Game.exe` → LoadLibrary's: Storm, Fog, D2GFX, D2Sound, D2Win, D2Lang, D2CMP, D2Client, D2Game, D2Net,
  D2Launch, D2Multi (D2Server in 1.00). Resolution is ordinal-based (e.g. Fog 10111/10096, D2GFX 10025,
  D2Sound 10022) — reconstructed in [bethington/game-exe](https://github.com/bethington/game-exe).
- `D2Client.dll` → D2Common, D2GFX, D2Win, D2Lang, D2CMP, D2Net, Storm, Fog.
- `D2Game.dll` → D2Common, D2Net, Storm, Fog (no D2Win/D2Client).
- `D2Common.dll` → Storm/Fog only (file IO, memory); the clean recomp boundary.
- `D2GFX.dll` → selected video backend; backends → Win32 GDI / DirectDraw / Direct3D / Glide.
- `D2Sound.dll` → DirectSound (`dsound.dll`); `D2Win` → GDI; `Storm` → user32/kernel32 (input, memory).
- `D2Multi`/`BNClient`/`D2MCPClient` → Winsock (Battle.net/MCP protocols); `D2Net`/Fog carry TCP/IP games.
Cross-DLL calls are overwhelmingly **exports-by-ordinal with `__stdcall`/`__fastcall` signatures** (see the
[1.13d signature dump](https://mail.d2mods.info/forum/viewtopic.php?t=69575)); internal helpers are static.

Typical preferred load addresses (from the 1.07–1.11b table and 1.13d pointer lists): D2Client 0x6FAA0000–
0x6FB00000, D2Common 0x6FD40000/0x6FD80000, D2Game 0x6FC20000/0x6FC50000 — i.e. all DLLs live in 0x6F800000+
shared-image territory; 1.13d offsets are commonly quoted as RVA + 0x6FB00000 (D2Client).

## 3. Embedded third-party technology (verified)

| Tech | Vendor | Use in D2 | Evidence |
|---|---|---|---|
| Bink Video | RAD Game Tools | LoD-era cinematics (`.bik` in d2video/d2xvideo) | `binkw32.dll` in every install; [RAD DLL census](https://www.vogons.org/viewtopic.php?t=11330) |
| Smacker | RAD Game Tools | Legacy codec; `smackw32.dll` still mapped at runtime (base 0x10000000, ~0x1A000) | runtime module dump in [Phrozen Keep thread](https://d2mods.info/forum/viewtopic.php?t=61158) |
| Intel JPEG Library | Intel (`ijl11.dll` v1.1) | JPEG screenshots | Necrolis post; Intel IJL is long-discontinued ([Intel Community](https://community.intel.com/t5/Intel-Integrated-Performance/Intel-JPEG-Library/m-p/825831)) |
| Miles Sound System | RAD Game Tools | **Not used.** No `mss32.dll` ships; D2Sound is Blizzard's own DirectSound wrapper | d2.lc listing; Necrolis: "D2Sound = the sound driver" |
| Storm MPQ/crypto | Blizzard | MPQ v1 archives: hash tables, encrypted tables, zlib/PKWARE-implode compression; MPQ API ordinals (SFileOpenArchive=266) | [mir 1.13D export table](https://github.com/mir-diablo-ii-tools/Diablo-II-Address-Table/blob/master/1.13D.txt); format docs via StormLib |

## 4. Version landscape 1.00 → 1.14d

- 1.00 (2000): classic; `D2Server.dll` accidentally shipped. 1.07 (2001): LoD base (`d2exp.mpq`).
- 1.08–1.09d (2001): balance/bugfix era. 1.10 (2003): big rebalance, world events. 1.11/1.11b (2005).
- 1.12 (2008): **official no-CD** — with all MPQs copied to disk, the game no longer requires the CD
  ([patch notes](https://diablo2.diablowiki.net/Patch_notes_v1.01-1.13c)).
- 1.13c (2010-03-23): respec feature, drop/balance changes. 1.13d (2011-10-27): minor client/bug fixes, chat
  options ([Basin Wiki](http://www.theamazonbasin.com/wiki/index.php/Patch)); **last DLL-based build**.
- 1.14a–d (2016-03…06): new digital installer, Win7+/macOS support, save migration on first run; **all game
  DLL code statically linked into a monolithic Game.exe** — "In 1.14x all the dll's got statically compiled into
  game.exe to produce a monolith binary" ([Necrolis](https://d2mods.info/forum/viewtopic.php?t=65317));
  "modify game.exe in place… like a monolithic DLL" ([devurandom](https://d2mods.info/forum/viewtopic.php?t=62805)).
  1.14d added the Blizzard Error crash handler. Pre-1.14 pointers (0x6Fxxxxxx DLL bases) became Game.exe RVAs
  (0x004xxxxx) in updated pointer lists ([d2bs D2Ptrs.h](https://github.com/bisko/d2bs/blob/master/D2Ptrs.h)).
- Community consensus: **1.13c/1.13d are the best-documented versions** for modding/reversing — dedicated
  1.13d signature dumps ([Phrozen Keep](https://mail.d2mods.info/forum/viewtopic.php?t=69575)), 1.13D export
  tables (mir-diablo-ii-tools), 1.11b/1.13d-supporting mods (D2Ex2), and maphacks targeting 1.13c/d. "Having an
  offset for 1.13d makes it very easy to find the corresponding offset in 1.13c" (ssjkakaroto).
- **Recommendation: target 1.13d.** It is the final pre-monolith build (clean DLL module boundaries to
  recompile), carries the last classic-engine content (respec etc.), is officially CD-free, and has the largest
  public offset/struct corpus; 1.14's toolchain change and monolith break most existing knowledge. 1.13c↔1.13d
  diffs are small, so 1.13c material ports cheaply.

## 5. Known reversing resources

- **Phrozen Keep / d2mods.info** — the hub since 2000: code-editing tutorial (v2.01), file-version size/base
  tables, sgptDataTables mapping ([thread 46229](http://www.d2mods.info/forum/viewtopic.php?t=46229),
  [thread 62014](https://d2mods.info/forum/viewtopic.php?t=62014)), save-structure thread (t=9011). Forum
  content is community-posted under site ToS, **no unified open license** — cite, don't copy.
- **D2MOO** ([GitHub](https://github.com/ThePhrozenKeep/D2MOO), MIT) — Phrozen Keep's reimplementation; most
  complete public reconstruction of D2Common/D2Game logic (targets 1.10f). Best reference for recomp.
- **Pointer/struct headers**: `D2Ptrs.h`/`D2Structs.h` collections — bisko/d2bs (1.10→1.14d), perryh/Devil,
  [mir-diablo-ii-tools address tables](https://github.com/mir-diablo-ii-tools/Diablo-II-Address-Table).
  Licenses vary per repo (d2bs-family code is historically unlicensed/BSD-ish; D2HackIt is Unlicense) — verify
  per file before reusing headers; offsets themselves are unprotectable facts.
- **Mods with useful source**: D2Ex2 (1.11b/1.13d), slashdiablo maphack (1.13c/d) — GPL-family; check each repo.
- **Save/engine formats**: [krisives/d2s-format](https://github.com/krisives/d2s-format),
  [Trevin Beattie's 1.09 page](https://user.xmission.com/~trevin/DiabloIIv1.09_File_Format.shtml) and the
  [1.13d-format mirror](https://tristram-archives.github.io/diablo2_infodump/2013/just%20hosting%20these,%20Downloaded%20from%20Internet/documentation/d2s_save_file_format_1.13d.html),
  [OpenDiablo2](https://github.com/OpenDiablo2/OpenDiablo2) (GPL-3.0), OpenD2, jaenster/d2-dedicated-server
  (Fog ABI notes), galaxyhaxz/d2src (1.00 Game.exe reconstruction, educational), bethington/game-exe (GPL-3.0).

## 6. Engine data flow essentials

**Startup**: `Diablo II.exe` → `Game.exe` → init Fog (memory manager, error handler) and Storm; mount MPQs via
Storm (`SFileOpenArchive`); D2Win's `InitMPQ` wraps mounting for UI files. Read order is
`d2data.mpq → d2exp.mpq → patch_d2.mpq`, with **later-mounted archives winning lookups**, so Patch_D2.mpq
overrides everything ([ChaosMarc](https://d2mods.info/forum/viewtopic.php?t=62268)). The video backend is
chosen from the D2VidTst-written setting and D2GFX loads it. Menu phase runs D2Launch (main menu) and D2Multi
(Battle.net lobby); entering a game hands off to D2Client.

**Data tables**: engine reads `data\global\excel\*.txt` from the MPQ stack and compiles them to binary `.bin`
caches on first run (a `bWriteBinFiles` flag exists in the tables struct). D2Common builds **`sgptDataTables`**
(1.13d RVA 0xA33F0), one giant struct of pointer/count pairs — playerclass, bodylocs, monstats, skills,
missiles, itemstatcost, sets/setitems, etc. — that both D2Client and D2Game query through D2Common ordinals
([layout](http://www.d2mods.info/forum/viewtopic.php?t=46229), [struct](https://d2mods.info/forum/viewtopic.php?t=62014)).

**Client/server split**: D2Game is the authoritative simulation (its own thread); D2Client is a client-side
mirror that renders and predicts, and the two communicate through D2Net/Fog packet queues **even in
single-player/TCP/IP** (loopback) ([Necrolis](https://d2mods.info/forum/viewtopic.php?t=65317)). Battle.net adds
BNClient (login/keys) and D2MCPClient (realm chat/game list); realm servers run D2Game remotely. TCP/IP games
run both sides on the host over a direct socket.

**Save games**: character files (`.d2s`) start with a 765-byte header (magic 0xAA55AA55, version 0x60 since
1.10, size, **checksum at 0x0C** that the game validates, name, status bits), followed by quest blocks
(offsets 345/441/537), waypoints ("WS", 633–713), then variable-length bit-packed attribute ("gf") and item
("JM") streams; hireling items follow ("jf")
([krisives/d2s-format](https://github.com/krisives/d2s-format), [1.13d spec](https://tristram-archives.github.io/diablo2_infodump/2013/just%20hosting%20these,%20Downloaded%20from%20Internet/documentation/d2s_save_file_format_1.13d.html),
[PK thread](https://d2mods.info/forum/viewtopic.php?t=9011)). Checksum/recompute logic is part of Fog/D2Game
save paths and must be preserved for compatibility.

## 7. DRM / anti-debug notes for 1.13d

- **No disc check remains in 1.13d**: removed officially in 1.12 (MPQ-copy no-CD). No SafeDisc/SecuROM-style
  wrapper is present; binaries are plain, unpacked MSVC-compiled PE32 images — the 1.00 Game.exe has been
  reproduced bit-exactly with Visual Studio 6 ([galaxyhaxz/d2src](https://github.com/galaxyhaxz/d2src)), and all
  Phrozen Keep tutorials debug the DLLs directly in OllyDbg with no unpacking step. No anti-debug tricks
  (IsDebuggerPresent traps, etc.) are documented anywhere in the community literature; D2MOO debugs the game
  under Visual Studio routinely. The (US-only, 1.10-era) hardware-reporting DLL noted in patch history is not a
  runtime protection.
- Remaining "protections" are data-integrity and server-side: the .d2s checksum, MPQ integrity data, and
  Battle.net CD-key validation (BNClient decodes keys; realm server validates) — irrelevant for offline recomp,
  but the save checksum and file-version stamp must be implemented for .d2s compatibility.

## Key takeaways for the recomp

1. Recompile scope = Game.exe (host) + D2Client + D2Game + D2Common + D2CMP; Storm/Fog/D2GFX/D2Sound/D2Win/
   D2Lang/D2Net are OS-abstraction layers to reimplement natively; video backends collapse into one modern renderer.
2. D2Common's ordinal API + `sgptDataTables` is the client/server seam; preserve its data semantics.
3. 1.13d is the right target: last DLL build, no-CD, unpacked, best-documented; 1.13c knowledge ports directly.
4. Bink/Smacker/IJL are third-party and swappable; Miles Sound System is NOT involved.
