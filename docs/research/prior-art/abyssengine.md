# AbyssEngine harvest and native multiplayer fallback assessment

Wave 10, 2026-10-07; agent **abyss-harvest**. Reproducible metadata:
[abyssengine.toml](../../../metadata/prior-art/abyssengine.toml).
Starting survey: [reimplementations.md](reimplementations.md).

**Verdict:** use the MIT C tree for differential checks and selected media/font/
Apple packaging ideas. It is not a replacement game client or multiplayer engine.
Our MPQ/DC6 coverage is already broader. A hybrid of recomp gameplay/client logic
and native OS/media/asset adapters remains the shortest *evidence-supported*
route. None of the five projects reviewed establishes a ready native iPhone
multiplayer game. This is an engineering assessment, not a measured schedule.

## Sources, provenance and build

All three explicitly requested reference clones used `--depth 1
--recurse-submodules --shallow-submodules` under ignored
`reference/prior-art/abyss/`. Current C `.gitmodules` is empty; the other two have
none. No submodule checkout was needed. No shared-worktree git mutation occurred;
only the requested new reference clones were created. Nothing from GPL sources
was copied into code. All local game-derived bytes remain under `build/`/`priv/`.

| Repository | Audited commit | Last commit date | License | Physical source lines |
|---|---|---|---|---|
| [AbyssEngine](https://github.com/AbyssEngine/AbyssEngine/tree/885eea067f0d41a4fb75de2e88b3704215859a58) | `885eea067f0d41a4fb75de2e88b3704215859a58` | 2024-04-19 | MIT, Timothy Sarbin 2024; exceptions below | 4,821 production C + 723 headers + 38 test C = 5,582 |
| [AbyssEngineOld](https://github.com/AbyssEngine/AbyssEngineOld/tree/b0adec178eda170b8d9b2fc02c3b66b3978e2319) | `b0adec178eda170b8d9b2fc02c3b66b3978e2319` | 2023-12-13 | GPL-3.0 root; facts only | 3,571 C++ + 2,377 headers = 5,948 |
| [AbyssEngine/OpenDiablo2](https://github.com/AbyssEngine/OpenDiablo2/tree/60455f9f81d1aa3ec5b1208032d7a7dcabebee24) | `60455f9f81d1aa3ec5b1208032d7a7dcabebee24` | 2022-10-08 | GPL-3.0 root; facts only | 3,573 Lua |

Counts include comments and blanks, exclude CMake/assets/docs and do not pretend
to measure completed gameplay. `python3 tools/xcheck/abyss_inventory.py` emits
all 159 individual source/header files with exact line counts and directory
modules. The TOML preserves that entire census; the tables below describe every
module's purpose, maturity and native counterpart. Old C++ has more headers,
not a large hidden gameplay implementation. Lua depends on an older engine API;
the current C source contains no Lua interpreter integration.

CMake was absent from PATH. Installed it **without sudo** in a private venv:

```sh
UV_CACHE_DIR=build/abyss-harvest/uv-cache uv venv --python /usr/bin/python3 build/abyss-harvest/venv
UV_CACHE_DIR=build/abyss-harvest/uv-cache uv pip install --python build/abyss-harvest/venv/bin/python cmake
nice -n 10 build/abyss-harvest/venv/bin/cmake -S reference/prior-art/abyss/AbyssEngine -B build/abyss-harvest/upstream -DGITHUB_ACTIONS=ON
nice -n 10 build/abyss-harvest/venv/bin/cmake --build build/abyss-harvest/upstream -j3
build/abyss-harvest/venv/bin/ctest --test-dir build/abyss-harvest/upstream --output-on-failure
file build/abyss-harvest/upstream/AbyssEngine
```

Actual results: executable linked; `100% tests passed out of 1`; `ELF 64-bit ...
ARM aarch64`. CMake's `GITHUB_ACTIONS` variable suppresses its optional formatting
target requirement (the unused-variable warning is harmless). No upstream source
patches were made. System SDL2 **2.32.72**, avcodec/avformat **63.1.102**, avutil
**61.1.102**, swresample **7.1.102**, swscale **10.1.102** resolved, along with
zlib and libarchive. Logs: `build/abyss-harvest/{cmake.log,upstream-build.log}`.
Upstream emitted warnings; this is a successful build, not warning-clean
upstream or visual/gameplay verification. No macOS/iOS build or interactive
Abyss run was claimed. Its executable hardcodes the user's home config path;
we did not modify desktop config to launch it.

License exceptions matter:

- `cmake/FindFFMPEG.cmake` credits Matthias Kretz (2006), Alexander Neundorf
  (2008), Michael Jansen (2011), and refers to BSD terms in
  `COPYING-CMAKE-SCRIPTS`. That referenced file is missing. Prefer original
  dependency-discovery glue; recover the precise notice before vendoring this file.
- `src/util/Implode.h` credits Ladislav Zezula (2003). Preserve that notice and
  establish the specific imported implementation's provenance if porting; prefer
  our existing independent decoder or a pinned StormLib source with its license.
- Lua `common/json.lua` explicitly carries rxi's MIT notice (2020), unlike the
  surrounding GPL application. It adds no useful C11/iOS capability here.
- `extra/CMakeDMGSetup.scp` exists in the current C tree (blob
  `cd0c5cc816c7645abb3d9da4f24c7ddf7d33d724`) and is byte-identical to
  `AbyssEngineOld/CMakeDMGSetup.scp`: SHA-256
  `1dbc66d614e5f999f96831fc5c8093e4a6f06c34a851db7b2792416241d5ffd8`.
  It still names OpenDiablo2.app. This proves inherited identical content, not
  permission history; MIT-root relicensing of this file is unresolved. Do not
  copy; apple-shell will author packaging independently. An earlier outbox
  statement that the script existed only in Old was corrected after apple-shell
  supplied the tree evidence.
- Root MIT is not a blanket license for bundled logos or separately licensed
  dependencies. No icons, screenshots, fallback game-layout JSON, or code from
  the old GPL applications were ported. FFmpeg's actual build configuration and
  distribution obligations require their own attribution review.

## Complete module inventory and mapping

C tree: all rows are root-MIT except the noted Implode attribution. Counts combine
implementation and headers. `runtime/` below means `runtime/src/`; `host/` means
`platform/host/`. “Present” means source implementation exists, not exhaustive
correctness or iPhone validation.

| C directory / modules | Lines | Implements / completeness | Our counterpart |
|---|---:|---|---|
| `src/AbyssEngine.c` | 140 | SDL2 initialization, event/render loop, teardown; desktop entry only | `host/host_main.c`, `platform/apple/` |
| `src/audio/AudioStream` | 293 | MPQ-backed FFmpeg AVIO, resampling, buffered music; present | `host/cine_ffmpeg.c`, `runtime/mixer.c`, `wavfile.c` |
| `src/common/{AbyssConfiguration,FileManager,Globals,Logging,MemoryStream,MpqStream,ResourcePaths,RingBuffer}` | 1,656 | INI settings; mounted MPQ lookup/cache; globals/logging; growable byte stream; sector reader; asset path constants; locked ring. MPQ feature gaps below; no gameplay state | `runtime/mpq.c`, `winshim.c`, `platform/apple/` import/config, `host/cine_ffmpeg.c`, `runtime/mixer.c` |
| `src/drawing/{Cursor,Label,Sprite}` | 461 | DC6 cursor, font text texture, tiled/animated sprite drawing; basic SDL2 UI, no gameplay widget system | `host/sdl_video.c`, `sdl_input.c`, `runtime/dc6.c`, `palette.c`; no native font-TBL equivalent |
| `src/managers/{AudioManager,InputManager,VideoManager}` | 756 | SDL2 audio callback/music, mouse/event state, FFmpeg cinematics; desktop globals, no DirectSound ABI or iOS lifecycle | `host/cine_ffmpeg.c`, `sdl_audio.h`, `sdl_input.c`, `runtime/dsound_adapters.c` |
| `src/scenes/{Scene,SceneIntroVideos,SceneMainMenu}` | 261 | Scene dispatch, startup videos, animated title/background/labels; no game-start buttons or gameplay scene in C menu | `host/host_main.c`, `runtime/user32shim.c`; actual menu/client remains lifted game |
| `src/types/{DC6,DC6Frame,Font,MPQ,MPQBlock,MPQHash,MPQHeader,Palette}` | 690 | DC6 sequential frame loader/RLE; Woo-v1 font metrics; MPQ tables; BGR palette cache. No DCC/COF/DS1/DT1/PL2/d2s. DC6 ignores frame pointer seeking and flip orientation | `runtime/{mpq,dc6,d2pal,palette}.c`; missing standalone native font metrics |
| `src/util/{BitReader,Crypto,Huffman,Implode,Mutex,WavDecompress}` | 1,287 | Bit input, MPQ hashes/decrypt, adaptive Huffman, PKWARE **explode** despite filename, platform mutex, MPQ mono/stereo ADPCM. Not RIFF ADPCM/WAV parsing | `runtime/mpq.c`; locking within host/mixer |
| `tests/RingBufferTest.c` | 38 | One ring-buffer test, CTest pass here; no upstream decoder/gameplay test suite | `runtime/mixer_test.c`, new `tests/xcheck/` |

Old C++ tree: all rows **GPL-3.0 facts only**, never port. Root build uses C++20,
SDL2, FFmpeg, StormLib/CascLib and ImGui. “Map engine” does not imply DRLG parity.

| Directory / modules | Lines | Implements / completeness | Our counterpart |
|---|---:|---|---|
| `src/Abyss/{AbyssEngine,Singletons}` | 584 | SDL engine and singleton ownership; shell | `host/host_main.c`, `platform/apple/` |
| `src/Abyss/Common/{Animation,CommandLineOpts,Configuration,Logging,MouseProvider,MouseState,RendererProvider,RingBuffer,Scene,SoundEffectProvider}` | 447 | Timing, settings, providers, ring, scene interface; infrastructure | host video/input/audio/cine/config |
| `src/Abyss/Concepts/{Drawable,FontRenderer}` | 38 | C++ render concepts/interfaces | `runtime/video_driver` API; no direct template equivalent |
| `src/Abyss/DataTypes/{DC6,DC6Frame,DS1,DT1,Palette}` | 1,069 | Format loading/drawing including map tiles; no tested retail gameplay | `runtime/{dc6,ds1,dt1,d2pal}.c` |
| `src/Abyss/Enums/{BlendMode,MouseButton}` | 20 | Rendering/input enums | host input, raster blend modes |
| `src/Abyss/FileSystem/{CASC,Direct,FileLoader,InputStream,MPQ,Provider}` | 550 | Mounted loose files/MPQ/CASC via external libraries; not an independent MPQ oracle | `runtime/mpq.c`, `winshim.c`; CASC out of scope |
| `src/Abyss/MapEngine/MapEngine` | 222 | Bind tile references and stamp DS1 layers into a grid; no complete procedural campaign generator | `runtime/{ds1,dt1}.c`, `tools/mapview.py`, future lifted DRLG harness |
| `src/Abyss/Streams/{AudioStream,SoundEffect,StreamReader,VideoStream}` | 883 | Media decoding/playback and stream primitives | `host/cine_ffmpeg.c`, `runtime/{mixer,wavfile}.c` |
| `src/Abyss/UI/{Button,ButtonDef,Label,SpriteFont}` | 353 | Sprite-font and button controls; more UI than current C tree | host input/render, `runtime/user32shim.c`; game UI remains lifted |
| `src/OD2/Common/{ButtonDefManager,DataTableManager,FontManager,PaletteManager,ResourcePaths,SoundManager}` | 878 | UI resources and broad table loading; loading tables is not implementing their rules | `runtime/{d2pal,wavfile}.c`, lifted D2Common data-table consumers |
| `src/OD2/Scenes/Credits/Credits` | 181 | Credits scene | game UI / host debug menu |
| `src/OD2/Scenes/MainMenu/{Logo,MainMenu}` | 204 | Animated logo/menu scene | host sprite drawing / game menu |
| `src/OD2/Scenes/MapTest/MapTest` | 301 | Interactive map rendering test | `tools/mapview.py`, `host/drlg_harness.c` |
| `src/OD2/main.cpp` | 218 | Desktop configuration, prereel, scene setup | host main / Apple app shell |

Lua tree: root **GPL-3.0 facts only**, except `json.lua` above. No native C decoder
lives here. Source inspection and README both show unfinished gameplay.

| Module(s) | Lines | Implements / completeness | Our counterpart |
|---|---:|---|---|
| `bootstrap.lua` | 184 | Engine binding initialization, providers, root scene | host main/config |
| `common/enum/{language,music,region,resource}.lua` | 654 | Resource/locale identifiers, not simulation rules | resource routing, lifted D2Lang, host media paths |
| `common/{globals,json,language,layout,ui,util}.lua` | 1,889 | Shared state, JSON, localization, layout loader, UI helpers | host debug UI; no native layout equivalent required for recomp |
| `common/interface/{label,node}.lua` | 45 | Minimal interface wrappers | host UI/render interfaces |
| `screens/{character-creation,character-selection,credits,internal-error,main-menu,map-engine-test,screens}.lua` | 801 | Creation is a 17-line layout loader; selection buttons have incomplete callbacks; map test browses presets; screen navigation/credits/errors/menu exist | lifted game menu/client; native map viewer for inspection |

Build/platform support files in all three are counted separately from source:
CMake target lists, dependency discovery, vcpkg manifests, desktop bundle/icon
packaging, workflow configuration, content configuration. They do not add any
unlisted networking, saves, combat, or DRLG implementation. Only the MIT C
CMake/plist is a direct port candidate; DMG script provenance is unresolved (see below).

## Differential evidence

**Corpus constraint:** `find -L priv/game -iname '*.mpq'` found 11 MPQs only under
`priv/game/1.14d`; `priv/game/1.14b` had none. This is therefore a **1.14d-local
asset test**, not proof about a nonexistent local 1.14b MPQ corpus. No version
fallback is implicit in the driver: `--assets` is mandatory.

Commands, run with GCC and owned C also compiled warning-clean under Clang:

```sh
nice -n 10 python3 tools/xcheck/abyss_xcheck.py --assets priv/game/1.14d --limit 40 --out build/abyss-harvest/real-final
nice -n 10 python3 tools/xcheck/abyss_xcheck.py --build-only --cc clang --out build/abyss-harvest/xcheck-clang-final
ABYSS_XCHECK_BINARY=build/abyss-harvest/xcheck-clang-final/abyss_xcheck python3 tests/xcheck/test_abyss_xcheck.py
```

The real sweep intentionally exits **1**, retaining all differences, unsupported
cases and process failures in `summary.json`/`members.jsonl`. It links unmodified
upstream `.c` from the ignored MIT clone and our actual runtime `.c` into one
binary. Test adapters supply logging, locale and a single-member MPQ mount;
no upstream decoder is rewritten. Each file has a 15-second process timeout.
Names are sorted, deduplicated and evenly sampled up to 40 per format per
archive; this is stratified coverage, not exhaustive validation. The compared
archive member bytes stay in process memory, never exported into tracked files.

| Check | Passing files | What was compared |
|---|---:|---|
| Raw/general files | 148 | Uncompressed length and every MPQ output byte, including video members |
| DC6 | 79 | MPQ bytes, frame count, dimensions, offsets, **2,532 indexed frames** |
| Palette | 19 | All 256 BGR->RGB entries plus native palette application; normalized word packing and alpha policy |
| Font | 14 | **3,584 glyph records** against independent Woo-v1 layout reader; no native font API exists |
| WAV | 197 | MPQ bytes; native RIFF parser vs SDL2 parser, format and **343,096,242 scalar PCM samples** |
| Total | **457 / 552 attempted** | **1,390,233,776 equal member bytes** in wholly passing cases |

Native MPQ statistics on wholly passing cases: PKWARE **2,223** sectors,
Huffman **167,421**, ADPCM mono **6,528**, stereo **160,893**, stored **170,007**.
These counters overlap for chained codecs. Zlib and bzip2 were **0** in this real
sample, so zlib is covered only by the synthetic differential test; bzip2 is not
an Abyss differential claim. WAV RIFF comparison uses SDL2 because Abyss has no
standalone RIFF parser: its `WavDecompress.c` is the MPQ codec, a different layer.

All **95** nonpassing comparisons were classified:

| Count | Classification / repro member | Evidence and action |
|---:|---|---|
| 86 | Upstream MPQ header offset unsupported; every sampled `patch_d2.mpq` entry | Actual header offset is 512. `MPQHeader_Read` only reads offset zero. Native reader succeeds. Keep native; not 86 separate decoder bugs. |
| 5 | Upstream standalone stereo ADPCM mask `0x80` unsupported; e.g. `d2music.mpq`, `data\global\music\Act2\sewer.wav` | `MpqStream__DecompressMulti` handles `0x81` but not `0x80`; exits 255. |
| 1 | Upstream standalone mono mask `0x40` unsupported; `d2xtalk.mpq`, `data\local\sfx\Act5\Necromancer\nec_act5_entry_nihlathaksland.wav` | Handles `0x41` but not `0x40`; exits 255. |
| 1 | Upstream ignores DC6 flip; `d2data.mpq`, `data\global\items\inv1x1.DC6` | Reports `frame=0 flip=1; MISMATCH DC6 pixels`, exit 2. Independent synthetic 2x2 top-down/bottom-up fixture isolates orientation. No native change needed. |
| 2 | Font checker schema exclusions, **not decoder mismatches**; `data\local\font\latin\DEFAULT.TBL`, `FONTER.TBL` | Sizes 8,922 / 2,304; neither has Woo-v1 header/record shape. Exit 4 after MPQ equality. Do not classify all `.tbl` files as this font format. |

Reproduce a member by taking `command` from `members.jsonl`, or:

```sh
build/abyss-harvest/real-final/abyss_xcheck priv/game/1.14d/d2data.mpq 'data\global\items\inv1x1.DC6' dc6
```

Palette output words are not directly comparable: Abyss packs `RRGGBBAA`; native
packs `AABBGGRR`. Upstream makes entry-zero alpha transparent in the loader;
ours keeps alpha 255 and lets drawing decide. These are intentional conventions,
normalized by the harness, not pixel errors hidden by a tolerance.

Twelve wholly synthetic tests pass on GCC and Clang (nine archive/format
checks plus three direct codec-entry checks): stored multi-sector, zlib,
PKWARE public DCL example, DC6 bottom-up equality, top-down mismatch detection,
valid single-unit upstream rejection, palette normalization, font metrics and
stereo PCM16 parsing, direct mono/stereo ADPCM and initialized PKWARE entry.
Tests check known gaps explicitly; the real sweep does
**not** convert expected gaps into passes. These fixtures contain no game bytes.

An additional standalone-stage driver (`abyss_stages.py` / `.c`) compares actual
Huffman intermediate bytes *before* ADPCM, direct mono/stereo ADPCM, and PKWARE.
It takes first/middle/last compressed sectors of the same sampled members,
uses our Python MPQ table/decryption code only to locate sectors, and links
native codec internals via a dev-only translation unit without editing runtime.
Raw sectors and failure repros remain in a unique `build/abyss-harvest/stages-*`
directory. See the measured stage result below and TOML; it covers utility
functions independently of Abyss's incomplete MPQ dispatch.

Actual final standalone-stage result:

```sh
nice -n 10 python3 tools/xcheck/abyss_stages.py build/abyss-harvest/real-final/members.jsonl
```

Output: **747 sectors pass, 0 failures; 327 Huffman intermediate comparisons,
333 ADPCM comparisons, 414 PKWARE comparisons; 2,362,204 final bytes**. Masks:
`0x08=414`, `0x41=259`, `0x81=68`, `0x80=5`, `0x40=1`.
Log: `build/abyss-harvest/stages-souhek1f/summary.json`. In particular, Abyss's
ADPCM utility decodes the six standalone-mask samples correctly when called
directly; its **dispatch**, not the underlying utility, caused those file-reader
failures. No standalone `0x01` sectors appeared; Huffman was compared as its own
intermediate stage within the chained sectors. The first development run omitted
native DCL table initialization; that harness error was fixed and its public
DCL regression now passes on both compilers. Its old failure log is superseded
by this final result, not a finding against either decoder.

```sh
nice -n 10 python3 -m unittest discover -s tests/xcheck -v
CC=clang nice -n 10 python3 -m unittest discover -s tests/xcheck -v
```

Actual output for each: `Ran 12 tests` / `OK`.

## Concrete port list

All root-MIT candidates below require full **Copyright (c) 2024 Timothy Sarbin**
and permission/warranty text, pinned source URL/commit, file list and adaptation
record in `docs/THIRD_PARTY.md`. No runtime/host files were changed by this agent;
only their owners may implement these proposals.

| Priority / owner | Exact upstream paths | Proposed use and work still needed |
|---|---|---|
| 1 / asset-finisher | `src/managers/VideoManager.{c,h}` | Reference custom `AVIOContext` over MPQ, codec selection, YUV upload and timestamps when filling gaps in `platform/host/cine_ffmpeg.c`. Preserve our errors/bounds/lifecycle. Nested `PlayVideo`/`StopVideo` locking requires audit; not a blind singleton port. |
| 1 / audio-adapters | `src/audio/AudioStream.{c,h}`, `src/managers/AudioManager.{c,h}` | Reference FFmpeg audio conversion and music mixing. Adapt to SDL3 and native mixer/DirectSound adapter; no upstream COM implementation. Validate interrupted/restarted streams and iOS audio sessions. |
| 2 / win-ui, asset-finisher | `src/types/Font.{c,h}`, `src/drawing/Label.{c,h}` | Add small bounded native Woo-v1 font metrics only if a native diagnostic/menu overlay needs it. Pair with our DC6/palette, index glyphs instead of linear scanning. Fix Label_SetText texture destruction before unchanged-text early return; handle missing-glyph, UTF-8 and malformed input explicitly. |
| 2 / win-ui | `src/drawing/{Sprite,Cursor}.{c,h}`, `src/managers/InputManager.{c,h}` | Sprite placement/animation and cursor conventions as reference for host debug UI; SDL2->SDL3 adaptation and touch scaling. Not a replacement for lifted WndProc/UI or combat input. |
| 2 / apple-shell | `CMakeLists.txt` Apple branches; `extra/macos/MacOSXBundleInfo.plist.in` | Adapt bundle/resource/framework settings. Custom plist assignment and CPack section are commented out upstream. Supply our own IDs/resources/signing/iOS lifecycle/Files import/Local Network permissions. `extra/CMakeDMGSetup.scp` exists but is unused here and byte-identical to the GPL-era script; do not port without resolving its provenance. |
| 3 / audio-adapters | `src/common/RingBuffer.{c,h}`, `src/util/Mutex.{c,h}` | Tiny tested queue reference. Existing code locks and aborts on underflow/overflow; production audio needs silence/partial transfer and nonblocking behavior. No reason to replace a stronger existing mixer queue. |
| Oracle only / asset-finisher, storm-harness | `src/types/{MPQ,MPQBlock,MPQHash,MPQHeader,DC6,DC6Frame,Palette}.{c,h}`, `src/common/MpqStream.{c,h}`, `src/util/{Huffman,WavDecompress,BitReader,Crypto,Implode}.{c,h}` | Already compiled and used deeply by xcheck. Keep our broader native decoders. Imported Implode attribution needs special provenance review before any production copy. |

Do not port Abyss's growable MemoryStream/error-abort/config singleton wholesale:
our archive bounds, thread ownership and app sandbox constraints are stronger.
`ResourcePaths.h` is useful as a factual menu/cinematic asset checklist, not a
reason to duplicate gameplay resource logic. `FindFFMPEG.cmake` is a **separate
BSD** candidate, withheld pending complete license provenance.

## Fallback coverage, with subsystem evidence

Pinned additional references: D2MOO `5596f5cb6c5251a0a07c6637d26458b06099d516`,
libd2 `54340748a14327ea5e0b6326add2d0ad179fa3d1`, Riiablo
`59aa8d5021c457e8d2891bb23c9e3a0ef724c6b3`, OpenD2
`057824439ca145aa8411f9b024bc3fe6aa8fa450`. Their existing clones were read only.
These projects were not built or played in this assignment. Source presence,
upstream test claims and locally executed proof are distinguished below.

| Subsystem | AbyssEngine C | D2MOO MIT C++ | libd2 MIT Zig | Riiablo Apache-2.0 Java | OpenD2 GPL C++ |
|---|---|---|---|---|---|
| Formats | MPQ/DC6/palette/font subset; measured above | Broad D2Common table/layout consumers; D2CMP 169-line stub-scale implementation | Broad MPQ/DC6/DCC/COF/DS1/DT1/PL2/TBL formats | Broad codec libraries and tests, multiple map decoders | MPQ/DC6/DCC/DS1/DT1/PL2/TBL implementation |
| Rendering | SDL2 2D sprites/title/video only | D2Gfx API plus partial D2CMP; depends on missing client/render pieces | Debug ASCII maps, automap/object image helpers; no complete visual D2 client | libGDX world/sprites/UI, game-oriented renderer | SDL/OpenGL rendering and menu engine |
| UI/menus | Title background/logo/labels; no game flow | D2Win controls, no D2Client/D2Launch/D2Multi | Client package consumes world state and constructs actions; no full menu/client | Character/inventory/skill UI exists, incomplete gameplay integration | Most main menu claimed; cannot finish joining a game |
| DRLG maps | None; old GPL tree only stamps DS1 | Extensive all-act generators, paths, presets | Strongest reported dump comparison; all-act corpus, difficulty limits below | Maps/presets/procedural experiments, no retail-equivalence evidence | Partial map/common code, no complete server |
| Items | None | Broad item/affix/drop/inventory rules, 1.10f baseline | Item package; table and binary-trace checks reported | Partial generation: TC method commented, MathUtils randomness | Partial item/client/common structures, no server simulation |
| Monsters/AI | None | Broad spawn/AI/quest server code | Game package contains AI/combat; not live-server verified | Some AI implementations, missing types fall back to idle | Server RunFrame empty; no authoritative AI |
| Skills | None | Extensive class skill/missile logic, version reconciliation needed | Seven-class/rules code; no live-server behavior proof | Skill tables/events/handlers; incomplete faithful rules | No working authoritative skill loop |
| Networking | None; original multiplayer compatibility disclaimed | D2Net/packet layouts + game server logic; original Windows/32-bit coupling | D2GS codec/layouts and client/BNet pieces; net not live-server verified | Own FlatBuffers/Netty protocol; not retail D2GS interoperability | Retail 1.10 join attempted; README says stalls loading; server absent |
| Saves | None; retail saves disclaimed | Player save code, original 1.10 structures/semantics | Real d2s byte-exact round-trip reported | D2SReader96/Writer96 and item formats | Original saves intended/partially consumed; no playable save cycle proof |

Evidence read locally with `cat`, `rg`, file census and `git log -1`:

- [D2MOO build](https://github.com/ThePhrozenKeep/D2MOO/blob/5596f5cb6c5251a0a07c6637d26458b06099d516/CMakeLists.txt)
  explicitly warns that 64-bit builds are unsupported. Physical `.cpp` counts:
  D2Common **70,129**, D2Game **147,194**, D2Win **12,960**, D2Net **1,559**.
  `source/` has no D2Client/D2Launch/D2Multi. Broad readable rules do not amount
  to a portable end-to-end ARM64 game; this is not a header-only relink.
- [libd2 verification](https://github.com/jaenster/libd2/blob/54340748a14327ea5e0b6326add2d0ad179fa3d1/docs/VERIFICATION.md)
  reports exact DRLG cell dumps for Nightmare seeds including two holdouts,
  plus 200-seed level CRCs for all difficulties. Save round-trip and item trace
  checks are stronger than its explicitly **not live-server-checked** game/net.
  We did not rerun these goldens. `packages/render/src/render.zig` is explicitly
  a debug text map; `client/src/play.zig` builds action bytes without sockets.
  Gameplay logic presence is promising, not a proven complete multiplayer game.
- [Riiablo ItemGenerator](https://github.com/collinsmith/riiablo/blob/59aa8d5021c457e8d2891bb23c9e3a0ef724c6b3/core/src/main/java/com/riiablo/item/ItemGenerator.java)
  leaves TC generation commented and uses MathUtils randomness. `ai/AI.java`
  falls back to idle for unavailable AI classes. `core/src/main/flatbuffers/`
  defines its own D2GS/MCP/etc schemas; familiar protocol names do not imply
  retail wire compatibility. Its codecs are useful Apache-licensed port sources.
- [OpenD2 status](https://github.com/eezstreet/OpenD2/blob/057824439ca145aa8411f9b024bc3fe6aa8fa450/README.md)
  says joining a retail TCP/IP host stalls on loading, with a 1.10 host required.
  `Modcode/Server/D2Server.cpp` has empty RunFrame and Shutdown. It cannot supply
  an MIT server or finished replacement client for this fleet.

**Could a replacement route beat recomp?** A narrow prototype could: assemble
Abyss-like presentation with libd2 map generation and a deliberately small new
server to demonstrate two clients walking. That is a different acceptance bar
from a usable Diablo II campaign, inventories, skills, quests and saved progress.
There is no measured basis here for claiming a full rewrite wins that race.

A serious reimplementation would still need: a complete client/world renderer,
UI and touch input; a version-consistent authoritative server; combat/AI/quest/
item determinism; correct save round-trips; packet framing/order/timing; Apple
lifecycle/audio/storage integration; and two-device gameplay tests. D2MOO adds a
32-bit Windows-to-ARM64 C++ port plus 1.10f-to-1.14b behavioral reconciliation.
libd2 adds Zig/C ABI integration (or independently tested C ports), replacement
of baked Blizzard-derived blobs with local data loading, and live-server
validation. Riiablo adds a Java/libGDX-to-native integration strategy and major
rule/protocol work. GPL application code is excluded by this repo's policy.

Additional scout lead: `reference/scout/dark-magic/ROADMAP.md` explicitly
excludes vanilla client/server protocol compatibility; its Go/Lua implementation
was not run here. It does not alter the five-project verdict. Separate codec
modules may provide future format cross-checks after individual license review.

**Recommended hybrid boundary:** retain the original 1.14b client/server and
rules through recomp; replace host video/input/audio/OS sockets/archive I/O at
clear boundaries. Use libd2 DRLG/save and D2MOO semantics as differential oracles,
then replace a hot/broken subsystem only after matching its observed contract.
This avoids coupling rewritten 1.14d simulation to 1.14b packets by assumption.
First network gate: native host+join on two recomp processes, then two Apple
devices; next gates: movement/combat/drop/trade/portal, save/reload/reconnect,
and sustained sessions. Retail cross-play is a separate version-specific proof.
Battle.net/Warden work is unnecessary for the requested initial TCP/IP route.

## Verification and remaining limits

Owned new C is C11, `-Wall -Wextra -Werror` under GCC and Clang; upstream units
retain warning output without pretending they satisfy our warning policy.
`python3 tools/repo_guard.py tree` returned **clean, 0 violations**.
`nice -n 10 make -C build/abyss-harvest/verify-snapshot -j3 poc test runtime`
passed in a private snapshot of the shared source: this prevents existing Python
tests' hardcoded build paths from writing to other fleet agents' directories.
The snapshot was created with tar excluding `.git`, `build`, `priv`, `reference`,
`.venv`, `node_modules`; all generated outputs remained under this agent's build.
Log: `build/abyss-harvest/fleet-check.log`. Real private-input tests were not
silently inferred from that synthetic aggregate.

Remaining limits: no 1.14b MPQs present; no exhaustive malformed-input assurance;
font layout checker is not a native font implementation; no macOS/iOS runtime
or multiplayer claim; no arbitrary adoption of GPL or ambiguous per-file license
material. Repro requests and concrete ports were delivered through
`docs/fleet/outbox/abyss-harvest.md` to apple-shell, asset-finisher, win-ui,
audio-adapters, gfx-harness and storm-harness. These are proposals, not changes
to their owned production files.
