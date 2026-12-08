# RESEARCH: the diablo.red `d2_lod.wgb` container — full extraction + engine RE (2026-10-14)

Mission: fully extract and reverse-engineer the 2.0 GB diablo.red game container
(`build/research/diablored/d2_lod.wgb`), identify the engine, the realm/multiplayer
protocol, the save format, and the asset pipeline, and assess what transfers to our
D2 native recomp. Companion to `RESEARCH_BROWSER_D2.md` (staging) and
`RESEARCH_BROWSER_D2_BUNDLES.md` (d2o.quest + D2 Survivors JS stacks).

Everything extracted lives under `build/research/diablored/` (gitignored). No
Blizzard-adjacent bytes enter git; this document contains only facts, names and
addresses.

---

## 0. TL;DR

1. **The container is not a wasm engine — it is the original Blizzard install.**
   `d2_lod.wgb` is a plain ZIP (store method, 41 entries): the stock **D2 LoD 1.13d**
   Win32 binaries (D2Client/D2Game/D2Common/D2Multi/Storm/Fog/…), the full 11-MPQ
   asset set (≈2 GB), plus small 2026-dated packaging metadata (`manifest.json`,
   `registry.json`) and a rebuilt `Diablo II.exe` launcher.
2. **The engine is "bottleship"** (`org.korze.*`, multi-game platform): a
   **from-scratch Win32 subsystem in TypeScript running the original x86 code on a
   heavily-forked v86 wasm CPU emulator**. No Linux, no Wine, no Windows image: a
   JS PE loader maps `C:\Game.exe`, generates bootstrap machine code, and the v86
   CPU executes the real D2 binaries; every Windows API call is serviced by JS
   implementations of 60+ DLLs (DirectDraw/DirectSound/Miles/Smack/Bink/DirectInput/
   DirectPlay-lobby-stubs/…), with GPU work replayed to WebGPU in a dedicated render
   worker.
3. **Multiplayer: there is none.** `ws2_32`/`wsock32` are pure failure stubs, the
   v86 machine is instantiated with **no network device**, `dplayx` is explicitly
   "DirectPlay lobby stubs", and no realm/battle.net endpoint string exists anywhere
   in the runtime. diablo.red is single-player only — **the realm-protocol crown
   jewel does not exist in this stack.** The implementable realm prior art remains
   d2o's (see `RESEARCH_BROWSER_D2_BUNDLES.md` §1.7; deltas in §5 here).
4. **Saves are stock D2.** The game writes `C:\Save\*.d2s` itself; bottleship's VFS
   durably flushes writes into OPFS (`bottleship/games/<gameId>/`) plus a serialized
   registry blob. For us: nothing new about the format, but a clean durability
   pattern.
5. **Asset pipeline:** the guest's own Storm.dll reads the MPQs through the emulated
   file system; bottleship streams the ZIP from HTTP with Range requests into an
   OPFS sparse cache (`bottleship/wgb-cache/`) with LRU eviction, SAB block cache
   and progressive prefetch. This streaming design is the transferable part.

---

## 1. Container inventory

`d2_lod.wgb` = 2,013,771,845 bytes, ZIP, method=store, 41 entries (sizes exact):

| Path | Bytes | Date | Identity |
|---|---:|---|---|
| `manifest.json` | 410 | 2026-10-13 | bottleship container manifest (below) |
| `registry.json` | 1,395 | 2026-10-13 | fake-Windows registry seed (below) |
| `rom/Game.exe` | 65,536 | 2011-10-18 | stock 1.13d game bootstrap (PE32 i386) |
| `rom/Diablo II.exe` | 36,864 | **2026-10-13** | **rebuilt launcher** (see §1.2) |
| `rom/D2Client.dll` | 1,097,728 | 2011-10-18 | client (UI, rendering glue) |
| `rom/D2game.dll` | 1,138,688 | 2011-10-18 | game logic (server side) |
| `rom/D2Common.dll` | 704,512 | 2011-10-18 | shared engine |
| `rom/D2Multi.dll` | 126,976 | 2011-10-18 | MP glue |
| `rom/D2Net.dll` | 49,152 | 2011-10-18 | network layer |
| `rom/D2MCPClient.dll` | 49,152 | 2011-10-18 | realm MCP client |
| `rom/Bnclient.dll` | 139,264 | 2011-10-18 | Battle.net client (BNCS) |
| `rom/D2Launch.dll` | 167,936 | 2011-10-18 | launcher |
| `rom/D2Win.dll` | 147,456 | 2011-10-18 | window/UI controls |
| `rom/D2Gdi.dll` | 53,248 | 2011-10-18 | renderer: GDI |
| `rom/D2DDraw.dll` | 69,632 | 2011-10-18 | renderer: DirectDraw |
| `rom/D2Direct3D.dll` | 110,592 | 2011-10-18 | renderer: D3D |
| `rom/D2Glide.dll` | 98,304 | 2011-10-18 | renderer: 3dfx Glide |
| `rom/D2gfx.dll` | 77,824 | 2011-10-18 | graphics core |
| `rom/D2CMP.dll` | 163,840 | 2011-10-18 | composite/audio |
| `rom/D2Lang.dll` | 77,824 | 2011-10-18 | localization |
| `rom/D2sound.dll` | 98,304 | 2011-10-18 | audio |
| `rom/Fog.dll` | 212,992 | 2011-10-18 | Blizzard foundation (file/crypto) |
| `rom/Storm.dll` | 372,736 | 2011-10-18 | MPQ + network foundation |
| `rom/D2VidTst.exe` | 180,224 | 2011-10-18 | video test |
| `rom/binkw32.dll` | 200,704 | 2026-10-13 | Bink video (redist) |
| `rom/ijl11.dll` | 180,224 | 2026-10-13 | Intel JPEG lib (redist) |
| `rom/SmackW32.dll` | 95,232 | 2026-10-13 | Smacker video (redist) |
| `rom/D2.LNG` | 1,536 | 2026-10-13 | stock string-table resource DLL (PE!) |
| `rom/License.txt` | 14,376 | 2026-10-13 | EULA |
| `rom/Patch.txt` | 100,809 | 2026-10-13 | **version history → 1.13d** |
| `rom/Patch_D2.mpq` | 2,111,804 | 2026-10-13 | patch MPQ (stock, see §6.2) |
| `rom/d2char.mpq` | 263,369,609 | 2000-05-21 | character/monster data+sprites |
| `rom/d2data.mpq` | 267,642,202 | 2000-06-23 | core data |
| `rom/d2exp.mpq` | 250,156,780 | 2001-05-15 | LoD data |
| `rom/d2music.mpq` | 345,349,632 | 2000-05-21 | music |
| `rom/d2sfx.mpq` | 48,928,963 | 2000-06-22 | sound effects |
| `rom/d2speech.mpq` | 163,021,838 | 2000-06-22 | speech |
| `rom/d2video.mpq` | 441,697,807 | 2000-05-21 | cinematics |
| `rom/d2xmusic.mpq` | 54,691,647 | 2001-05-06 | LoD music |
| `rom/d2xtalk.mpq` | 60,278,192 | 2001-05-06 | LoD speech |
| `rom/d2xvideo.mpq` | 110,685,575 | 2001-05-03 | LoD cinematics |

The 2011-10-18 stamp set is the well-known 1.13d file date block; `Patch.txt`
confirms the install is **1.13d** ("New Features … '/ignorepersist'" and the 1.13d
bug list). There are **no** bottleship files inside the rom, no replaced system
DLLs, no ddraw wrapper, no listfile/signature inside `Patch_D2.mpq`.

### 1.1 `manifest.json` (bottleship container manifest, formatVersion 2)

```json
{ "formatVersion": 2, "gameId": "app:org.korze.d2.lod",
  "name": "Diablo II: Lord of Destruction",
  "entrypoint": "rom/Game.exe", "rom": "rom", "registry": "registry.json",
  "meta": {"developer": "Blizzard North / Blizzard Entertainment",
           "year": 2001, "genre": "Action RPG"},
  "emulator": {"createDirs": ["Save"]} }
```

Optional keys seen supported elsewhere in the runtime: `emulator.memory.ram`
(v86 RAM override at init), `emulator.screenResolution`, `args`, `network_relay`
(none here). `entrypoint` can be overridden by the host ("exec" override with
binary patches, §3.5).

### 1.2 `registry.json` (registry seed — a Wine-style prefix)

Both `HKLM` and `HKCU` `Software\Blizzard Entertainment\Diablo II`:

| Value | Type | Data |
|---|---|---|
| InstallPath | REG_SZ | `C:\` |
| Program | REG_SZ | `C:\Game.exe` |
| Save Path | REG_SZ | `C:\Save\` |
| NewSavePath | REG_SZ | `C:\Save\` |
| Render | REG_DWORD | 0 |
| VideoConfig | REG_DWORD | 0 |

This is exactly what D2's installer writes on Windows; it is why the game finds
its MPQs (InstallPath) and where saves go (Save Path). `Render=0` selects the
DirectDraw renderer path.

### 1.3 Rebuilt `Diablo II.exe`

36,864-byte PE32 i386, image base `0x400000`, entry `0x14e3`, 4 sections
(.text/.rdata/.data/.rsrc), **imports only `user32.dll` + `KERNEL32.dll`**,
contains the string `DIABLO_II_OK`, PE timestamp back-dated to 2001-05-01. The
stock 1.13d launcher is a different binary; this one is bottleship's simplified
`Diablo II.exe` (authoring/CD-check flow reduced to what their Win32 layer
supports). It is the only game binary they ship replaced.

### 1.4 Site packaging

`games-catalog.json` (launcher page): `wgbUrl:
/apps/d2_lod.d44333f2d8255b109cea.wgb`, `io: {"mode": "stream"}` — the container
is streamed, not downloaded whole. `deployment.json` = `{}`. Runtime assets (all
fetched live, copies in `build/research/diablored/site/`):

| Asset | Bytes | Role |
|---|---:|---|
| `/assets/index-*.js` (host SPA) | 503,265 | React 19 shell: catalog, loading UI, dialogs, input, audio plumbing |
| `/assets/emulator.worker-gVkYyn-0.js` | 6,882,540 | **the entire OS**: Win32 subsystem + v86 glue (rolldown bundle) |
| `/v86.wasm` | 2,734,594 | forked v86 CPU (1,106 exports) |
| `/assets/d3d9-render-worker-*.js` | 2,633,541 | dedicated WebGPU render worker |
| `/assets/io-worker-*.js` | 42,672 | streaming IO worker |
| `/assets/unpack_buffered_bg-*.wasm` | 222,002 | Rust (`wasm-bindgen`) buffered unpacker |
| `/assets/bottleship-audio-worklet-*.js` | (chunk) | AudioWorklet ring-buffer sink |
| `/bios/seabios.bin`, `/bios/vgabios.bin` | 131,072 / 36,352 | stock SeaBIOS/VGABIOS |
| `/dxt-kernel.wasm` (+`-simd`) | 5,935 | DXT1/3/5 → RGBA (`decode_dxt`, `convert_pixels`) |

---

## 2. The engine: "bottleship" architecture

### 2.1 What it is

bottleship (localStorage namespace `bottleship.*`, source-tree names `bottleship-*`,
dev panel, quality settings, touch layouts) is Korze's general **Win32-on-WebGPU
runtime**. It hosts multiple games: the worker contains per-game dev/debug tooling
for other titles — `installer.bin`/`script.bin`/`txd.img` (GTA III asset names),
`NarrGuards`/`CampWatch` memory probes reading campaign/scenario/netManager structs
(Age of Empires 2), a `crossings-pe.ts` harness fixture, `galaxy.api.ts` (GOG
Galaxy integration). Diablo II is one hosted title; diablo.red is its D2 storefront
(`<title>` shell + catalog + the D2 wgb).

Layer model, top to bottom:

```
React SPA (/play/)  — catalog, load progress, dialogs, pointer/touch capture
        │  postMessage
emulator.worker (6.9 MB TS bundle)  — "the OS"
  ├─ Win32 subsystem (TypeScript)
  │    ├─ PE loader (EXE+DLL, imports, DllMain, TEB/PEB, activation contexts)
  │    ├─ dispatcher + generated thunks (guest→JS API calls)
  │    ├─ 60+ system-DLL implementations (kernel32 … dplayx, mss32, smackw32, …)
  │    ├─ registry (serialized, OPFS-durable), scheduler (events/mutexes/sems)
  │    └─ VFS: rom read-only from wgb; writes → OPFS bottleship/games/<id>/
  ├─ v86 fork (wasm): x86 CPU + devices (VGA, SB16, PIT, PIC, DMA, PS/2…)
  │    + custom exports: d3d9_* capture arena, eagl_* fast-read, jit_aot_* cache
  ├─ GPU bridge → d3d9-render-worker (WebGPU executors: ddraw/glide/d3d9/opengl)
  ├─ audio → AudioWorklet ring buffer (SB16 + DirectSound + MSS mixed out)
  └─ io → io-worker + Rust unpacker + HTTP Range → OPFS sparse cache
```

### 2.2 Boot sequence (exact)

1. `new V86({canvas, wasm_path:'/v86.wasm', memory_size:<manifest|default>,
   vga_memory_size, bios:{url:'/bios/seabios.bin'}, vga_bios:{url:'/bios/vgabios.bin'},
   autostart:false, log_level:0})` — **no disks, no multiboot kernel, no initrd,
   no net_device**. SeaBIOS executes, finds no boot device, parks; the machine's
   flat memory becomes the "physical RAM" of the Win32 environment (low memory is
   identity-mapped, which is why their dev tools can probe game structs at fixed
   physical offsets).
2. On `emulator-ready`: the Win32 system object is constructed
   (`dispatcher`, `thunkGenerator`, `loader`, `fileSystem`, `gdiContext`,
   `scheduler`, `services.render`, registry, `tebManager`); host callbacks are
   registered (resize, cursor shape/visibility/warp, mouse capture, present rect).
3. Bundle load: the wgb is staged (OPFS cache or blob mount), its central
   directory parsed in-memory (`archive.getEntry/listEntries`,
   case-insensitive fallback), the manifest applied (`memory.ram` honored only
   here), registry seeded from `registry.json`, `createDirs` created.
4. PE load: `loader.loadExecutable(entrypointBytes)` → `{entryPoint, baseAddress,
   sizeOfStackReserve}`; module list (game modules + JS system DLLs with their
   bases) is synced into the TEB/PEB loader data (`ntdll`-style); DllMain
   trampolines queued; window icon extracted from RT_GROUP_ICON and posted to the
   host; pending API registrations applied.
5. Start: the CPU is stopped, a stack is allocated
   (`max(SizeOfStackReserve,1MB)` from the PE header), **generated bootstrap
   machine code** (entry + stack + module table) is written into guest memory, and
   the v86 CPU begins executing the real Game.exe.
6. `ReExec` machinery implements CreateProcess-style relaunch
   (Diablo II.exe → Game.exe): absolute-`C:\`-path guard, inherited kernel objects
   (events/mutexes/semaphores via `QD.snapshot()`), replay of patched launcher
   writes into the child image, and either an in-worker restart or a host
   page-reload (`{type:"reexec", args, url, image, patches}`) after a durable
   flush.

### 2.3 The v86 fork

`/v86.wasm` (2.73 MB) is copy.sh/v86 with significant in-tree changes (their build
notes: "rebuild vendor/v86 (build-wasm.sh)"). 1,106 exports; beyond stock v86:

- `d3d9_*` (12): `d3d9_record_draw`, `d3d9_record_draw_indexed[_up]`,
  `d3d9_record_wbuf_indexed_run`, `d3d9_block_capture/apply`,
  `d3d9_truncate_frame`, `d3d9_clear_pipeline_identity`,
  `get_d3d9_arena_{ptr,layout_ptr,abi_version}` — a **draw-call capture arena
  inside the CPU emulator** with its own ABI (version 4, gated at load; mismatch =
  refuse to boot). 3D command streams are captured at the thunk layer, packed into
  wasm arenas, and replayed by the render worker.
- `eagl_*` (26): `eagl_read_cursor_{get,set,policy,…}`, `eagl_page_views_*`,
  `eagl_census_*` — fast guest-memory read paths with dispatch-vs-TLB policy and
  page-view verification ("stale v86.wasm" is refused at boot).
- `jit_aot_tx_*`: persistent JIT translation cache transactions
  (begin/commit/abort/page/entry). Translated units are recorded, saved to OPFS
  (`hB.save/load/replay`), and replayed on the next boot — the boot log shows
  `[AOT] boot: {loaded, replayed} in Nms`, with graceful fallback to JIT.
- `trace2_*` (23) + `dbg_*`: execution tracing; a dev panel exposes
  `bootStats`, `jitCompileStats`, `renderBoundaryAudit`, GPU census tooling.
- Engine fingerprint: SHA-256 of `/v86.wasm` recorded per session; ABI-version
  gates decline stale engines instead of misexecuting.

### 2.4 The Win32 subsystem (the OS in TypeScript)

- **PE loader**: full image mapping, import resolution against JS DLLs
  (`C:\WINDOWS\SYSTEM32\<NAME>.DLL` virtual layout for the loader lists),
  DllMain trampolines, resource parsing (icons), `SizeOfStackReserve`, TLS,
  activation contexts (WinSxS manifest shim: `ensureProcessDefaultActivationContext`).
- **Dispatcher + thunks**: each exported API is a guest-side thunk that traps into
  the dispatcher; JS implementations receive typed args. Source layout is leaked
  in bundle paths: `../api/<dll>.api.ts` for **60+ DLLs** —
  `advapi32, a3d, avifil32, bass, binkw32, bcrypt, combase, comctl32, comdlg32,
  crtdll, crypt32, d3d8, d3d9, d3dx9, dbghelp, ddraw, dinput, dmusic, dplayx,
  dpnhpast, dwmapi, galaxy, gdi32, gdiplus, glide2x, hid, imagehlp, imm32,
  iphlpapi, kernel32, kernelbase, lgvid, mapi?, msacm32, msi, msimg32, msvcp140,
  msvcp60, msvcp90, msvcr90, msvcrt, mss32, msvfw32, netapi32, ntdll, ole32,
  oleacc, oledlg, oleaut32, openal, opengl32, psapi, quartz, riched32, rpcrt4,
  setupapi, shcore, shell32, shfolder, shlwapi, smackw32, tapi32, tapi?, ua?,
  uxtheme, vfw32?, version, w32skrnl, wininet, winmm, winspool, wintrust,
  wsock32, ws2_32, wtsapi32, xinput1_3` — including **game-specific vendor DLLs**
  that Wine does not ship: `smackw32` (Smacker video), `binkw32` (Bink),
  `mss32` (Miles Sound System — D2's actual audio engine), `glide2x` (3dfx),
  `a3d` (Aureal), `lgvid`, `bass`, `galaxy` (GOG).
- **Registry**: in-memory with durable serialization
  `{version:2, gameId, lastModified, keys}`; seeded from the container's
  `registry.json`; relayed to child processes on re-exec.
- **Scheduler/kernel objects**: named events, mutexes, semaphores
  (`createEvent/createMutex/createSemaphore`), snapshot/adopt across re-exec;
  TEB manager (TEB/PEB image base updates, loader-data sync).
- **COM**: full vtable generation per interface IID (DirectX interfaces below,
  OLE, etc.), `QueryInterface`/`AddRef`/`Release` plumbing with debug logs.

### 2.5 Graphics pipeline

- D2 runs on **DirectDraw** (`Render=0`): palettized (8-bit) primary/backbuffer
  surfaces; the JS DirectDraw implements surfaces, blits, flips, palette objects
  (`paletteRgb/paletteBgra/paletteDirty`), and syncs palettized frames to the
  host (`modules/ddraw/surface-sync.ts`), presenting via
  OffscreenCanvas/drawImage with `present_rect` messages (source/dest rects).
- Optional guest renderers are also implemented end-to-end: **Glide** (`glide2x`
  → `backends/webgpu/glide/glide-backend-executor.ts`, `glide-combine.ts`),
  Direct3D (fixed-function pipeline reconstruction: `ffp-lighting.ts`,
  `ffp-fog.ts`, `ffp-combiner.ts`, `ffp-stages.ts`, `pixel-center.ts`,
  `d3d9-query-manager.ts`, `d3d9-resources.ts`) and OpenGL
  (`modules/opengl32/context.ts` → `opengl-backend-executor.ts`).
- Render execution is split into a dedicated **`d3d9-render-worker`** (2.6 MB):
  the emulator worker captures commands (via the wasm arena) and posts frames/
  state; the render worker owns the `GPUDevice`, pipelines, texture uploads and
  `getCurrentTexture` pacing (present census tooling distinguishes acquire vs
  composite).
- Compressed textures are handled by `/dxt-kernel.wasm` (`decode_dxt`,
  `convert_pixels`; FourCC `DXT1..DXT5` = `827611204, 844384420*…` constants in
  the bundle) — relevant for D3D/video paths, not for D2's 8-bit surfaces.

### 2.6 Audio pipeline

- v86's **SB16** device + JS **DirectSound** (incl. `IDirectSoundBuffer8`,
  `IDirectSound3DListener/Buffer`, notify positions) + **DirectMusic**
  (`GM.DLS` softsynth, segments, performance) + **Miles Sound System**
  (`mss32`: `AIL_file_read`, `AIL_start_sample`, `AIL_set_sample_*`,
  `AIL_decompress_ACM`, digital+MIDI — this is what D2 actually calls) all mix
  into a single output.
- Output: **AudioWorklet** (`bottleship-audio-worklet`) driven by a shared-memory
  ring buffer with a control block (`CTRL_PLAY_CURSOR/WRITE_CURSOR/BUFFER_BYTES/
  CHANNELS/SAMPLE_RATE/BITS_PER_SAMPLE/BLOCK_ALIGN/STATE/LOOP_MODE/VOLUME/PAN/
  FREQUENCY/…`); an audio master gain graph with bass/treble nodes sits between
  worklet and speakers (quality settings in `bottleship.quality`).

### 2.7 Video playback (cinematics)

D2's LoD cinematics are **Smacker** (`SmackW32`): the JS implementation exposes
`SmackOpen/SmackClose/SmackWait/SmackToBuffer/SmackToBufferRect/
SmackBufferOpen/SmackHeader/SmackVolumePan/SmackUseMMX/SmackSoundUseMSS` — frame
decode in JS, blit into the guest surface, audio via MSS. `binkw32`
(`BinkOpen/BinkCopyToBuffer[Rect]/BinkSetVolume/BinkSetSoundTrack/
BinkSetVideoOnOff/BinkDDSurfaceType`) is likewise implemented for the Bink-based
titles. `quartz`/`msvfw32`/`avifil32` provide the surrounding VFW machinery.

### 2.8 Storage layout (OPFS)

```
bottleship/
  wgb-cache/            streamed-container staging + cache
    <url-hash>          staged wgb (blob mount; validated by ZIP EOCD scan)
    <key>.sparse        sparse byte-range cache
    _cache-lru.json     eviction metadata (touch queue)
  games/<gameId>/       per-game durable VFS (C: writes: C:\Save\*.d2s, …)
  _manifest-overrides.json
```

Durability: `drainDurableState()` = `fileSystem.flushAll()` +
`registry.flush()` + audio/log flush, run on process exit, re-exec, and
abnormal-close paths; writes use `createSyncAccessHandle` with short-write
detection, falling back to writable streams. The catalog sets `io.mode:"stream"`;
the whole 2 GB is never required up front.

### 2.9 Streaming IO

`io-worker` + `unpack_buffered_bg` (Rust) implement: HTTP HEAD probe, `bytes=`
Range GETs with `etag`/`If-Range` revalidation, `bytes=0-0` size sniffing,
response buffering, and a SharedArrayBuffer pipe (`__wgbSabIo`) feeding a block
cache (`__wgbBlockCache`) in the emulator worker; the VFS serves reads from cache
and falls back to range fetches. `startProgressivePrefetch` walks the file access
frontier (8 or 32 blocks ahead depending on mode, bounded in-flight depth runs)
so D2's MPQ streaming (map loads, sound streams) doesn't stall. The wgb ZIP is
accessed through its in-memory central directory with per-entry case-insensitive
lookup — MPQ archives inside are read by the *guest's* Storm.dll, byte-exact,
through this VFS.

---

## 3. Multiplayer / realm: definitive negative (with evidence)

This was the crown-jewel question. diablo.red ships **no multiplayer transport**:

1. **No network device.** The only live `V86` construction passes no
   `net_device`/`network_relay_url`; v86 supports `fetch`/`inbrowser`/wisp/WS
   relays (`ne2k`/`virtio` adapters) but none is instantiated. No NIC → no guest
   packets, ever.
2. **WinSock is stubbed at the API layer.** The `ws2_32` module definition is a
   table of `onUnimplemented` behaviors — `accept→invalidHandle`,
   `bind→minusOne`, etc.; `wsock32` mirrors it. Even if a NIC existed,
   `socket()` would fail.
3. **DirectPlay is lobby-stubbed.** The `dplayx` module is literally described
   `"DirectPlay lobby stubs"`; full COM vtables (IDirectPlay1-4A,
   IDirectPlayLobby3A/CompatA, IDirectPlay8LobbyClient) exist so the game menus
   enumerate without crashing, with no transport behind them. (D2's TCP/IP games
   and Battle.net go through DPlay/Storm/Bnclient — all dead ends here.)
4. **No endpoints.** The complete set of URLs in the host SPA, emulator worker,
   io worker and render worker is: the site's own asset paths, `/bios/*`,
   `/v86.wasm`, `/dxt-kernel.wasm`, `ws://localhost:3001` (a dev-only log
   sidecar, `bun run dev:logs`), and react.dev/w3.org/pako references. There is
   **no realm, no gateway, no battle.net, no relay**.
5. The `DPlay`/`netMgr` memory probes in the worker are Age of Empires 2 dev
   tooling (they read `campaign`/`scenario_obj`/`NarrQueue` structs), not D2
   multiplayer support.

Consequences for us: diablo.red is **not** a source for realm protocol RE. The
user-facing menus presumably still show multiplayer entries (the game code is
stock) but any attempt dead-ends at WinSock. For our recomp this is actually
useful negative prior art: a browser D2 can ship SP-only with stubbed networking
and still be a complete-feeling product.

---

## 4. Save format

- **Format: unchanged Blizzard 1.13d saves.** The game itself writes
  `C:\Save\<name>.d2s` (+ `.d2x`, `.ma0/.map`, `*.key`, `ignorelist`) through its
  own code paths; bottleship neither parses nor transforms them. The container
  even ships `emulator.createDirs: ["Save"]` and registry `Save Path=C:\Save\`
  so the stock code finds its folder.
- **Durability layer (bottleship-side):** VFS writes land in OPFS
  `bottleship/games/app:org.korze.d2.lod/`, flushed by
  `drainDurableState()` on exit/re-exec; the registry blob
  (`{version:2, gameId, lastModified, keys:{...}}`) is saved alongside. There is
  no cloud sync and no server-side character storage — saves are purely local.
- Nothing here changes our `.d2s` work; it confirms the save path/prefix pattern
  (InstallPath + Save Path registry keys) that our loader must replicate for
  drop-in compatibility with real D2 installs.

---

## 5. Realm protocol — where it actually lives (d2o deltas)

The full implementable protocol is documented in
`RESEARCH_BROWSER_D2_BUNDLES.md` §1.7 (transport, hello/welcome/ready, accounts,
characters, lobby, game servers, binary world events). This session added
fetched chunks (`login`, `char-select`, `game-screen`, `local-transport`,
`composite`, `loading-curtain`) and confirms:

- Gateway default `wss://d2web-realm.onrender.com/realm` is labeled
  **"hoerl.org Realm"**; extra gateways via `VITE_GATEWAYS` (empty in prod);
  selection in localStorage `d2web.gateway`, friendly names in
  `d2web.gatewayNames`.
- Presence: `{t:"interactive"}` and the user-status bitmask
  (Operator=1, Away=2, DoNotDisturb=4, Squelched=8, InGame=16).
- Lobby exit sends `{t:"logout"}` then closes the socket (char-select exit path).
- In-game transport grammar: the engine runs server-side/worker-side as
  command/event — client `send({t:"cmd",…})`-style commands (`item`, `npc`,
  `trade`, `move`, `merc`, `interact`, `cast`, `waypoint`, `warp`, `party`,
  `leave`, `hotkey`, `chat`), server pushes JSON events plus periodic binary
  snapshots; the single-player `LocalTransport` wraps the identical engine in a
  Web Worker with `{t:"start", sources, patch, save, difficulty, seed,
  debug, ubers}` / `{t:"cmd"}` / `{t:"stop"}` and `ev`/`bin`/`save` messages —
  i.e., the realm and the worker are the same API surface, which is exactly the
  abstraction our recomp wants (transport-swappable authority).

Net: for our multiplayer scope, d2o remains the protocol blueprint (JSON control
plane + binary data plane, ticket-authed game sockets); diablo.red contributes
nothing here.

---

## 6. Asset pipeline

### 6.1 Flow (D2-specific)

```
HTTP(S) wgb (Range+etag) → io-worker/Rust unpacker → SAB → block cache
  → wgb ZIP central dir → entry bytes ("rom/…" under C:\)
  → guest Storm.dll FOpen/FSRead (thunked file IO, unchanged code)
  → MPQ v0 parsing, sector decompression INSIDE the emulated game
  → D2 renders via DirectDraw palettized surfaces (Render=0)
  → JS DDraw sync (palette → RGBA) → OffscreenCanvas present
```

Key insight: **bottleship contains no MPQ, DC6, DCC or DS1 code at all.** All
asset intelligence stays in Blizzard's own binaries; the platform only moves
bytes and pixels. (d2o is the opposite: a full JS reimplementation of every
reader.) For our recomp the interesting question was which model to follow — the
answer for a "faithful native recomp" is bottleship's: keep Blizzard's
readers/logic and invest in the substrate (storage, scheduling, GPU, input).

### 6.2 `Patch_D2.mpq` verification

2,111,804 bytes, MPQ v0, sector size 4096 (block-size field 3), hash table
16,384 entries @ 0x1c2c2c, block table 209 entries @ 0x202c2c. Parsed with a
from-scratch Storm-compatible reader (see §8): all 209 blocks map to valid hash
entries (0 invalid), no `(listfile)`/`(signature)`, and hash lookups confirm the
standard 1.13d payload (`data\global\excel\levels.txt`,
`monstats.txt`, `skills.txt`, `armor.txt`, `weapons.txt`, … 74 excel-table hits)
plus media/UI updates. No bottleship modifications, no added DLLs — stock.

### 6.3 Versions and compatibility surface

- Game: **LoD 1.13d**. D2's renderer selection is steered by the seeded registry
  (`Render=0`, `VideoConfig=0` → DirectDraw path) — the same trick our loader
  can use to pin the render backend deterministically.
- The three vendor redists present (`binkw32`, `ijl11`, `SmackW32`) are the
  only non-Blizzard binaries; everything else is the 1.13d file set.

---

## 7. What transfers to our recomp

**Directly usable:**

1. **Realm/multiplayer blueprint** — from d2o, not diablo.red (§5 +
   BUNDLES §1.7): JSON control plane over WSS, ticket-authed game sockets,
   binary event/snapshot plane, transport-swappable engine authority
   (worker↔server symmetry). Documented to implementable depth already.
2. **Container/manifest format** (`formatVersion 2`): `gameId`, `entrypoint`,
   `rom` dir, `registry` seed file, `emulator.createDirs`, optional
   `emulator.memory.ram`, `io.mode:"stream"` — a clean, minimal packaging spec
   we can mirror for our own game container (minus the emulator specifics).
3. **Registry seeding**: HKLM+HKCU `Blizzard Entertainment\Diablo II`
   (InstallPath/Program/Save Path/NewSavePath/Render/VideoConfig) — required
   for stock code to find assets and saves; adopt verbatim for drop-in
   compatibility.
4. **Save durability pattern**: stock-format saves in a per-game OPFS/dir
   namespace, atomic sync-access-handle writes, flushAll+registry flush at
   defined lifecycle points (exit, re-exec, crash latch).
5. **Streaming strategy for the 2 GB asset set**: HTTP Range + etag/If-Range,
   sparse OPFS cache + LRU, SAB block cache bridging worker↔engine, frontier
   prefetch tuned to MPQ read order (8–32 block windows), staged-blob fast path
   validated by EOCD check. Directly applicable to our asset layer.
6. **Version pinning & ABI gates**: SHA-256 engine fingerprint + ABI version
   checks that *refuse to boot* on mismatch (d3d9 arena ABI v4, eagl exports,
   JIT config fingerprint) — a good safety pattern for our recomp/runtime
   pairing.

**Instructive architecture choices (we decide differently, but for recorded
reasons):**

7. bottleship proves the "run original binaries" route is viable in-browser
   (JIT'd x86 + JS OS, with an AOT JIT cache to amortize). Our route is native
   recompilation — but their capture-arena GPU bridge (record draw calls at the
   API boundary, replay on a dedicated GPU worker) and their audio ring-buffer
   control block are patterns we can lift 1:1 at our own API boundaries.
8. Their stub-first compatibility strategy (WinSock/DirectPlay fail-closed while
   menus keep working) is a good staging tool for us: ship SP-complete with
   clean failures before multiplayer lands.

**Not transferable:** the v86/Win32-emulation substrate itself; the AoE/GTA
per-game debug tooling; anything realm-side (absent here).

---

## 8. Tooling notes (for future sessions)

- The runtime bundles are readable minified JS (rolldown); `grep -oa` over the
  worker with backtick-string patterns is effective. Copies:
  `build/research/diablored/site/` (+ `chunks/` for the audio worklet).
- MPQ parsing from scratch: header is `IIHHIIII` (FormatVersion and BlockSize
  are separate 16-bit fields — easy to misalign); the crypt-table build is the
  canonical StormLib loop (`seed*125+3 % 0x2AAAAB`, five sub-tables); the
  decrypt state update is `seed2 = value + seed2 + (seed2<<5) + 3` — note the
  shift is on **seed2**, not the decrypted value (mpyq's `storm` is the
  reference; several C ports write `ch<<5`, which produces subtly-garbage
  tables that still decrypt the first DWORD plausibly).
- `7z` is not installed on this host; the Python reader above suffices for v0
  MPQs (zlib sector decompression only; D2 v0 archives don't use
  huffman/pkware sectors except in old BINK/audio — not needed here).

## 9. Provenance & legal

- Container and runtime assets fetched from diablo.red / d2o.quest for research;
  extracted artifacts remain untracked under `build/` (gitignored). This file
  documents facts and addresses only; no Blizzard code, data or assets are
  reproduced in git.
- diablo.red serves the full commercial game (License.txt included in-rom);
  whatever the platform's private licensing, we treat the container as
  reference-only, never as shippable content (see `docs/LEGAL.md`).
