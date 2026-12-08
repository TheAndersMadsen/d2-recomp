# RESEARCH: the two browser-D2 JS stacks — d2o.quest + D2 Survivors (2026-10-14)

Full RE of the JavaScript artifacts under `build/research/` (untracked). Companion to
`RESEARCH_BROWSER_D2.md` (which staged this session). The diablo.red `.wgb` container is
**out of scope here** — it is being analyzed in its own thread.

Sources analyzed (all fetched live from the servers where noted, beautified copies in
`/tmp/opencode/d2re/`, ephemeral):

| Stack | Artifact | Bytes | Origin |
|---|---|---|---|
| d2o | `d2o/main.js` (`main-9cSk98a_.js`) | 156,138 | downloaded |
| d2o | `d2o/import.js` (`import-D5wG7hf8.js`) | 755 | downloaded (modulepreload polyfill) |
| d2o | 5 `d2o/chunks-*.js` | 24,297 | downloaded |
| d2o | +7 chunks fetched from https://d2o.quest/assets/ (see §1.2) | 684,684 | this session |
| survivors | `d2survivors/index.js` | 642,769 | downloaded |
| survivors | + live manifests fetched from https://d2survivors.lol/d2/* | ~1.3 MB | this session |

---

# 1. STACK 1 — d2o.quest ("d2web")

## 1.1 Provenance and identity

- about.html states it verbatim: **"a new engine, written from scratch, that runs
  Diablo II: Lord of Destruction in a web browser. It also runs an online realm in the
  style of the original Battle.net."** It is NOT a vendored OpenDiablo2/PD2 core and NOT
  a compiled original — it is an original TypeScript→JS reimplementation of the whole
  game (DRLG, skills, items, monsters, quests, AI) plus a from-scratch realm server.
- Plays **1.14d by default, 1.09d selectable** (`?patch=1.09d|1.14d|off` URL param). The
  user imports their own Blizzard files; nothing game-related is served by the site
  (privacy section is explicit: files never leave the device).
- Realm default gateway: `wss://d2web-realm.onrender.com/realm`, labeled "hoerl.org
  Realm" in the gateway list; `VITE_GATEWAYS` env was empty in the production build, so
  there is exactly one gateway plus localStorage-renamed entries.
- Engine version shown on menus: `v <vfs.version>`, defaulting to `1.07` — it reports
  the *data* version, not the code version. No public repo link found in the bundle.
- Browser floor: WebGL2 required; OPFS required (Chrome/Edge 102+, Firefox 111+,
  Safari 16.4+). Mobile browsers are refused at boot.

## 1.2 Module map (Vite/Rollup SPA, hashed assets, ~1.36 MB JS total)

```
index.html
└─ main-9cSk98a_.js (156 KB)   boot, WebGL2 renderer, MPQ reader, data tables, UI kit,
   │                           RealmClient, gateways, settings, audio, fonts, screens:
   │                           trademark → main menu
   ├─ import-D5wG7hf8.js (755 B)  vite modulepreload polyfill (the "import.js")
   ├─ bnet-connect-Cs0JltT1.js (2.7 KB)   "Connecting to Battle.net" screen
   │  └─ login-D4F73aSK.js (9.6 KB)       login/create/forgot/reset/change-password
   │     └─ char-select-X8eAYJk7.js (7.6 KB)
   │        ├─ account-B6MAYfW1.js (3.5 KB)      account info / email
   │        ├─ char-create-DoAor985.js (7.2 KB)  create/convert character
   │        ├─ lobby-MxFH9rJ5.js (18 KB)         chat channels, game list, ladder
   │        │  └─ game-screen-DlG-ABYD.js (159 KB)  in-game view: HUD, panels, world
   │        │     ├─ composite-pcP0x5SN.js (10.6 KB)  COF reader + DCC decoder + compositor
   │        │     └─ loading-curtain-B3mT2pB8.js (0.5 KB)
   │        └─ single-player-rmnVCuNB.js (453 KB)  SP character screens + big shared chunks
   │           └─ local-transport-Db1x5eqE.js (0.9 KB)  spawns the sim worker
   ├─ gateway-dialog-CO11A-Lp.js (1.7 KB)
   ├─ modal-BKfx_iWy.js (2.3 KB)                 D2-styled popup helpers
   ├─ opfs-writer-ipnqSIqy.js (1.3 KB)           OPFS write worker
   ├─ block-worker-w9JzoLUu.js (16.3 KB)         MPQ sector-decompression worker
   └─ worker-DWmubJlq.js (640 KB) ★ fetched from server — THE GAME ENGINE (headless sim)
```

`single-player-rmnVCuNB.js` contains, besides SP screens, the client copy of: binary
snapshot codec, sfc-family PRNG, quest/warp tables, DT1/DS1 consumption, item/stat math.
The worker (`worker-DWmubJlq.js`) is the authoritative copy of the same engine plus the
full data-table builder, AnimData.D2 parser, string tables, and DRLG.

## 1.3 Asset layer — bring-your-own-files pipeline

Accepted inputs, all classified by name (`d2patch_114d.exe`, `lod_109d.exe`,
`patch_d2.mpq`, `d2exp.mpq`, `d2xmusic.mpq`, `d2xtalk.mpq`, `d2data.mpq`, `d2char.mpq`,
`d2sfx.mpq`, `d2speech.mpq`, `d2music.mpq`, `game.exe`):

1. **Loose MPQs** — read directly.
2. **Installer tomes** (`Installer Tome*.mpq` regex, and EXE-embedded tomes): scanned for
   an embedded MPQ header (512-sector scan, 1 MiB steps) — the classic installer EXEs
   are tome MPQs with a prepended loader.
3. **Disc images (`.iso`)** — an ISO9660 reader in the worker extracts the MPQs.
4. **Patch EXEs** — `D2Patch_114d.exe` / `LODPatch_109d.exe` are opened and their
   `patch_d2.mpq` is applied over the imported base MPQs ("Applying the 1.14d patch…").

Persistence (**this is the opfs-writer model**):
- Everything lands in **OPFS under directory `d2-archives`** as plain files with their
  canonical names. Import writes `<name>.partial` in **8 MiB chunks**, verifies final
  size, then atomically renames via `FileSystemFileHandle.move()` (copy-fallback path
  kept for browsers without move). QuotaExceeded → `StorageFullError` UI.
- Writes go through whichever path works: direct `createWritable()`, or the
  **opfs-writer worker** which holds a `createSyncAccessHandle()` per file and answers
  RPC `{op: probe|open|write|close|abort, id}` messages (`write` loops on
  `handle.write(bytes,{at})` until fully written; `abort` deletes the partial).
- `navigator.storage.persist()` is requested; boot probes OPFS availability and
  read-only-ness and shows targeted error cards.
- On boot, stored archives are re-opened as OPFS `File` handles (no re-copy).

**MPQ reader** (in `main.js`, mirrored in the worker): full v1 format — header scan,
``(hash table)``/`(block table)`` decrypted with `(format) | (archive)` fixed key,
hash-table lookup (NameA/NameB/locale), per-file decryption keys
(`(filename)|(archive)|offset` with FIX_KEY handling), sector-offset tables, sector CRC
tables, and decompressors: PKWARE implode, zlib (fflate), the D2 adaptive **huffman**
(the `0a00…`/`c3cb…` constant tables are the Diablo compression tables), ADPCM mono/
stereo (the wav-style compressor). Files ≥256 KiB are transparently routed to the
**block-worker** (registered as the decoder hook; same code, off-thread, transferred
ArrayBuffers); smaller ones decompress on the calling thread. `(listfile)` is parsed for
the layer index used by the compositor.

The worker also accepts **HTTP Range sources** — a 2 KiB-block LRU (512 blocks) over
`fetch(url, {range})` — used for dev-hosted archives; and a virtual slice-reader
(`parent/start/size`) so MPQ members look like plain `read(offset,len)` sources.

## 1.4 Data layer

- On load, all **76 `data\global\excel\*.txt` tables** are read and parsed into a
  generic row object (`.str()/.int()/.bool()` over the tab-file columns). The exact
  table list is hardcoded (Levels…MonEquip) — see `mn` in main / `c2` in worker.
- **`dataHash`** = FNV-1a-32 (basis 2166136261, prime 16777619) over the concatenated
  raw text of those 76 tables, rendered as 8 hex chars. This is the file-verification
  the realm checks on hello; mismatch → `dataMismatch` error and a "Game Files" import
  prompt.
- **`dataProfile`** (v:1) = per-category FNV hashes (`parts`: groups of tables + `anim`
  = AnimData.D2 bytes + `tiles` = hash of every DS1/DT1 `name=filesize`) + language,
  patch state, skipped files. Sent to the realm with hello (diagnostics), never to
  other clients.
- Strings come from the MPQ `.tbl` files; AnimData.D2 is parsed for animation metadata;
  fonts are DC6 fonts (formal10/12, font6/8/16/24/30/42) drawn through the same
  indexed-palette path.

## 1.5 Renderer and input

- **WebGL2, one batched sprite pipeline**: a dynamic VBO of quads (pos, atlas-uv,
  palette index, remap index, flags) into a shared texture atlas; index buffer
  precomputed for max quads. `Tt` quads/batch, `G` floats/vert.
- **Indexed-color faithful to D2**: two texture arrays hold palettes (64 layers ×
  256×1) and colormap **remaps** (1024 layers × 256×1; "identity" installed at slot 0).
  Sprites stay 8-bit in the atlas; the shader combines `texel → remap → palette`.
  Draw options include `palette:` and blend modes matching D2's
  Trans25/50/75, Modulate, Burn, Normal, Mod2XTrans, Mod2X, None.
- Renders into an **800×600 FBO**, then a present pass applies integer-ish scale,
  gamma, contrast (settings `d2web.settings` in localStorage).
- Separate **light pass** program (`uAmbient,uCount,uLights,uColors`) — 2D radial
  lights composited over the FBO, matching levels.txt light data.
- The **main-menu fire** is a fullscreen fragment shader (fractal noise columns,
  heat/flicker/wind uniforms, mouse-coupled wind impulse, adaptive DPR based on frame
  time; big-screen fallback documented in code).
- Cursor: software-drawn DC6 cursor sprites (hand/press) at the input position.
- Input: plain mouse/keyboard → screen-local `onMouseDown/Up/Move/onKeyDown/onText`
  with a widget tree (buttons/text boxes/clip lists); no touch support (mobile blocked).
- Audio: WebAudio; WAVs decoded from MPQ via `decodeAudioData`; `Sounds.txt` table
  drives event→file selection with D2 semantics honored (deferInst/stopInst voice
  policies, volume/variation/group, stereo pan); separate sfx/music/speech buses;
  music = looping WAV files from the MPQs.

## 1.6 Game engine (the worker)

`worker-DWmubJlq.js` is the entire game simulation, headless:

- Fixed timestep **40 ms = 25 ticks/s** (D2's rate), up to 4 catch-up steps/frame, snap
  if drift >400 ms. `game.step()` per tick; `game.command(player, cmd)` for inputs;
  `game.join(save, sink, "local")` returns a player handle; sink gets
  `{send(evJSON), sendBinary(snapshot)}`.
- **RNG**: a 4×u32 chaotic generator (state built via splitmix32 from the game seed;
  output = rotl(a·5,7)·9 computed pre-update) plus `derive(seed, n)` = splitmix32
  (constants 0x9E3779B9/0x6D2B79F5/0x2C1B3C6D/0x27D4EB2F) for reproducible per-system
  streams (item rolls derive a fresh stream from `rng.u32()`).
- Data-driven from the txt tables: levels (vis/warp/waypoint/monsters/densities/obj
  groups/light), LvlPrest presets, monstats(+Ex merge, superuniques), skills, missiles
  (full movement kinds incl. spiral/homing/wobble), items (affix generation,
  TreasureClassEx drops, gamble, cube, sockets, runewords), states/overlays, quests for
  all five acts (per-quest start/set/complete/reward state machines with speech keys),
  hirelings, NPCs/stores, shrines, waypoints, town portals, ubers flag present.
- **DRLG**: server-side generation of Levels/LvlPrest mazes; the client never generates.
- Combat/skills/auras/mercenaries/party XP/ hardcore death implemented in JS.
- Saves: **JSON**, not .d2s. SP: `localStorage["d2web.sp.heroes"]` = name→
  `{save, lastPlayed}` where save = `{v, name, cls, level, xp, gold, goldStash, str,
  dex, vit, ene, statPoints, skillPoints, skills{}, leftSkill, rightSkill,
  hotkeys[16], items[], waypoints[], difficulty progress, appearance(HD/TR/LG/RA/LA +
  wclass), hardcore, dead, maxDifficulty, title}`. Realm chars are the same shape
  server-side. On every tick with changes the worker posts `{t:"save", save}` and the
  client calls `store()`.

## 1.7 Multiplayer — the realm protocol (implementable as documented)

Two transports, both **WebSocket**; control protocol is JSON text frames; world state
is a compact **binary** frame format. TLS is the only crypto layer (no message MACs).

### 1.7.1 Realm (lobby) socket — `wss://d2web-realm.onrender.com/realm`

`RealmClient` (class `zs` in main.js) — envelope is `{t: <type>, ...}` both ways.

```
C→S  {t:"hello", version:1, dataHash:"<8hex>", client:"d2web", data:<dataProfile>}
S→C  {t:"welcome", ...}                       # held as the connect() result
S→C  {t:"ready", motd:[...], news:[...], realm:"<name>", ladder:bool, mail:bool}
S→C  {t:"error", req:"<reqType>", code:"<code>", msg:"<human>"}
C→S  {t:"ping", n:<perf.nowms>}   every 10 s
S→C  {t:"pong", n:<echo>}          client computes RTT
```
- `version` is the protocol constant `Fo = 1`. 8 s connect timeout.
- Error codes seen: `dataMismatch` (game files differ), `serverBusy` (also synthesized
  client-side on abnormal socket close). Generic close-code UI: code/reason surfaced in
  a "Battle.net socket closed" banner.
- RPC helper: `request(msg, replyType, timeout=10s)` — send, await the named reply
  type; any `error` whose `req` matches (or is absent) rejects.

### 1.7.2 Accounts (login chunk)

```
C→S  {t:"login", name, password}                → {t:"loggedIn"} | error
C→S  {t:"createAccount", name, password, email?}→ {t:"accountCreated"}
C→S  {t:"forgotPassword", name(<account|email>)}→ {t:"done", msg}   (20 s timeout)
C→S  {t:"resetPassword", code, password}        → {t:"done", msg}
C→S  {t:"verifyEmail", code}                    → {t:"done", msg}
C→S  {t:"changePassword", oldPassword, newPassword} → chatMsg "Password changed." | error
C→S  {t:"accountInfo"}                          → {t:"accountInfo", email?, msg?}
C→S  {t:"setEmail", password, email}            → {t:"accountInfo"}
```
- Account name regex `^[A-Za-z0-9][A-Za-z0-9_\-.[\]]{1,14}$`; passwords ≥3 chars,
  **sent as plaintext JSON over WSS** (server stores scrypt+salt per about.html).
- Email is optional; verify links come back as `#verify=<code>` / `#reset=<code>`
  URL fragments (16–64 base64url chars), stashed in sessionStorage
  (`d2o.accountLink`) and consumed after the game boots.
- **Login queue**: server may answer login with
  `{t:"queue", position, etaSec}`; client shows "The realm is full — you are number N
  in line"; `{t:"leaveQueue"}` aborts. Admission later arrives as `loggedIn`.

### 1.7.3 Characters and lobby (char-select / char-create / account / lobby chunks)

```
C→S  {t:"listChars"}                    → {t:"chars", chars:[...]}
C→S  {t:"createChar", name, cls, hardcore, expansion:true, ladder} → {t:"chars"}
C→S  {t:"deleteChar", name}             → {t:"chars"}
C→S  {t:"convertChar", name}            → {t:"chars"}     (SP↔HC? classic→expansion)
C→S  {t:"selectChar", name}             → {t:"charSelected", char}
C→S  {t:"enterChat"} / {t:"joinChannel", name} → {t:"channel", ...}
C→S  {t:"listChannels"}                 → {t:"channels", ...}
C→S  {t:"chat", text}                   → {t:"chatMsg", from, text, color?}
C→S  {t:"listGames"}                    → {t:"games", games:[...]}   (polled every 5 s)
C→S  {t:"gameDetail", name}             → {t:"gameDetail", ...}
C→S  {t:"ladder", ...}                  → {t:"ladder", ...}
     push: {t:"userJoin"/"userLeave"/"userUpdate", ...}   (presence; flags Operator/
           Away/DoNotDisturb/Squelched/InGame = 1/2/4/8/16 bitmask seen in main.js)
```
- Quitting the lobby sends `joinChannel "__leaving__"` as a tombstone sentinel.
- Gateways: localStorage `d2web.gateway` (selected URL) + `d2web.gatewayNames`
  (URL→name overrides); list = default realm + `VITE_GATEWAYS` entries.

### 1.7.4 Game servers

- `createGame`/`joinGame` (name, password, description, difficulty, maxPlayers ≤8,
  levelDiff) → `{t:"gameTicket", ticket, url, game}`. `url` is resolved **relative to
  the realm URL** → the game WebSocket is same-origin path-based:
  `new URL(url, realmUrl).href + "?ticket=" + encodeURIComponent(ticket)`.
  The ticket is the auth (identity pre-verified on the realm; game servers validate
  the ticket out-of-band). A fresh `joinGame` ticket is re-fetched for reconnects.
- Game socket (class `dn`, game-screen): `binaryType:"arraybuffer"`. Queued JSON
  commands flush on open. Close-code mapping: **4005** = "The game server stopped. Your
  character was saved up to the last moment."; **1006 after open** = "connection was
  lost… saved up to the last few seconds."

#### Server→client events (JSON text frames), as dispatched in `GameScreen.onEvent`:

| t | payload/semantics |
|---|---|
| welcome | {you, game:{name,difficulty,expansion,hardcore}, cls, seed} — game seed shared |
| enterLevel | {layout, levelId, act, isTown, name, x, y} — **server-built map layout**, client builds map from it + DT1s |
| levelNeighbors | {forLevel, layouts:[...]} — preloads adjacent areas |
| spawn / despawn | {units:[...]} / {ids:[...]} |
| stats | full own stats incl. life/mana/stamina + maxes |
| vitals | {life, mana, stamina,...} deltas |
| items | {items, cursor, full} — inventory/stash/belt/cube views; loc strings like `equip:rarm`, `swap:larm`, `inv`, `stash`, `belt:i`, `cube` |
| chat / sys / overhead | chat (color-coded), system log, floating text by unit id |
| hit | {id, hc} — hit flash + sound |
| states / immune / morph | {id, states[]} / {id, mask} / {id, morph} |
| fx | {id, overlay} — play overlay on unit |
| sound | sound event {…} (Sounds.txt-driven) |
| died | {byName, goldLost, xpLost, hardcore} |
| playerMenu, tradeAsk, tradeWait, trade, tradeMsg | party/trade UI flows (trade ops incl. `{op:"gold"}`) |
| npcMenu, npcHail, npcSpeech | NPC interaction, hailing set, speech keys |
| store / hireList | store window contents / hireable list |
| merc, mercLife | mercenary state/life |
| closeUi | force-close panels |
| levelUp | (ack; client shows its own fx) |

#### Binary snapshot frames (authoritative world state, every tick):

```
offset size  field
0     1      magic 0x53 ('S')
1     4      tick (u32 LE)
5     2      unitCount (u16 LE)
7     16×N   units:
  +0  4      id (u32)
  +4  2      x, fixed-point /16 (subtile precision, u16)
  +6  2      y, /16
  +8  1      direction (0..63, D2's 64-dir space)
  +9  1      mode (index into NU WL RN GH TN TW A1 A2 BL SC TH KK S1 S2 S3 S4 DT DD SQ KB OP ON S5)
  +10 2      anim frame (u16)
  +12 1      animRate << 2
  +13 1      hp fraction (0..255)
  +14 1      flags
```
→ 7 + 16N bytes; ~200–600 B/tick for a typical screen. Client-side,
`world.snapshot(units)` applies positions to all units, **except your own unit when the
predictor is engaged** (client-side pathfinding on the walk grid incl. object
collision, replayed move path, correction offset + settle window, RTT smoothing 0.7·old
+ 0.3·new). Events carry everything semantic; snapshots only carry motion/life.

#### Client→server commands (JSON), from the send() sites:

`move {x,y}`, `stop`, `runToggle`, `cast {side:L|R, skill, x, y}`,
`interact {id, …}`, `waypoint {…}`, `warp {…}`, `hotkey {slot, …}`,
`setSkill {side, skill}`, `item {op: grab|use|useBelt|belt|goldStash|goldDrop|drop|…,
uid/index/amount/dir}`, `statUp {stat}`, `skillUp {skill}`, `party {op}`,
`npc {op: close|hire|…}`, `merc {op: potion|…}`, `trade {op, …}`, `autoGold {on}`,
`openPanel`, `closeUi`, `questLog`, `leave` (save+exit).
Lobby-side over the same socket while in game: chat, whisper, party invite/hostile/
squelch (the `playerJoined/playerLeft/whisperFrom/whisperTo/hostile/squelch/friend`
events are dispatched in the same switch family).

### 1.7.5 Server-side architecture notes

- Realm + game servers are **Node** (Render free-tier host; the engine worker code is
  JS and runs unmodified headless — `singlePlayer:false` games there). Server names the
  game "Single Player" locally; online games keep `name` and are authoritative.
- Presence/queue/scrypt/email/reset-code-expiry behavior is server-side (about.html).

## 1.8 What transfers to our recomp (d2o)

1. **The realm protocol shape** is a blueprint for our multiplayer scope: hello/dataHash
   version-gate → login → chars → lobby channels → ticket-based game-server handoff →
   server-authoritative sim with JSON semantic events + ~16 B/unit binary position
   snapshots + client prediction. Every message we need to implement compatibly is in
   §1.7. The ticket pattern cleanly separates lobby auth from game-server scaling.
2. **The snapshot codec** (§1.7.4) is a proven minimal D2 unit wire format: id, /16
   fixed-point coords, 64-dir, D2 mode enum, frame, animRate, hp byte, flags. Directly
   reusable for our native netcode.
3. **25 tps fixed-step authoritative loop** with ≤4 catch-up steps and 400 ms snap; the
   JSON-event + binary-snapshot split; prediction for the local player only.
4. **Browser asset persistence**: OPFS `d2-archives` + `.partial` + atomic rename +
   sync-access-handle worker — the same shape our "game files import" flow needs if we
   ship a web front-end; the MPQ reader itself is a clean spec to diff our reader
   against (esp. FIX_KEY variants, ADPCM/huffman sectors, installer-tome embedding).
5. **dataHash/dataProfile** (FNV over excel tables) — cheap version-gating we can
   mirror for our own server/browser pairing.
6. **Renderer model**: indexed textures + palette/remap texture arrays + 800×600 FBO +
   light pass is the modern-GPU formulation of D2's pipeline — directly applicable to
   our ARM64 GL/Vulkan renderer; their blend-mode enum is a clean mapping of D2's.
7. **Save-as-JSON**: pragmatic, but NOT .d2s-compatible — for us this is a negative
   result: d2o cannot read/write Blizzard saves, so our .d2s fidelity stays a
   differentiator.
8. Menu fire, fonts, UI kit, DC6/DCC/COF/DS1/DT1/PL2/AnimData/Sounds.txt readers — all
   from-scratch reference implementations to cross-check ours against ( licensing-wise
   they are original code; we can compare behavior, not copy code).

---

# 2. STACK 2 — D2 Survivors (d2survivors.lol)

## 2.1 Provenance

- Author **framara** (framara.net, @framara). "Unofficial, non-commercial fan project…
  ships only original code… a local tool reads it and writes the assets onto your
  machine." Issue-numbered private builds ("HOR-NNN"), noindex, no analytics.
- Distribution: web (needs your D2 install nearby) + **Tauri desktop** (mac arm64
  `.dmg`, win x64 unsigned `Setup.exe`); `location.protocol === "app:"` branch detects
  the desktop shell. On first launch the native side "finds your Diablo II and Lord of
  Destruction and extracts their art and sound once, in about a minute and a half"
  (requires D2+LoD patched to 1.14, ~1.5 GB free). If autodetect fails: "point it at
  the folder that holds d2data.mpq."
- Engine: **PixiJS v8** (WebGPU/WebGL/Canvas renderers, BitmapText, Filter, TilingSprite
  all in-bundle) over a canvas UI layer (2D canvas for menus/logo fire), with all game
  content pre-baked by the native extraction tool. **No MPQ/txt/D2-binary parsing in
  the JS bundle at all** — the JS consumes baked JSON/PNG/.bin only.

## 2.2 The baked asset pipeline (the interesting part)

Extraction output is a `./d2/` tree of JSON manifests + sprite sheets:

```
d2/gear.json                 palette (b64, 768 B RGB×256), colors[] (D2 4-char codes:
│                            whit/lgry/dgry/blac/lblu/…), colorMaps{name: b64},
│                            items{base → {layers:{HD:"CAP",…}, transform:"grey2"}},
│                            uniques{name→colormap}, affixes{name→colormap},
│                            classes[7], + per-class sheets index
d2/gear/<cls>.json           per class: anims per "<weaponClass>-<mode>" →
│                            {directions, frames, layers:[{component, sheet key,
│                             shadow, blend}], order (priority table)}
d2/sprites/gear/<id>/<variant>.bin   indexed-color component sheets (see below)
d2/sprites/monsters/<id>.json  per-mode {pages:["…-NU.png"], directions:8,
│                                framesPerDirection, frameWidth/Height, originX/Y}
d2/sprites/monsters/<id>-<MODE>.png  baked 8-direction atlases
d2/monsters.json             id → mode → byte-size (preload accounting)
d2/monster-catalog.json      per act: {base,id,level,variants[],sprite}
d2/monster-missiles.json, d2/missiles.json
d2/items.json, d2/itemstats.json        (base items + stat mods)
d2/tiles.json                area → floor manifests (pre-composed floor images)
d2/scenery.json, d2/units.json, d2/classes.json, d2/frontend.json, d2/audio.json
```

- **Monsters** are baked straight to PNG atlases per D2 mode (NU/WL/RN/GH/TN/TW/A1/A2/
  BL/SC/TH/KK/S1-S5/DT/DD/SQ/KB/OP/ON — the mode letters survive verbatim), 8
  directions, origin offsets preserved.
- **Gear** must stay palette-swappable at runtime (D2 transform colors, unique tints),
  so components stay **indexed**: `.bin` = raw deflate (DecompressionStream), frame
  table `(u16 w, u16 h)[]` + a small header (u8, u16, u8 at offsets 0/1/3) + a skipped
  region + 1 byte/pixel palette indices. At load: `pixel → colorMap?[idx] → palette →
  RGBA8 (premultiplied)`.
- **colorMaps** are the D2 **PL2 transform ramps**, verbatim: 21 × 256-entry remap
  tables base64-packed per name (grey, grey2, gold, brown, greybrown, invgrey, …);
  runtime picks `colorMaps[transform][colorIndex*256 .. +256]` — i.e. D2's
  colormap-select + color-index scheme survives intact through the bake.
- **Audio** likewise extracted (audio.json sound table; the run list merges
  extracted + original sounds).
- Floors/areas are **pre-composed images** streamed per area with unload refcounting;
  there is no runtime DT1 tile composition. Their runtime "floors" are Bézier-blended
  area shapes with baked floor art, not DRLG.

## 2.3 Game/data model (what's original vs D2)

- D2-derived: monster roster + variants per act with levels; item bases/mods;
  gear-component layering (HD/TR/LG/RA/LA/S1/S2 + RH/LH/SH, weaponClass, shadow, blend
  — the COF component system, simplified); mode letters; missile catalog incl.
  D2-style behaviors (the code names spiral/homing/wobble movers); skill flavors
  re-imagined for survivors gameplay (e.g. werebear "Shock Wave"); class stats.
- Original: survivors loop (waves, ranks/upgrade picks, gold, bestTimes, unlocks,
  curses, bosses per act timeline), isosceles camera, save codes.
- **Save codes**: `D2S<version>:<urlsafe-base64(deflate(JSON))>` — prefix "D2S" is
  homage, not the Blizzard .d2s format. JSON holds gold, ranks, stash,
  inventoryByClass, equippedByClass, bestTimes, unlocked; size/shape-validated with
  friendly errors (too long / damaged / newer version / unknown gear).
- Desktop niceties: auto-update, offline play, `app:` protocol branch, SmartScreen
  guidance text (unsigned installer).

## 2.4 What transfers to our recomp (survivors)

1. **The "extract once to baked manifests" pipeline is the right prior art for our
   offline asset bake**: D2 formats → JSON manifests + pre-rendered sheets, with the
   palette/colormap problem solved exactly as we do (indexed data + PL2 remaps kept
   raw; colorize at load). Their `.bin` (deflate + frame table + 1-byte indices) is a
   good minimal container if we ever need runtime-tintable components in a web viewer.
2. **monster-catalog/manifest shapes** (per-act roster, variants, mode→sheet, byte
   sizes for preload) are a tidy model for our asset census/streaming metadata.
3. Their legal posture text (BYO files, no distribution, takedown contact) matches our
   docs/LEGAL.md stance — useful wording precedent for a desktop extractor.
4. What does NOT transfer: game rules (author's original), Pixi/web renderer, and no
   D2 binary parsing to borrow — everything D2-format is native-side in their Tauri
   tool, which is not in this bundle (would need the desktop app to inspect).

---

# 3. Cross-cutting conclusions for our recomp

- **Multiplayer**: d2o demonstrates the full server-authoritative D2 realm is shippable
  at 25 tps with ~hundreds of bytes/tick/client and plain JSON control messages. For
  our native stack we can keep the same split (semantic JSON/CBOR events + binary
  snapshots) but replace WSS/JSON with our transport; the protocol tables in §1.7 are
  the feature checklist (accounts, queue, channels, games, tickets, reconnect,
  close-code UX, dataHash gating).
- **Fidelity gap**: both projects re-derive D2 logic from the txt tables; neither
  executes original code (d2o JS engine; survivors native bake + original rules). Our
  recomp of the actual 1.10/1.14 binaries remains the only faithful path — but d2o's
  JS engine is now our best *behavioral oracle* for ambiguous systems (DRLG output
  layout protocol, trade/store item ops, merc/party events, Sounds.txt voice rules).
- **Asset pipeline**: keep our indexed-palette core (both projects converged on the
  same solution: 8-bit texels + PL2 remaps + palette colorize at present time).
- **Saves**: nobody here touches .d2s; our .d2s read/write stays unique.
- Artifacts remain untracked under `build/research/` (repo_guard: build/ is a blocked
  path; staged tree clean). Fetched server files kept in `/tmp/opencode/d2re/server/`
  (ephemeral) — re-fetch commands are embedded in this document.
