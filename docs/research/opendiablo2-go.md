# Research: OpenDiablo2 (Go reimplementation)

Cloned to `reference/opendiablo2-go` (upstream: https://github.com/opendiablo2/opendiablo2).
Studied 2026-10-06 for the d2-recomp project (static x86 → C recompilation of Diablo II).

## Snapshot

| Item | Value |
|---|---|
| License | **GPL-3.0** (`LICENSE`, README badge) — viral copyleft |
| Last commit | `7f92c57` 2021-10-21 "Update README.md" (depth-1 clone; repo dormant since) |
| Size | 603 `.go` files, ~71.5k LOC total, ~66.6k non-test, 28 test files / 157 test funcs |
| Language/deps | Go 1.16; `hajimehoshi/ebiten/v2` (graphics+audio), `gravestench/akara` (ECS), `robertkrimen/otto` (JS VM), `JoshVarga/blast` (PKWARE implode), `go-restruct/restruct` |
| Status | **Dead/superseded**: README states the project split into *Abyss Engine* + a game-data repo; `docs/status.md` (Mar 2021) says "the [OpenDiablo2] codebase will be soon obsoleted" |
| Assets | None shipped; requires a legal D2 + LoD install (MPQs) pointed to via `config.json` |

### Build/run (from `docs/building.md`, `docs/play.md`, `build.sh`)
- Requires Go ≥ 1.16. `go get -d && go run .` (or `go build`).
- Linux deps via `./build.sh`: X11*/mesa/alsa or SDL2 dev packages (ebiten requirements).
- macOS: install Go, place a real D2+LoD install at `/Applications/Diablo II/` with `patch_d2.mpq`, run the binary; first run generates `~/.config/OpenDiablo2/config.json` with MPQ paths.
- `d2thread/` and `rh.exe` are Windows-only helpers (thread affinity / resource hacker), not part of the engine.

## What is actually implemented

### File formats — the strongest part (`d2common/d2fileformats/`, `d2common/d2loader/`)
| Area | State | Evidence |
|---|---|---|
| MPQ reading | **Implemented** (homegrown) | `d2common/d2fileformats/d2mpq/` — 863 LOC: `mpq_header.go`, `mpq_hash.go`, `mpq_block.go`, `mpq_file_record.go` (listfile-free lookup), `crypto.go` (MPQ crypt table), `mpq_stream.go`, `mpq_data_stream.go`; archive priority chain in `d2common/d2loader/mpq/` (160 LOC) |
| MPQ decompression | **Partial** | `mpq_stream.go:decompressMulti` — zlib + PKWARE implode (`blast`) work; huffman/bzip2/lzma/sparse/wav-combo branches return `errors.New("... not supported")` (lines 227–283). Fresh-install MPQs mostly OK; some patched files would fail |
| DC6 sprites | **Implemented** | `d2fileformats/d2dc6/` (384 LOC) full header/frame/RLE decode, includes a Kaitai spec (`dc6.ksy`) and `dc6_test.go` |
| DCC sprites | **Implemented** | `d2fileformats/d2dcc/` (757 LOC) per-direction decode with pixel-buffer output (`dcc_direction.go`) |
| DT1 tile maps | **Implemented** | `d2fileformats/d2dt1/` (678 LOC): `tile.go`, `block.go`, `subtile.go` (flags incl. BlockWalk), `gfx_decode.go` (isosprite/raw decode), `material.go` |
| DS1 maps | **Implemented** (richest) | `d2fileformats/d2ds1/` (2,047 LOC): header versions, layer streams (walls/floors/roof/subs), objects, NPCs + waypoint paths; can even **re-encode** (`Marshal`) |
| Data tables (.txt) | **Implemented** (runtime .txt only) | `d2fileformats/d2txt/data_dictionary.go` — tab-separated CSV reader with column-name lookup; **no .bin loader** |
| String tables | **Implemented** | `d2fileformats/d2tbl/` (324 LOC) — .tbl string table with TBL-style hashing |
| Palettes | **Implemented** | `d2fileformats/d2dat/` (`.dat` palettes, 162 LOC), `d2fileformats/d2pl2/` (palette transforms + 24-bit color tables, with tests) |
| Fonts | **Implemented** | `d2fileformats/d2font/` — `Woo!\x01` signature, 14-byte glyphs |
| ANIMDATA / COF | **Implemented** | `d2fileformats/d2animdata/` (716 LOC, + tests), `d2fileformats/d2cof/` (380 LOC) |
| Compression utils | **Implemented** | `d2common/d2data/d2compression/` — `huffman.go`, `wav.go`; plus general bit/byte readers in `d2common/d2datautils/` (845 LOC) |
| Bink video | **Stub** | `d2common/d2data/d2video/binkdecoder.go` — header parsing only; `GetNextFrame()` skips bytes and logs, no image produced |
| Audio decoding | **Thin** | `d2core/d2audio/ebiten/` (273 LOC) playback wrapper around ebiten audio; `AssetTypeWAV` exists in `d2loader/asset/types/asset_types.go` but no decoder of its own |

### Engine / game
| Area | State | Evidence |
|---|---|---|
| Rendering | **Implemented** | `d2core/d2render/ebiten/` (645 LOC) backend for the `d2interface` renderer; isometric tile renderer `d2core/d2map/d2maprenderer/` (1,205 LOC); screen stack `d2core/d2screen/` |
| UI | **Implemented** (cosmetically broad) | `d2core/d2ui/` (3,577 LOC widgets), `d2core/d2gui/` (2,397 LOC layout), gameplay HUD/panels `d2game/d2player/` (8,676 LOC: inventory, skilltree, quest log, party panel, key-binding menu…) |
| Asset composition | **Implemented** | `d2core/d2asset/` (1,807 LOC): asset manager, DC6/DCC animation players, composite (layered gear) rendering |
| Map handling | **Implemented** | `d2core/d2map/d2mapengine/` (511 LOC) tile/subtile grid; `d2mapstamp/` prefab stamping; **reimagined** random generator `d2mapgen/` (461 LOC) — approximates, does not replicate D2's official maze randomizer |
| Pathing | **Stub** | `d2mapengine/pathfind.go` — `PathFind` does a single line-of-sight check and returns *one* point; no A*, no waypoints. `d2common/d2path/` is an 11-LOC struct |
| Game logic | **Partial** | Menu flow + Act 1 town walkaround, character select (`d2game/d2gamescreen/`, 3,629 LOC), hero stats `d2core/d2hero/` (397), stats framework `d2core/d2stats/` (1,577), inventory/equipment `d2core/d2inventory/` (397); per-status doc: "you can select any character and run around Act1 town". **No monster AI, no combat/missile resolution, no savegame compatibility.** |
| Data records | **Implemented** | `d2core/d2records/` — 173 files / 19,649 LOC: typed Go structs + loaders for ~80 game .txt tables (monstats, cubemain, missiles, hireling, charstats, …) |
| Formula engine | **Partial** | `d2common/d2calculation/` lexer/parser (114 LOC) for stat expressions |
| Scripting | **Vestigial** | `d2script/` (92 LOC) embeds the otto JS VM; nearly unused |
| Multiplayer | **Scaffold** | `d2networking/` client/server/netpacket (~2,280 LOC) custom TCP/UDP protocol; local client used for single player; no real netplay parity |

## Go-on-iOS assessment (why not a base for us)

- **License first**: GPL-3.0 is widely held to be incompatible with the Apple App Store terms ( DRM/anti-circumvention + signing obligations ); shipping any derivative through the iOS App Store is legally fraught. This alone rules out a derivative product, regardless of language.
- **gomobile constraints**: Go on iOS only works via `gomobile bind` producing a `.framework` of *exported Go functions* behind cgo. Every recompiled-D2 ↔ engine call would cross the cgo boundary (~50–100ns+ each, with pointer-marshalling rules: no Go pointers into C memory, GC moving hazards). An x86→C recompiled game calls into the engine thousands of times per frame — the boundary cost and API-shape mismatch (goroutines can't call back freely, no long-lived C-held Go state without `Pin`) make this a non-starter.
- **Runtime overhead**: the Go runtime brings its own scheduler, GC (stop-the-world phases → frame hitches at 60 fps), goroutine stack growth, and ~2–10MB baseline binary/runtime bloat. Fine for servers, wrong for an embeddable deterministic native engine.
- **Ecosystem mismatch**: ebiten does target iOS via gomobile, but it *owns* the app lifecycle/main loop; you cannot embed an ebiten app inside another engine's Metal loop. Our target is a C engine driven by recompiled code — Go offers no static-lib story (`-buildmode=c-archive` exists but drags the full runtime in, gomobile-style).
- **Nointerop with the recomp core**: d2-recomp's output is C with host-function imports. Binding those imports to Go exported functions would require a C shim per function plus runtime initialization ordering — pure friction versus calling C directly.

## Most valuable part for d2-recomp (C-based)

Even though no code can be copied (GPLv3 vs our project's licensing), these packages are the **best plain-Go reference for D2 file formats** — readable, isolated, with tests:

1. `d2common/d2fileformats/d2mpq/` + `d2common/d2loader/mpq/` — MPQ header/hash/block tables, crypt table, sector chain, decompress dispatch (incl. exact "unsupported" branches to beware).
2. `d2common/d2fileformats/d2dc6/` (+ `dc6.ksy`) and `d2dcc/` — sprite/palette-index decoding incl. RLE variants; `d2common/d2datautils/` bit readers are a clean model for the C port.
3. `d2common/d2fileformats/d2dt1/` and `d2ds1/` — tile geometry/subtile flags and preset-map layers, objects, NPC paths (DS1 is the most complete open DS1 parser we've found).
4. `d2common/d2fileformats/d2tbl/`, `d2txt/`, `d2animdata/`, `d2cof/`, `d2dat/`, `d2pl2/`, `d2font/` — the "everything else" formats in one style.
5. `d2common/d2data/d2compression/` — MPQ huffman + WAV (ADPCM-ish) decoders complementing the MPQ stream.
6. `d2core/d2records/` — a 19.6k-LOC *schema dictionary* of the game's .txt tables (column names, types, semantics) — invaluable for writing our own table loader without guessing at `*.txt` columns.
7. `d2core/d2map/d2maprenderer/` + `d2mapstamp/` — how DT1+DS1+cache compose into an isometric scene (algorithm sketch, not parity).

## Verdict

**Role: reference only. Never a base.** Dead upstream (split into AbyssEngine), GPLv3 (incompatible with our goal of an embeddable C engine and with App Store distribution), Go runtime/cgo model hostile to embedding, and gameplay logic unfinished. But as a *readable Rosetta stone* for D2 asset formats and the .txt record schema, it is excellent — use it to validate our C decoders field-by-field and to enumerate MPQ compression edge cases.

**Score: 3/5** (formats & schema reference: 5; engine base: 1).
