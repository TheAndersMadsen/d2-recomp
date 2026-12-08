# REPOINT_114D Live Audit (V6 Game-Control & V7 Gameplay / Save-Reload)

**Lane:** `w94-ctl114d`  
**Target:** Diablo II: Lord of Destruction **1.14d** (`Game.exe` SHA-256 `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`, `libgame114d.a` `68c61c69…`, 14,886 dispatch targets, 371/371 IAT imports bound)  
**Host:** Linux aarch64 (`m1box`), native lifted execution via `platform/host/boot_probe.c`  
**Evidence directory:** `build/w94-100pct/ctl114d/`

---

## 1. Summary

All **REPOINT_114D V6** live game-control checks (7/7) and **REPOINT_114D V7** gameplay, clean save-exit, `d2s.c` byte-exact round-trip, and fresh-sandbox reload checks **PASSED** on live lifted 1.14d `Game.exe`:

- `platform/host/boot_probe.c`: Added `--game-version 1.14b|1.14d` (default `1.14b`, auto-detecting `1.14d` when `--entry` is `0x00682985` or `0x0068c8a5`) backed by a runtime `ctl_addrs` table while keeping all existing 1.14b `#define CTL_*` constants intact. Compiles cleanly with `-std=c11 -O1 -g -Wall -Wextra -Werror` under both GCC 16.1.1 and Clang 23.1.5.
- `tools/fleet/gamectl.py`: Added `--game-version 1.14b|1.14d` (default `1.14b`) consuming `tools/fleet/game_control_addrs.get_table(version)` while preserving the 1.14b reference checks in `tools/fleet/test_game_control_addrs.py` (13/13 PASS).
- **V6 Live Audit:** All 7 live address/API groups (`GetPlayerUnit`/`GetUnitX`/`GetUnitY`, `ViewportY`/`ViewportX` Y-first, `ClientUnitHash`, `ObjectClassDesc`, `ClickModeTable`/`HoverStateBlock`/`ClickMapBlocked`, `ServerGameRegistry` → `Game*` → server hero unit, and `walkto` via `gamectl.py --game-version 1.14d`) verified live in Rogue Encampment.
- **V7 Gameplay, Save & Fresh-Sandbox Reload:** `FleetHero` (Level 1 Barbarian) walked in Rogue Encampment, opened Inventory (`I`) and Character (`C`) panels, saved and exited cleanly (`ExitProcess(0)`, `rc=0`, `quiesce=ok`, `unresolved=0`), produced a valid 980-byte v96 `FleetHero.d2s` that parsed and round-tripped **byte-exact** through `runtime/src/d2s.c`, and reloaded cleanly in a **fresh 1.14d sandbox** where it walked again and saved cleanly a second time (`ExitProcess(0)`, byte-exact `d2s.c` round-trip, same `map_id=0x1247d34b`).
- **Scope note:** Blood Moor (Act 1 Level 1 → Level 2) crossing / combat kill was not attempted in this bounded audit run; V6 and V7 Rogue Encampment movement, UI panels, clean save/exit, and fresh-sandbox reload were demonstrated end-to-end with screenshots.

---

## 2. V6 Live 1.14d Game-Control Audit (`run_v6`)

Booted 1.14d from a fresh sandbox using `metadata/boot/single-player-create.txt` into Rogue Encampment (`FleetHero`, Barbarian) with `control.fifo` attached (`build/w94-100pct/ctl114d/run_v6/`):

| # | Check | 1.14d Address(es) | Live Measured Result | Status |
|---|---|---|---|---|
| 1 | `GetPlayerUnit` / `GetUnitX` / `GetUnitY` + `pPlayerUnit` | `0x463de0`, `0x45adf0`, `0x45ae20`, `0x7a6a70` | `pPlayerUnit = 0x7e422500` (matches `*(0x7a6a70)`), `type=0`, `classid=4` (Barbarian), `unit_id=1`, `mode=5`, spawn `(3993, 5228)` | **LIVE-VERIFIED** |
| 2 | `ViewportY` / `ViewportX` (Y-first) / `CameraZ` + getters | `0x7a5208`, `0x7a520c`, `0x7a5214`, `0x45afb0`, `0x45afc0` | `ViewportY = 73492` (`0x11f14`), `ViewportX = -20160`, `CameraZ = 0`; `GetMouseYOffset() == 73492`, `GetMouseXOffset() == -20160` | **LIVE-VERIFIED** |
| 3 | `ClientUnitHash` walk (types 1 & 2) | `0x7a5e70` | Enumerated **7 NPCs** (Warriv `155` at `(3990,5231)`, Kashya `150` at `(4016,5231)`, Charsi `154` at `(3958,5220)`, Gheed `147` at `(3956,5278)`, 3 Rogue Guards `152`) and **17 objects** (Waypoint `119` at `(4019,5209)`, Stash `267` at `(3986,5229)`, Campfire `39` at `(3997,5242)`) | **LIVE-VERIFIED** |
| 4 | `ObjectClassDesc` array & count | `0x96d470` (base), `0x96d474` (count) | `base = 0x01e79d48`, `count = 573`, `entry[119]` token = `"Waypoint"` | **LIVE-VERIFIED** |
| 5 | `ClickModeTable`, `HoverStateBlock`, `ClickMapBlocked`, `AlwaysRun`, `MouseY`/`MouseX` | `0x7a27c0`, `0x7a6a78`, `0x7a5264`, `0x7a0660`, `0x7a6aac`, `0x7a6ab0` | `ClickModeTable[0..5] = [1, 0, 0, 0, 0, 0]`, `ClickMapBlocked = 0`, `AlwaysRun = 0`, `Mouse = (320, 240)`, `Hover = (id=7 [Warriv], type=1, active=1, lock=0)` | **LIVE-VERIFIED** |
| 6 | `ServerGameRegistry` → `Game*` → server hero unit | `0x7a0690`, `0x882d38`, `0x883d38`, `Game+0x1120` | `*(0x883d38) == 0x007a0690` (matches `ServerGameRegistryObj`), active handle `260438384` at slot 0 → `Game* = 0x7e44007c` → server hero `0x7e512500` (`type=0`, `unit_id=1`, matches client hero) | **LIVE-VERIFIED** |
| 7 | `gamectl.py --game-version 1.14d --demo --no-tail` + `walkto` | `boot_probe.c` `g_ctl_114d` (`0x643260`, `0x7a5208`, `0x7a520c`) | `gamectl.py` exited `rc=0`; `read`/`write`/`call 0x45afb0` demo matched `0x00011f14`; `walkto 4003 5221` projected `(sx=672, sy=300)` and walked hero `(3993, 5228) → (4003, 5220)` (`ARRIVED`, dist 1 subtile) | **LIVE-VERIFIED** |

---

## 3. V7 Gameplay, Save-Exit & Fresh-Sandbox Reload Cycle

### 3.1 Initial Create, UI, Movement & Clean Save-Exit (`run_v6`)

- Opened Inventory (`key I`, `10-v7-inventory.png`) and Character screen (`key C`, `11-v7-charscreen.png` showing `FLEETHERO / BARBARIAN`, Level 1, Life 55/55, Mana 10/10).
- Opened Pause Menu (`key ESCAPE`, `12-v7-pause-menu.png`), clicked **SAVE AND EXIT GAME** `(400, 260)` (`13-v7-after-save.png`), then clicked **EXIT DIABLO II** `(400, 502)`.
- Guest exited cleanly: `EXIT process-exit`, `rc=0`, `TEARDOWN quiesce=ok`, `STATS import_calls=136086099 shim_calls=136086097 unresolved=0`, `presents=2075`.
- Saved files in `run_v6/sandbox/Diablo II/Save/`:
  - `FleetHero.d2s`: **980 bytes**, SHA-256 `339fc15e36bc452c12248b1b2e105f1358114f9355d861b297df6248ccac58dd`
  - `FleetHero.key`: 1,142 bytes, SHA-256 `5cf8409c618518d291841a15c58c9543009b004618b99ed07fa29d4387455c20`
  - `FleetHero.map`: 24 bytes, SHA-256 `1f0486e88125ecce8efd2e579ae113f9b003a3587e9e5fdaa5bd14d26349201e`
  - `FleetHero.ma0`: 4,914 bytes, SHA-256 `4a0e0f7740268b7f2254125e1c0a1d74c74fcd3f2a979c6ff8cddd36b860c9a9`
- `runtime/src/d2s.c` + `d2s_itemdb.c` verification (strict + `D2R_D2S_PARSE_REJECT_UNKNOWN_ITEMS` against 1.14d `patch_d2.mpq` excel tables):
  - `VERIFY rc=0 (ok) len=980 checksum=0x905ac6d1`
  - `PARSE rc=0 (ok) version=96 name=FleetHero class=4 level=1 stats=11 items=8 map_id=0x1247d34b`
  - `ROUNDTRIP written=980 orig=980 byte_exact=1`

### 3.2 Fresh-Sandbox Reload, Walk & Second Save-Exit (`run_v7_reload`)

- Copied the 4 save files (`.d2s`, `.key`, `.map`, `.ma0`) into a brand-new 1.14d sandbox (`build/w94-100pct/ctl114d/run_v7_reload/sandbox/Diablo II/Save/`).
- Booted 1.14d with `metadata/boot/single-player-load.txt`: character list showed `FLEETHERO / LEVEL 1 BARBARIAN / EXPANSION CHARACTER` (`01-hero-list.png`), loaded cleanly into Rogue Encampment (`pPlayerUnit=0x7e202500`, `pos=(3987, 5228)`).
- Issued `walkto 3995 5236` (`sx=400, sy=404`) → hero walked to exact target `(3995, 5236)` (`07-v7-reload-moved.png`).
- Saved and exited cleanly (`EXIT process-exit`, `rc=0`, `quiesce=ok`, `unresolved=0`, `presents=1545`).
- Re-saved `FleetHero.d2s`: **980 bytes**, SHA-256 `9fa56e0d75cf2b7e54efa001b3701ee5f6fe2cc34fb47b04c48fe990806adc57`, `VERIFY rc=0`, `checksum=0x8c168654`, `version=96`, `map_id=0x1247d34b` (preserved), `ROUNDTRIP byte_exact=1`.

---

## 4. Verification & Evidence Artifacts

- Unit tests: `python3 -m unittest -v tools/fleet/test_game_control_addrs.py` — **13/13 OK**.
- Compiler checks: `platform/host/boot_probe.c` compiles with 0 warnings under GCC 16.1.1 and Clang 23.1.5 (`-std=c11 -O1 -g -Wall -Wextra -Werror`); `tests/astra_live_input/live_input_test.c` passes 11/11 cases under GCC plain, GCC ASan+UBSan, and Clang plain.
- Screenshots (PNGs):
  - `build/w94-100pct/ctl114d/run_v6/png/` (`00-menu.png` … `13-v7-after-save.png`)
  - `build/w94-100pct/ctl114d/run_v7_reload/png/` (`00-menu.png` … `09-v7-after-save.png`)
- Structured audit JSON:
  - `build/w94-100pct/ctl114d/run_v6/audit_results.json`
  - `build/w94-100pct/ctl114d/run_v7_reload/audit_results.json`
