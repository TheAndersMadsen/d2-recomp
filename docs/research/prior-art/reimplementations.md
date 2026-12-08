# Prior art: open Diablo II reimplementations and reference corpora

Status: v1, 2026-10-07. Author: research agent *prior-art/reimplementations*.
Machine-readable twin: `metadata/prior-art/reimplementations.toml` (29 projects,
8 resources, 532 named 1.14d addresses, Mac TU file list).
Already covered, not redone: `opend2.md`, `opendiablo2-go.md`, `formats.md`,
`mpq-notes.md`, `docs/reversing/MPQ_NATIVE.md`, `docs/reversing/GFX_FORMATS.md`.

Target reminder: our binary is **1.14b** (`priv/game/1.14b/PC/Game.exe`, 3,590,120 B);
nearly all public 1.14 knowledge is **1.14d** (`priv/game/1.14d/Game.exe`, 3,618,792 B).
Section 3 measures how well 1.14d addresses transfer.

**Legend.** `P` permissive (MIT / Apache-2.0 / Unlicense): may port with attribution.
`C` copyleft (GPL/AGPL/Sustainable-Use): **read for facts only, never copy**.
`U` no license stated: facts only. Clones live in `reference/` (gitignored, shallow).

**Hard rule from FLEET.md #3 that bites here:** libd2's golden dumps and baked blobs
are *derived from Blizzard data*. They are fine in `reference/` but must **not** be
copied into tracked test dirs; regenerate our own captures under `priv/`/`build/`.

---

## 1. Headline findings (things the earlier research missed)

1. **jaenster/libd2** (MIT, Zig, pushed 2026-10-06) is a clean-room **1.14d** engine core whose
   map generator matches the retail engine **cell for cell** (11.1M subtiles/seed, every level of
   all 5 acts, zero diffs, two blind holdout seeds), plus item/treasure-class rolls, rules engine,
   D2GS protocol, saves and formats. It ships the **golden dumps** (7.5 MB) and cites the 1.14d
   Game.exe address of every ported routine. This is the first usable *differential oracle* for
   D2Common DRLG and item generation.
2. **jaenster/d2-dedicated-server** (MIT, Zig) runs the *real* engine headless: 1.14d under wine,
   pre-1.14 D2Game/D2Common DLLs against a Zig Fog/D2Net, and, key fact, **the 1.14d macOS i386
   Mach-O mapped and run natively on i386 Linux with no wine**. Its docs expose:
   - ~260 Windows **1.14d function names with Blizzard TU-style namespaces**
     (`D2Game::Game::Server::*`, `D2Common::Drlg::*`, ...) in `docs/mac-address-map.md`;
   - the Mac build keeps **assert strings with original `__FILE__` paths**
     (`.../DiabloAll/../D2Game/Src/Game.cpp`): 252 paths anchor 1,146 of 11,977 functions into
     **235-236 translation units in link order** (`docs/mac-tu-map.md`). 1.14d Windows has no assert
     strings, so the Mac build is the only public source of "which .cpp is this function in".
3. **D2MOO** (MIT, active 2026-09) is far larger than "a Phrozen Keep reimplementation" suggests:
   ~220K LOC, D2Common 70K + D2Game 147K, with **~11,055 per-function address comments** and
   full D2GS packet structs. It is 1.10f-based but already carries `D2_IS_MONOLITHIC`, 1.11+ and
   **53 explicit 1.14d addresses**.
4. **Riiablo is Apache-2.0** (not GPL like the Go/C++ engines): its COF, animdata.d2, DS1 (three
   independent implementations), DT1, PL2, TBL, d2s r/w and item bit-reader code may be ported.
5. **Address transfer 1.14d -> 1.14b is partial but order-preserving** (Section 3): 52 of 423
   named 1.14d functions have a unique byte-signature match in 1.14b with **zero ordering
   inversions**, i.e. the link order is the same and 1.14b only shifts addresses smoothly.
   Everything else needs structural matching (Ghidra Version Tracking / call-graph), not
   byte matching.

---

## 2. Project survey

Ratings are usefulness **to this recomp** (0-5), not project quality.

| # | Project | URL | License | Lang | D2 ver | State | Rating |
|---|---|---|---|---|---|---|---|
| 1 | **libd2** | github.com/jaenster/libd2 | MIT (P) | Zig | 1.14d | active (2026-10-06) | **5** |
| 2 | **d2-dedicated-server** | github.com/jaenster/d2-dedicated-server | MIT (P) | Zig | 1.14d + 1.06b-1.13c | active (2026-10-05) | **5** |
| 3 | **D2MOO** | github.com/ThePhrozenKeep/D2MOO | MIT (P) | C++ | 1.10f (+53 1.14d addrs) | active (2026-09-15) | **5** |
| 4 | d2itemreader | github.com/squeek502/d2itemreader | Unlicense (P) | C | 1.07-1.14d | dormant (2021) | 4 |
| 5 | Riiablo | github.com/collinsmith/riiablo | Apache-2.0 (P) | Java | 1.13c+ | dormant (2025-01) | 3 |
| 6 | StormLib | github.com/ladislav-zezula/StormLib | MIT (P) | C/C++ | MPQ v1-4 | active (2026-10-03) | 3 |
| 7 | blacha/diablo2 | github.com/blacha/diablo2 | MIT (P) | TS | 1.13c-1.14 | dormant (2023) | 3 |
| 8 | MephisTools/diablo2-protocol | github.com/MephisTools/diablo2-protocol | MIT (P) | JS | 1.13/1.14 | dormant (2020) | 3 |
| 9 | CE_Database (PK) | github.com/ThePhrozenKeep/CE_Database | none (U) | C hdrs | 1.10f | dormant | 3 |
| 10 | D2DX | github.com/bolrog/d2dx | **GPL-3 (C)** | C++ | 1.09d/1.13/1.14d | dormant (2023) | 3 |
| 11 | OpenDiablo2 (Go) | github.com/OpenDiablo2/OpenDiablo2 | **GPL-3 (C)** | Go | 1.14 assets | archived 2021-12 | 3 (studied) |
| 12 | Worldstone | github.com/Lectem/Worldstone | **GPL-3 (C)** | C++ | LoD data | dormant (2022) | 2 |
| 13 | OpenD2 | github.com/eezstreet/OpenD2 | **GPL-3 (C)** | C++ | 1.14 assets | dormant (2021) | 2 (studied) |
| 14 | Diablerie | github.com/mofr/Diablerie | MIT (P) | C# Unity | 1.14 data | dormant (2022) | 2 |
| 15 | d2gs109 (pvpgn) | github.com/pvpgn/d2gs109 | **GPL (C)** | C | 1.09d | archived | 2 |
| 16 | D2GridraTools (dzik87) | github.com/dzik87/D2GridraTools | none (U) | Py/Ghidra | 1.14d | dormant | 2 |
| 17 | AbyssEngine | github.com/AbyssEngine/AbyssEngine | MIT (P) | C | n/a clean-room | dormant (2024-04) | 1 |
| 18 | DevilutionX/devilution (D1) | github.com/diasurgical/devilutionX | **Sustainable Use (C)** | C++ | Diablo 1 | active | 1 |
| 19 | d2-rs (Jarcho) | github.com/Jarcho/d2-rs | Apache/MIT lib + **GPL** apps | Rust | multi-ver | dormant | 1 |
| 20 | mir Address Table | github.com/mir-diablo-ii-tools/Diablo-II-Address-Table | Unlicense (P) | TSV | up to 1.14D | dormant | 1 |
| 21 | bethington/game-exe | github.com/bethington/game-exe | GPL-3 (C) | C++ | claims 1.14d | **unvetted** (0 stars) | 0 |
| 22 | AbyssEngine/OpenDiablo2 (Lua) | github.com/AbyssEngine/OpenDiablo2 | GPL-3 (C) | Lua | n/a | archived | 0 |

Smaller / peripheral (in the TOML): d2s parsers (nokka/d2s MIT Go, dschu012/D2SLib MIT C#,
dschu012/d2s TS no license, krisives/d2s-format doc no license, daidodo/diablo_edit MIT C++,
D2CE GPL-3), d2mapapi (real-engine map server), Diablo2PacketsData, tristramd (MIT C bnetd),
galaxyhaxz/d2src (1.00), blizzhackers/d2data (D2R JSON).

### 2.1 libd2 (jaenster) — rating 5

*Completeness.* 14 Zig packages, ~97K LOC: `drlg` 31.8K, `game` 18.2K (units, stats, combat,
skills for all 7 classes, monster AI, missiles, shrines, Baal), `formats` 9.0K, `net` 7.2K,
`item` 6.4K, `pathfinding` 5.5K, `core` 3.5K, `util` 3.5K, `bnet` 3.0K, `world` 2.8K,
`render` 2.1K, `client` 1.7K, `save` 1.5K, `data` 0.6K. Self-declared evidence levels
(`docs/VERIFICATION.md`): `drlg` engine-dump exact; `save` byte-exact vs real saves; `item`
checked against tables and rolls traced through the binary; **`game` and `net` only against
tables/recovered layouts, not a live server** (so *not* an oracle yet).

*(a) Naming.* ~334 distinct 1.14d Game.exe addresses in comments, ~170 attached to names,
e.g. `SUnit::CreateUnit 0x555230`, `SetSeed 0x552df0`, `SetItemSeeds 0x552e90`,
`ITEM_ApplyQualityAndAffixes 0x557450`, `Drop 0x556f60`, `ITEMDROP_AdjustDrop 0x558610`,
`GAME_GetItemQuality 0x558640`, RNG `RollRandomSeed 0x45c370`, `SEED_RollRange 0x4bc500`,
`D2GS Compress/Decompress 0x40b1b0/0x40b260`. Harvested into the TOML.

*(b) Oracle.* `packages/drlg/src/golden/`: per-cell collision dumps for seeds 1, 2, 17, 18, 777
(+2 blind holdouts), **Nightmare only**; per-level CRC corpora for 200 seeds x
{normal, nightmare, hell} (26,200 records each, JSONL `{seed,diff,levelId,crc,cells}`); room
dumps (`deep_seed_*.jsonl`: per-room seed/flags/dt1mask/adj), object and monster-preset dumps.
RNG documented bit-exact: 64-bit LCG as `{low,high}`, `state = low*0x6AC690C5 + high`,
`low = state & 0xFFFFFFFF`, `high = state >> 32`; `fromValue(v)` = `{v, 666}`; default
`{1, 0x29A}`. These are perfect first test vectors for our recompiled RNG and DRLG, and the
`seed` fields in `deep_seed_*` give per-room seeds to localise divergence.

*(c) Native replacement.* `net` (Huffman + `sc_table`/`clt` packet size tables),
`formats/mpq.zig` (also protected archives: recovers the key from the known first sector-offset
dword), `save` are independent implementations usable as cross-checks, or as a drop-in only if
we choose not to recompile the corresponding Game.exe code.

*(d) Formats beyond `formats.md`.* `cof.zig` (+ encoder), `dcc.zig` + `dcc_encode.zig`,
`dc6`, `dt1`/`dt1pix`, `ds1`, `pl2.zig` (parses only the tail tables that cannot be derived),
`font.zig` (.tbl + dc6 pairs), `strtbl.zig` (string-id routing across the three tbl files),
`adpcm.zig`, `pkware.zig`, `huffman.zig`, `installer.zig`/`ptc.zig` (PrePatch records inside
`D2Patch_*.exe`: names the bytes by CRC32+length, deltas before 1.11b, full files after),
`hdpack`/`mmpx` upscalers.

*Caveats.* License text is MIT but the repo's `src/blobs`, `src/maps`, golden dumps are
Blizzard-derived (their README says so): do not redistribute. Zig 0.16: we read, we do not link.

### 2.2 d2-dedicated-server (jaenster) — rating 5

*(a) Naming (largest named 1.14d corpus we found).* `docs/mac-address-map.md` rows:
`purpose | windows addr | windows name | mac addr | how confirmed`. 406 rows, 259 distinct named
Windows addresses (namespaces: `D2Game::Game` 57, `D2Game::Player` 24, `D2Common::DataTbls` 20,
`D2Client::UI` 19, `D2Common::Unit` 16, `D2Common::Drlg` 11, `D2Client::D2GFX` 9, ...). Plus
`apps/d2gs/engine/d2/{functions,globals,types,automap}.zig`: typed fastcall signatures and
globals for ~60 more. `docs/mac-tu-map.md` is the TU list (see TOML `[mac_tu_map]`:
D2Game 55 files, D2Client 52, D2Common 45, StormMac 18, D2Win 16, D2CMP 9, Fog 9, ...).
**Caveat:** the Mac DB (Ghidra) has 11,375 propagated names but only 594 imports and "a
meaningful error rate"; jaenster refuses name-only matches (TU contiguity + shared strings),
33% of 189 hook addresses confirmed. The DB itself is not published.

*(b) Oracle.* The strongest possible: a live engine. `tools/e2e-engines.sh` joins real clients
against 1.06b..1.13c engines; 450 games/25 rounds clean on the native server. Not a test
vector set, but proof the Mac i386 image of the same source base is runnable natively.

*(c) Native replacement.* `packages/d2fog` (2,236 LOC) re-implements Fog's allocator, asserts,
bin-file/linker (`FOG_CreateBinFile`, `FOG_GetLinkIndex`...), bitstream; `d2net` (554 LOC) the
11 D2Net ordinals D2Game/D2Common import +3 the host calls (the doc argues replacing D2Net *removes*
31 Fog ordinals); `docs/fog-abi-1.10f.md` and `docs/dll-host.md` give conventions per ordinal
(cdecl/stdcall/fastcall decided from epilogues) and the init order, read verbatim from
Blizzard's own retail 1.00 `D2Server.dll`. `packages/macho` (828 LOC) + `darwin` (5.6K: libc,
pthread, setjmp, sockets, Carbon shims) show what a native host of the Mac build must provide.
For us (monolith 1.14b) these tell us **which Fog/Storm surfaces the logic actually touches**.

*(d)* D2GS framing/auth: `packages/d2engine/cs_packets.zig`, `tools/ver-ix86` (CheckRevision).
BNCS/MCP/BNFTP in `apps/realmd` (Battle.net is a non-goal for us).

### 2.3 D2MOO (Phrozen Keep) — rating 5

*Completeness (LOC, .cpp only).* D2Game 147,193; D2Common 70,124; D2Win 12,960; D2Debugger 5,871;
D2Gfx 2,532; D2Lang 2,030; D2Net 1,559; Fog 1,221; D2CMP 169 (headers only substantive);
Storm/D2Sound/D2MCPClient are stubs. **No D2Client, D2Launch, D2Multi, Bnclient.** Covers
DRLG (all act generators + presets/mazes), pathing (A*, IDA*, step), items and affixes,
monsters (AI, uniques, spawn), all 5 acts' quest scripts, skills for all classes, missiles,
objects, inventory, player save/trade/party. Built as replacement DLLs through D2.Detours
(submodule, not cloned); 1.10f ordinal patch status in `D2.Detours.patches/1.10f/*.patch.cpp`.

*(a) Naming/structs.* ~11,055 `//1.10f: D2Common.0x6FD...` style address comments (D2Common
3,662, D2Game 6,405, D2Win 526, D2Gfx 209, D2Net 109); 1308 named D2Common ordinals
(`definitions/D2Common.1.10f.def`), ~140 named Fog ordinals, **361 typed Storm prototypes with
calling conventions** (`Storm/include/Storm.h`; families: SBig 47, SFile 40, SNet 39, SDlg 22,
SStr 21, SMem 21, SDraw 19, SRgn 18, STrans 16, SMsg 16, SUni 14, SErr 14, SGdi 11, SLog 10,
SVid 9, SReg 8, SCmd 8, SEvt 7), `D2PacketDef.h` (**every D2GS packet struct, 2,200 lines**),
`D2Constants.h` (614 lines), per-table record structs in `D2Common/src/DataTbls/*Tbls.cpp`
(= what the txt->bin compiler fills; see `formats.md` §7), 45 `static_assert` size checks.
Version handling: `D2BuildInformation.h` (`D2_IS_MONOLITHIC` true for >=1.14), conditionals in
`D2Config.h`, `D2_VERSION_HAS_UBERS`. **1.14d addresses present for 53 functions** (e.g.
`GAME_CreateBattleNetGame 0x530930`, `HoradricCube output parser 0x668A90`,
`AITHINK_SpawnUberMephistoMinion 0x5F7F10`, `Game.0x52D870`); 173 comments carry 1.13x addresses.

*(b) Verification.* D2Common tests are empty; D2Lang has 19 doctest cases. Use it as the
*specification of intent* (readable C++ for a lifted routine), not as a byte-exact oracle: it
is 1.10f logic, and 1.11-1.14 changed drops, skills, ubers, etc. Where D2MOO and libd2
(1.14d, binary-verified) disagree, trust libd2 for 1.14.

*(c)* `D2Lang/D2StrTable.cpp` + `D2Crc16.cpp` implement string `.tbl` hash/CRC (useful if we
ever replace D2Lang); Fog/D2Net/D2Win partial. *(d)* `D2CMP/include/*` (CelCmp, TileLib,
Palette, SpriteCache, DrwCntxt), `AnimTbls.cpp` + `D2Composit.cpp` (animdata/COF consumers),
`OverlayTbls`, `TokenTbls`, `SequenceTbls`.

### 2.4 d2itemreader — rating 4

Unlicense C99 lib (PUBLIC DOMAIN: can be vendored). `docs/formats/{d2s,d2,atma,plugy}.md`
are the clearest item-bitfield write-ups; bundles 1.14d-derived item/stat tables. **Ready test
vectors** in `tests/data/`: `.d2s` from v1.07, 1.08, 1.09b, 1.09d, 1.10f, 1.11b, 1.12a, 1.13c,
classic, ear, golem, no-merc, corpse errors, and error/fuzz cases. (These are player saves, not
Blizzard assets; still check before committing copies.)

### 2.5 Riiablo — rating 3 (Apache-2.0)

Java/libGDX/Netty/FlatBuffers, 990 files. Walks around, loads 1.13c+ saves; **own** network
protocol (`*.fbs`: bnls/bncs/mcp/d2gs) not the original D2GS; gameplay is approximate (e.g.
`ItemGenerator` uses `MathUtils.random`, commented-out TC path), so no logic oracle.
Valuable as a **permissively licensed format library**: `codec/D2.java` (animdata.d2: hash is
`sum(toUpper(c)) & 0xFF`), `COF`/`Cof`, `DC6`/`DCC` (+decoders with tests), `DS1`/`DT1`
(three independent implementations: `map`, `map2`, `map5`), `PL2`, `StringTBL`/`FontTBL`,
`D2SReader96`/`D2SWriter96`, `ItemReader`/`ItemWriter`, `attributes/StatFormatter`
(descfunc/descval text), 60 `codec/excel/*.java` row schemas, `video/BIK.java`+`BinkAudio`
(Bink demux + audio in Java), `mpq`/`mpq_bytebuf` (async decode). Last push 2025-01-13.

### 2.6 StormLib — rating 3 (MIT)

MPQ only (SFile*, v1-v4, protected, patched, sparse; zlib/bzip2/PKWARE/Huffman/ADPCM/LZMA); does
**not** implement SMem/SStr/SReg/SNet. Use: (b) cross-check oracle for our native MPQ
(`docs/reversing/MPQ_NATIVE.md` already covers all compression types) by extracting the same
members from `priv/game/1.14b/**.mpq` with both and comparing CRCs; (a) its `TMPQ*` struct field
names equal Storm's own.

### 2.7 Others in one paragraph each

- **blacha/diablo2 (MIT)** — `packages/bintools` .bin parsers, `huffman`+`packets` (D2GS),
  `map` (Docker wrapper that runs the *real* Windows D2 to dump level data per seed: recipe for
  generating our own goldens).
- **MephisTools/diablo2-protocol (MIT)** — protodef JSON of D2GS/MCP/BNCS packets, `data/1.14`.
- **CE_Database (unlicensed)** — 1.10f export/import header dumps for *every* module including
  `Game.exe`, `Storm.dll`, debug `Stormd.dll`, `D2CMPd.dll` (1.07 debug); D2Common 7,034 lines,
  Fog 1,615. Facts only. Names Storm/Fog ordinals.
- **D2DX (GPL)** — a Glide3x wrapper with ~90 `gr*/gu*` entry points that works with 1.14d:
  tells us which Glide calls and what quad/palette-texture stream the game emits (see
  `docs/reversing/VIDEO_ABI.md`; an alternative to the software blit). GameHelper holds 1.14d
  offsets (facts).
- **Worldstone (GPL)** — README claims its PL2 regeneration reproduces the game's PL2; COF/DCC
  viewers. Read-only.
- **Diablerie (MIT)** — Unity recreation from txt data; ~50 datasheet loaders; loot/TC from
  tables; no binary RE. Low fidelity.
- **AbyssEngine (MIT)** — SDL2+FFmpeg shell with small C MPQ/DC6; redundant with our native MPQ;
  confirms FFmpeg for Bink is the accepted route.
- **d2gs109, PvPGN d2cs/d2dbs (GPL)** — Battle.net-era wrappers that drive original D2Game;
  protocol between D2CS/D2GS/D2DBS. Not our goal.
- **D2GridraTools (unlicensed)** — Ghidra scripts (FunctionExporter, ThisCallReplacer,
  namespacer, StackArgumentsSearcher) by a D2MOO contributor, aimed at 1.14d: idea source for
  our naming pipeline; do not copy.
- **DevilutionX/devilution (Sustainable Use, non-commercial)** — Diablo 1; only relevant for
  `3rdParty/Storm/Source/storm.h` (1,353 lines: SMem/SStr/SReg/SErr/SFile/SDraw/SVid/SNet API
  names). **License was permissive historically; the tree is now non-commercial — read only.**
  DevilutionX implements only SNet/SVid shims, so there is *no* open SMem/SStr replacement.
- **bethington/game-exe (GPL)** — claims a full Game.exe reimplementation; no evidence; ignore.

---

## 3. 1.14d -> 1.14b address transfer: measured

Harvested 457 distinct named 1.14d addresses (libd2 170, d2-dedicated-server 319 name rows,
D2MOO 43; 423 in `.text`) into the TOML `[corpus_1_14d]`. For each, took the first 96/64/40/24
bytes of the 1.14d function with `call/jmp rel32`, `jcc rel32` and absolute-address immediates
(0x40xxxx-0x7Fxxxx) wildcarded and searched `.text` of `priv/game/1.14b/PC/Game.exe`; kept only
**exactly-one-match** results.

| result | count |
|---|---|
| distinct 1.14d functions tested | 423 |
| unique 1.14b match | **52 (12%)** (window 96 B: 31; 64 B: 13; 40 B: 5; 24 B: 3) |
| order inversions among matches (sorted by 1.14d addr) | **0** |
| delta (1.14b - 1.14d) range | -0x4b50 ... +0x3010, monotone, piecewise smooth |

Reading: link order is preserved (Blizzard didn't reorder TUs) but ~88% of named functions are
not byte-similar (recompiled/refactored between b and d). Candidates are **unverified**: the
TOML marks `b_candidate` + `b_window`; windows <=40 bytes are low confidence. Anchors can seed
Ghidra Version Tracking (b <-> d) and bound neighbour search (+4 more recovered with a +/-0x400
window; not emitted). A byte-level approach will not finish the job; use call-graph and
string-xref correlators.

---

## 4. By-question summary

### (a) Naming / understanding Game.exe functions and structs

| Source | What | Version | Use |
|---|---|---|---|
| d2-dedicated-server docs | ~260 named Win 1.14d addrs w/ TU namespaces; 235 Mac TU files; typed globals | 1.14d | seed names; TU partition of the monolith |
| libd2 comments | ~170 named 1.14d addrs; RNG, drop, DRLG, D2GS compress | 1.14d | seed names; algorithm ground truth |
| D2MOO | 1308 D2Common + ~140 Fog + 361 Storm names/prototypes; 11K address comments; D2PacketDef | 1.10f | import by *semantics*: match 1.14b functions by shape/strings, then rename |
| CE_Database | export dumps for all DLLs + Storm/Game.exe | 1.10f | ordinal names (unlicensed: facts) |
| fog-abi-1.10f.md | Fog calling conventions per ordinal | 1.10f | Fog function identification in the monolith |
| PK Knowledge Base (see §6) | txt-column docs, calc grammar | 1.10-1.14 | column/field names for table structs |

Practical plan: (1) Ghidra Version Tracking 1.14d->1.14b seeded by the 52 byte anchors and string
refs; (2) apply the 532 names (confirm each by 3 cheap checks: callee count, string refs, size);
(3) use D2MOO ordinals as a *name dictionary* for functions identified by behaviour (`FOG_Alloc`,
`SMemAlloc` ...); (4) bucket every function into a Blizzard TU using the Mac TU list order.

### (b) Differential oracles / test vectors

| Oracle | What it checks | Where | Notes |
|---|---|---|---|
| libd2 `golden/coll_*` | DRLG collision per cell (Nightmare) for 7 seeds, all levels | reference/libd2/packages/drlg/src/golden | needs a harness calling the recompiled `DRLG` init per seed/level; **keep dumps out of tracked files** |
| libd2 `golden/coll_crc_200_{normal,nightmare,hell}` | per-level CRC, 200 seeds | same | cheap smoke gate over all difficulties |
| libd2 `deep_seed_*` | per-room seed, flags, dt1mask, adjacency | same | localises first divergence |
| libd2 RNG spec | LCG constants/steps | `core/src/rng.zig` | unit-test our recompiled RNG first |
| libd2 `item` tests | TC/quality/affix rolls traced vs binary | `packages/item/src/tests.zig` | drop pipeline |
| d2itemreader `tests/data/*.d2s` | d2s parse across versions + error cases | reference/d2itemreader | save loader/writer |
| d2-dedicated-server | live engine | Mac/Win 1.14d | can *generate* more goldens (blacha/d2mapapi do likewise) |
| StormLib | MPQ extraction CRC | reference/StormLib | MPQ oracle |
| Amazon Basin / PK formulas | chance-to-hit `100*AR/(AR+DR)*2*alvl/(alvl+dlvl)` clamped 5-95%, drop procedure | web | expected-value tests |

Not available anywhere: public combat/damage golden traces, AI traces, or full-game replay
logs. `game`/`net` in libd2 are explicitly *not* checked against a live server.

### (c) Subsystems we may choose not to recompile

| Subsystem | Best prior art | Verdict |
|---|---|---|
| MPQ/Storm file I/O | StormLib (MIT, oracle), libd2 `mpq.zig` (protected), AbyssEngine C reader | already native here; keep StormLib as differential oracle |
| Storm SMem/SStr/SReg/SErr | D2MOO `Storm.h` prototypes; devilution `storm.h` names | no open implementation; recompile (small) |
| Fog | jaenster `d2fog` (Zig, 2.2K LOC) + `fog-abi-1.10f.md` | a semantic reference for the ~92 ordinals used; with monolith it is compiled-in, so only for verification |
| D2Net / D2GS | libd2 `net`, D2MOO `D2PacketDef.h`, MephisTools data/1.14, bnetdocs | for single-player the local queue path is enough; spec exists for a future loopback shim |
| D2Lang / string tbl | D2MOO `D2StrTable.cpp`, libd2 `strtbl.zig`, Riiablo `StringTBL` | trivial to replace; use as cross-check |
| Video (D2GFX/Glide) | D2DX (GPL, ~90 Glide entry points), D2MOO D2Gfx | native replacement stays ours; D2DX = reference for a GPU quad path |
| Bink/Smacker | FFmpeg (AbyssEngine uses it); Riiablo Java BIK | FFmpeg-LGPL as already decided |
| Audio | none reimplements D2Sound; MPQ ADPCM in libd2/StormLib; Riiablo uses libGDX | build ours (CoreAudio/SDL3) |
| Battle.net | libd2 `bnet`, jaenster `realmd` | out of scope |

### (d) Asset formats beyond `formats.md`

| Format | Best open source | License |
|---|---|---|
| COF | libd2 `cof.zig` (+encoder), Riiablo `Cof.java`, OpenDiablo2 d2cof (header: 25 B; layers/frames/dirs) | P / P / C |
| animdata.d2 | Riiablo `codec/D2.java` (hash = sum of uppercased chars & 0xFF; block per hash) | P |
| PL2 | libd2 `pl2.zig` (tail tables), Worldstone generator (matches game) | P / C |
| DS1/DT1 | libd2 `ds1.zig`/`dt1.zig` (+ DT1 pixel decode), Riiablo (3 impls + tests) | P |
| string/font .tbl | libd2 `strtbl.zig`/`font.zig`, D2MOO `D2StrTable`, Riiablo | P |
| d2s/items | libd2 `save`, d2itemreader (+docs), Riiablo `D2SReader96` | P |
| Bink | FFmpeg, Riiablo BIK.java | LGPL / P |
| WAV ADPCM | libd2 `adpcm.zig`, StormLib `adpcm/` | P |
| TXT->BIN records | D2MOO `DataTbls/*Tbls.cpp` (struct per table), blacha `bintools` | P |
| Patch installers (PrePatch) | libd2 `installer.zig`/`ptc.zig` | P |

---

## 5. Where the doc gaps are

- No open implementation of D2Client (UI/automap/input/gfx glue) anywhere: D2MOO, libd2
  `client` (stream consumer only), Riiablo (own design). Client logic must come from our recomp.
- No oracle for combat/AI/missile determinism; build one from d2-dedicated-server (real engine
  headless) once the recomp can run a server loop.
- No SMem/SStr/SReg clean implementation.
- 1.14b-specific facts: nobody supports 1.14a/b (mir table: "Glide usage bugs", unsupported).

---

## 6. Doc corpora (cite, do not copy; forum ToS / Blizzard copyright)

Phrozen Keep Knowledge Base (`https://d2mods.info/forum/kb/viewarticle?a=<id>`):

- **File Guides 1.10-1.14** (`kb/index?c=4`): Armor 2, CubeMain 284, CharStats 389, Levels 301,
  LvlMaze 302, LvlPrest 367, LvlSub 362, ItemStatCost 448/353, ItemTypes 369, MagicPrefix/Suffix 445,
  Misc 317, Missiles 364, MonStats 360, MonStats2 359, MonEquip 365, MonLvl 354, MonSeq 395,
  MonUMod 161, Objects 393, Overlay 465, Runes 388, SetItems 348, Sets 349, Skills 440,
  SkillDesc 370, Sounds 475, States 452, SuperUniques 162, TreasureClassEx 368, UniqueItems 386,
  Weapons 346, Properties 345, Gems 391, Hireling 285, Inventory 444, ItemRatio 320,
  DifficultyLevels 160, AutoMagic 436, AutoMap 419, NPC 387, ObjGroup 394, PetType 355,
  QualityItems 437, MonProp 453, MonSounds 418, MonType 420.
- **Game mechanics / references / DLL**: Explaining TreasureClasses (Jarulf) 58, Magical Modifiers 56,
  **Formulae Guide (Xeno/Kingpin) 371** (calc-column grammar: operators, min/max/rand, <=255
  symbols, integer truncation, appendices of predefined calc functions; covers Skills.txt,
  Missiles.txt, SkillCalc.txt, MissCalc.txt, ItemStatCost.txt), Event Functions 170, Skill Numbers 51,
  Magic Code Master List 43, Overview of Walkable Flags 443, Calculating Missile Distance 463,
  Code Editing Tutorial 438, DLL Offsets Data Sheet (1.09x) 60.
- **Blizzard's official D2R Data Text File Guide** (mirror
  `d2runewizard.com/game-files/guide.html`, ~80 txt files): second opinion on columns; D2R values differ.
- **Amazon Basin wiki** (Item Drop Procedure, Attack Rating, Attack) and the archived
  **Arreat Summit** (`classic.battle.net/Diablo2exp/`): human-readable formulas.
- **D2GS packets**: bnetdocs.org (per-packet pages, e.g. C>S 0x01 WALKTOLOCATION; login order:
  connect, S>C 0xAF, C>S 0x68, S>C 0x01, S>C 0x00, S>C 0x02, C>S 0x6B).

---

## 7. USE THIS FIRST (prioritized)

1. **libd2 goldens + RNG + address comments** (payoff: first real differential oracle for
   DRLG/RNG/drops; ~170 named 1.14d routines). *Action:* write `tools/recomp` harness that seeds the
   LCG per `core/src/rng.zig`, then drives recompiled DRLG for seeds 1/2/17/18/777 and diffs
   collision vs `golden/coll_seed*_all.jsonl.gz`; start with the CRC corpus as a cheap gate.
   Keep dumps in `reference/` or regenerate under `priv/`.
2. **d2-dedicated-server docs: named 1.14d corpus + Mac TU map** (payoff: ~260 more names with
   Blizzard namespaces, and a way to bucket functions into ~236 source files; also proof a
   statically-linked 1.14d image runs natively). *Action:* seed Ghidra Version Tracking b<->d with
   our 52 byte anchors; apply names with 3-check confirmation; **ask the user whether they own/can
   obtain the Mac 1.14d `DiabloII` binary** (private, `priv/` only) as a naming oracle.
3. **D2MOO** (payoff: readable spec of D2Common/D2Game logic + all D2GS packet structs + 1308
   D2Common/361 Storm names). *Action:* build a ordinal->name dictionary and a
   struct-field-offset cross-check (D2MOO `D2*Strc` sizes vs structures our lifted code touches),
   respecting 1.10f vs 1.14 drift.
4. **d2itemreader test corpus + docs** (payoff: public-domain d2s vectors across 10 versions,
   best item-bit docs; unlocks save round-trip tests for M5). *Action:* round-trip each file
   through our save path; vendor the library as an oracle if license-compatible (Unlicense: yes).
5. **PK file guides + D2MOO `*Tbls.cpp`** (payoff: exact column semantics + record layouts to
   generate table structs and verify the in-game txt->bin compiler against known schemas).
   *Action:* convert guide column lists to a schema file; check our recompiled loader fills the
   same offsets. Riiablo (Apache) is the porting source for COF/animdata/DS1/DT1 if we need native
   loaders beyond the recomp.

Ordering rationale: 1-2 unblock correctness and naming now; 3-5 are slower multipliers.

---

## 8. Open questions for the orchestrator / user

- Does the owner have (or may they obtain) the **macOS 1.14d Mach-O**? It is the only public
  binary with assert-string TU names; jaenster's maps imply its i386 image is the same source
  tree as Windows 1.14d. Never tracked in git.
- 1.14b vs 1.14d: ARCHITECTURE.md says 1.14d is primary but our boot work is on 1.14b. Transfer
  rate 12% (byte) means they are materially different builds; confirm which one is the
  correctness target before more naming investment.
- Contact jaenster for the Mac Ghidra DB (11,375 propagated names; not published)? Repo is
  MIT and actively maintained.

---

## 9. Evidence / reproduction

- GitHub metadata (license/pushed/lang): `gh api repos/<owner>/<repo>`; clones in `reference/`.
- D2MOO counts: `find source/D2Game -name '*.cpp' | xargs cat | wc -l` etc.; 1.14d annotations:
  `grep -rIE '1\.14d' source | wc -l` (53).
- libd2: `docs/VERIFICATION.md`; golden listing `ls -la packages/drlg/src/golden`.
- Section 3: scripts were run from `/tmp` (not tracked). Method is in section 3; results are in
  the TOML (`b_candidate`).
- Validate TOML: `python3 -I -c "import tomllib;tomllib.load(open('metadata/prior-art/reimplementations.toml','rb'))"`.
