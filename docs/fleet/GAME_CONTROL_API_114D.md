# GAME_CONTROL_API_114D — the 1.14d game-control address table

> ## Status: BODY-VERIFIED (STATIC) — AWAITING V5/V6 LIVE BOOT VERIFICATION
> Every row in this table is **KNOWN** (PE header) or **BODY-VERIFIED**
> directly against the analyzed 1.14d `Game.exe` (`631066c1…`, Ghidra program
> `/Game114d.exe-af0ea9`) in read-only Ghidra MCP, paired 1:1 against the
> pinned 1.14b `Game.exe` (`0680e266…`, `/Game.exe-11e940`). **Zero rows are
> `RULE-CANDIDATE` or `TO DERIVE`.**
>
> **Honest limit:** no 1.14d guest has booted yet, so **zero 1.14d rows are
> `LIVE-VERIFIED`**. Live sandbox confirmation (REPOINT_114D_PLAN.md §6 V5–V7)
> remains the gate before flipping any default away from 1.14b (two-lane rule,
> plan R4).

Updated by lane `w93-addr114d` (REPOINT_114D_PLAN.md §3 step 4). Supersedes the
stage-2 unverified candidate table and delivers the versioned module
[`tools/fleet/game_control_addrs.py`](../../tools/fleet/game_control_addrs.py)
and its test suite
[`tools/fleet/test_game_control_addrs.py`](../../tools/fleet/test_game_control_addrs.py).
Companion to [GAME_CONTROL_API.md](GAME_CONTROL_API.md) (the live-verified
1.14b table).

## 0. Status vocabulary & key delta findings

| status | meaning |
|---|---|
| **KNOWN** | Measured directly from the PE header (`AddressOfEntryPoint` `0x682985`), independent of any shift rule (also body-verified in Ghidra) |
| **BODY-VERIFIED** | Derived and confirmed directly from decompiled/disassembled 1.14d function bodies in `/Game114d.exe-af0ea9` matched 1:1 against 1.14b `/Game.exe-11e940`; verified in the expected PE section of `priv/game/1.14d/Game.exe` |
| **LIVE-VERIFIED** | Confirmed against a running guest in the sandbox (V6 — applies to 1.14b runs 28–80; **0 rows in 1.14d until V6 passes**) |
| **RULE-CANDIDATE** | Inferred only from a section-shift heuristic with no body or live confirmation (**refused by default** by `game_control_addrs.py`; **0 rows remain**) |

### Critical delta findings (why body verification is mandatory)

1. **`.data` shift is PIECEWISE, not uniform across the whole section (plan R2):**
   - **D2Client `0x79xxxx` band** (12 globals: `0x7986e8` through `0x79eb38`,
     including the static game registry object `0x798718` and the diagnostic
     twin hash `0x79d2f8`): exact delta **`+0x7f78`**.
   - **D2Game `0x87xxxx` and D2Common `0x96xxxx` bands** (`0x87ad78`, `0x87bd78`,
     `0x9654b0`): exact delta **`+0x7fc0`** (`+0x48` bytes higher than
     `+0x7f78`). A `.data`/`.bss` region between `0x79eb38` and `0x87ad78` grew
     by `0x48` bytes between 1.14b and 1.14d.
   - **`.rdata` constant table** (`0x6e23d8` -> `0x6e10e0`): exact delta
     **`-0x12f8`**.
2. **Two stage-1/2 candidate errors caught and corrected:**
   - `client_unit_hash_base` (`0x79def8` in 1.14b): stage-1/2 listed `0x7a6e70`
     (a `+0x1000` arithmetic typo; zero xrefs in 1.14d). The actual `+0x7f78`
     sum and body-verified 1.14d address (in `0x463990`) is **`0x7a5e70`**.
   - `object_class_desc_array` (`0x9654b0` in 1.14b): stage-1/2 predicted
     `0x96d428` via `+0x7f78` (zero xrefs in 1.14d). The body-verified 1.14d
     address (in `0x640e90`) is **`0x96d470`** (with count at `0x96d474`, delta
     `+0x7fc0`).
3. **Code deltas are NON-uniform (plan R3):**
   - D2Client `0x44xxxx`–`0x46xxxx`: `+0x47c0` to `+0x49e0`
   - D2Client `0x47dxxx` (interact drainer/executors): `+0x4190` to `+0x41d0`
   - D2Game `0x52xxxx`–`0x55xxxx`: `+0x1fa0` to `+0x25d0`
   - D2Common `0x62xxxx` (statlist): `-0x280` to `-0x260`
   - D2Common `0x64xxxx` (coords/object desc): `-0x1460` to `-0x1390`
   - CRT `0x68xxxx`: `-0x2b6d` (entry) and `-0x1dbd` (security cookie)

## 1. PE header facts (measured against `priv/game/1.14d/Game.exe`)

| fact | 1.14b `0680e266…` | 1.14d `631066c1…` |
|---|---|---|
| size | 3,590,120 B | 3,618,792 B |
| PE base | `0x400000` | `0x400000` |
| entry RVA -> VA | `0x2854f2` -> **`0x6854f2`** | `0x282985` -> **`0x682985`** |
| image size | `0x5a6000` | `0x5ba000` (`+0x14000`) |
| `.text` | `[0x401000, 0x6cc8f1)` (vsz `0x2cb8f1`) | `[0x401000, 0x6cb5a1)` (vsz `0x2ca5a1`) |
| `.rdata` | RVA `0x2cd000` (`0x6cd000`) | `[0x6cc000, 0x704a10)` (vsz `0x38a10`) |
| `.data` | `[0x706000, 0x983440)` (vsz `0x27d440`) | `[0x705000, 0x994ca4)` (vsz `0x28fca4`) |
| `.rsrc` / `.reloc` | `0x584000` / `0x586000` | `[0x995000, 0x996988)` / `[0x997000, 0x9b94fe)` |

## 2. Verified 1.14b -> 1.14d address tables (50 entries)

### 2a. Code (function) rows — `.text` (34 entries)

| key | 1.14b | 1.14d | delta | status | calling convention & verification summary |
|---|---|---|---|---|---|
| `click_map` | `0x45e4a0` | **`0x462d00`** | `+0x4860` | **BODY-VERIFIED** | `__fastcall(flag ECX, x EDX, y, type) RET 8`; matches d2bs KNOWN; 6-case dispatcher calling `0x4538d0`, `0x45aff0`, `0x463dd0`, `0x45adf0`, `0x45ae20`, `0x625480`, guarding `0x7a5264` |
| `click_map_adjust_coords` | `0x456730` | **`0x45aff0`** | `+0x48c0` | **BODY-VERIFIED** | `__fastcall(int *px ECX, int *py EDX)`; first coordinate callee of `0x462d00`; adds `0x7a5208` (Vy) and `0x7a520c - 0x7a5214` (Vx - Z), calls `0x643510` |
| `map_to_abs_screen` | `0x6446c0` | **`0x643260`** | `-0x1460` | **BODY-VERIFIED** | `__stdcall(int *px, int *py) RET 8`; matches d2bs KNOWN; `x'=(x-y)*16`, `y'=(x+y)*8` |
| `abs_screen_to_map` | `0x644960` | **`0x643510`** | `-0x1450` | **BODY-VERIFIED** | `__stdcall(int *px, int *py) RET 8`; callee of `0x45aff0`; `x'=(2*y+x)>>5`, `y'=(2*y-x)>>5` |
| `get_mouse_x_offset` | `0x456700` | **`0x45afc0`** | `+0x48c0` | **BODY-VERIFIED** | no-arg `RET -> EAX`; matches d2bs KNOWN; returns `[0x7a520c] - [0x7a5214]` |
| `get_mouse_y_offset` | `0x4566f0` | **`0x45afb0`** | `+0x48c0` | **BODY-VERIFIED** | no-arg `RET -> EAX`; matches d2bs KNOWN; returns `[0x7a5208]` |
| `get_player_unit_internal` | `0x45f5e0` | **`0x463dd0`** | `+0x47f0` | **BODY-VERIFIED** | no-arg `RET -> EAX`; returns `[0x7a6a70]`; called by ClickMap, frame loop, ticker, far-interact |
| `get_player_unit` | `0x45f5f0` | **`0x463de0`** | `+0x47f0` | **BODY-VERIFIED** | no-arg `RET -> EAX`; twin `+0x10` after `0x463dd0` (44 xrefs; followed at `0x463df0` by `IsPlayerDead` checking `*(pPlayer+0x10)==0x11`) |
| `get_unit_x` | `0x456530` | **`0x45adf0`** | `+0x48c0` | **BODY-VERIFIED** | `__fastcall(UnitAny *pUnit ECX)`; types 2/4/5 read `*(pPath+0x0c)`, others call `0x6488c0` (`*(u16*)(pPath+2)`), where `pPath = *(pUnit+0x2c)` |
| `get_unit_y` | `0x456560` | **`0x45ae20`** | `+0x48c0` | **BODY-VERIFIED** | `__fastcall(UnitAny *pUnit ECX)`; types 2/4/5 read `*(pPath+0x10)`, others call `0x648900` (`*(u16*)(pPath+6)`) |
| `get_unit_by_type_and_id` | `0x45f190` | **`0x463990`** | `+0x4800` | **BODY-VERIFIED** | `__fastcall(uint32 id ECX, uint32 type EDX)`; computes `0x7a5e70 + (type<<9)` and `id & 0x7f`, delegates to shared chain walker `0x463940` (`+0xc` id, `+0xe4` next, `+0x0` type assert) |
| `deferred_interact_arm` | `0x45bf40` | **`0x460780`** | `+0x4840` | **BODY-VERIFIED** | `__fastcall(kind ECX, pPlayer EDX, type, uid) RET 8`; guards `pPlayer!=0 && *pPlayer==0 && *(pPlayer+0x14)!=0`, writes `{1, kind, type, uid}` to `client+0x150..0x15c` |
| `deferred_interact_drain` | `0x47d470` | **`0x481600`** | `+0x4190` | **BODY-VERIFIED** | `__fastcall(pPlayer ECX)`; reads `client+0x150..0x15c`, calls `0x463990`, dispatches type 2 to `0x4815a0`; called from `0x44efa0` at `0x44f126` |
| `unit_mode_ticker` | `0x45eb90` | **`0x463390`** | `+0x4800` | **BODY-VERIFIED** | `__fastcall(UnitAny *pUnit ECX)`; called by `0x480810` `case 0` (`0x47c640` analog); re-arms `client+0x150 = 1` when `client+0x154 != 0` |
| `frame_loop` | `0x44a6d0` | **`0x44efa0`** | `+0x48d0` | **BODY-VERIFIED** | no-arg `RET -> EAX`; main client tick loop calling drainer `0x481600`, server loop `0x52fc20`, blocked-flag clearer `0x462920` |
| `frame_loop_drain_callsite` | `0x44a855` | **`0x44f126`** | `+0x48d1` | **BODY-VERIFIED** | `CALL 0x00481600` call site inside `0x44efa0` |
| `get_click_mode` | `0x44eef0` | **`0x4538d0`** | `+0x49e0` | **BODY-VERIFIED** | `__fastcall(uint32 flag ECX)`; bounds-checks `flag <= 0x25`, returns `click_mode_table[flag]` (`0x7a27c0`) |
| `clear_click_map_blocked` | `0x45e0c0` | **`0x462920`** | `+0x4860` | **BODY-VERIFIED** | no-arg `RET`; writes `0x7a5264 = 0`; sole caller is `0x44efa0` (`0x44f24c`) |
| `hover_set_unit` | `0x462620` | **`0x466de0`** | `+0x47c0` | **BODY-VERIFIED** | custom (`UnitAny *pUnit` in `EAX`); writes hover block `0x7a6a78` (`+0x00` id, `+0x14` type, `+0x1c` active), guarded by `+0x20` lock |
| `hover_update_cursor` | `0x462960` | **`0x467130`** | `+0x47d0` | **BODY-VERIFIED** | custom (`EAX`, `ESI`); reads mouse getters `0x468730`/`0x468740` and invokes `0x466de0` |
| `far_interact_dispatch` | `0x45d520` | **`0x461dc0`** | `+0x48a0` | **BODY-VERIFIED** | custom (`ctx` in `EAX`, stack `type`, `uid`); 6-case unit-type switch calling `0x640e90`, `0x461d60`, `0x460780` |
| `far_interact_is_queued` | `0x45d4c0` | **`0x461d60`** | `+0x48a0` | **BODY-VERIFIED** | stack `(type, uid)`; checks `client+0x154..0x15c == {0x13, type, uid}` |
| `interact_exec_object_gate` | `0x47d410` | **`0x4815a0`** | `+0x4190` | **BODY-VERIFIED** | custom (`unit` in `EAX`, `kind` in `ESI`, stack `pPlayer`, `type`); gates on `unit+0xc4` bit 1 (operable), calls `0x4812e0` |
| `interact_exec_send` | `0x47d110` | **`0x4812e0`** | `+0x41d0` | **BODY-VERIFIED** | custom (`pPlayer` in `EAX`, `uid` in `EBX`, stack `kind`, `type`); checks AlwaysRun flags `0x44bec0`, sends interact and clears/re-arms queue |
| `get_object_class_desc` | `0x642220` | **`0x640e90`** | `-0x1390` | **BODY-VERIFIED** | `stdcall(int classId)`; checks `0 <= classId < *(0x96d474)`, returns `*(0x96d470) + classId * 0x1c0` |
| `statlist_get_stat_inner` | `0x6251d0` | **`0x624f60`** | `-0x270` | **BODY-VERIFIED** | custom (`statlist` in `EBX`, stack `desc`); `flags+0x10` bit 31 selects FULL (`+0x48`) vs BASE (`+0x24`), calls bsearch `0x624b90` |
| `get_unit_stat` | `0x6256e0` | **`0x625480`** | `-0x260` | **BODY-VERIFIED** | `stdcall(UnitAny *pUnit, int statId, int layer)`; reads `*(pUnit+0x5c)`, indexes ItemStatCost stride `0x144`, calls `0x624f60` |
| `statlist_bsearch` | `0x624e10` | **`0x624b90`** | `-0x280` | **BODY-VERIFIED** | custom (`array_hdr` in `EAX`, `packed_key` in `EDI`); binary search over sorted 8-byte `{key, value}` records with 16-bit count at `+4` |
| `process_entry` | `0x6854f2` | **`0x682985`** | `-0x2b6d` | **KNOWN** | PE `AddressOfEntryPoint`; body-verified calling `___security_init_cookie` (`0x68c8a5`) then `___tmainCRTStartup` (`0x6827a5`) |
| `security_init_cookie` | `0x68e662` | **`0x68c8a5`** | `-0x1dbd` | **BODY-VERIFIED** | `__cdecl(void)`; VS2005 single-match library function initializing cookie `0x749de0` / complement `0x749de4` |
| `server_game_loop` | `0x52d660` | **`0x52fc20`** | `+0x25c0` | **BODY-VERIFIED** | `D2GAME_LoopGames`; called from `0x44efa0`; iterates 1024-dword `0x882d38..0x883d37`, calls `0x52e860` and `0x52d870` (`GAME_Process`) |
| `server_lock_game_by_handle` | `0x52c290` | **`0x52e860`** | `+0x25d0` | **BODY-VERIFIED** | `__fastcall(uint32 handle ECX)`; loads `[0x883d38]` (`GAME_REGISTRY`), locks `+0x50`, calls `0x52e650(this=reg, handle)`, locks `*(Game+0x18)` |
| `server_registry_find_handle` | `0x52c090` | **`0x52e650`** | `+0x25c0` | **BODY-VERIFIED** | `__thiscall(void *reg ECX, uint32 handle) RET 8`; hashes `handle & *(reg+0x24)` into 12-byte buckets at `*(reg+0x1c)`; matched node (`node+0 == handle`) IS `Game*` |
| `server_get_unit_by_type_and_id` | `0x550fc0` | **`0x552f60`** | `+0x1fa0` | **BODY-VERIFIED** | `__fastcall(Game *pGame ECX, uint32 type EDX, uint32 uid) RET 4`; `type==5 -> pGame+0x1b20`; `type<5 -> pGame + hashOffset[type] + (uid&0x7f)*4` via `0x6e10e0`, chain `+0xc` id / `+0xe4` next |

Additional body-verified helpers (context only, not required driver entries):
- `GetMouseX` / `GetMouseY` getters: `0x463f50`/`0x463f60` -> `0x468730`/`0x468740` (`+0x47e0`)
- `AlwaysRun` setter / getter: `0x447330`/`0x447340` -> `0x44be80`/`0x44be90` (`+0x4b50`)
- Registry pointer installer: `0x529a80` -> `0x52c0a0` (`+0x2620`; called at `0x44bce0` pushing `0x7a0690`)
- Twin static client-side hash lookup (recorded NEGATIVE for server hero in `wp_coldplains.py` run72): `0x45f1f0` -> `0x4639b0` (`+0x47c0`), table `0x79d2f8` -> `0x7a5270` (`+0x7f78`)

### 2b. Data global & read-only table rows — `.data` / `.rdata` (16 entries)

| key | 1.14b | 1.14d | delta | sec | status | stage-2 cand | verification summary |
|---|---|---|---|---|---|---|---|
| `viewport_y` | `0x79d290` | **`0x7a5208`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a5208` | **Y FIRST in memory** (`+0=Y`, `+4=X`); read by `0x45afb0` & `0x45aff0`; matches d2bs KNOWN |
| `viewport_x` | `0x79d294` | **`0x7a520c`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a520c` | Read by `0x45afc0` & `0x45aff0`; matches d2bs KNOWN |
| `camera_z` | `0x79d29c` | **`0x7a5214`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a5214` | Upgraded from RULE-CANDIDATE; subtracted in `0x45afc0` & `0x45aff0` (`0x7a520c - 0x7a5214`) |
| `mouse_x` | `0x79eb38` | **`0x7a6ab0`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a6ab0` | Read by `0x468730` (hover `0x467130` & click `0x44c2c0`); matches mir/d2bs KNOWN |
| `mouse_y` | `0x79eb34` | **`0x7a6aac`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a6aac` | Read by `0x468740` (hover `0x467130` & click `0x44c2c0`); matches mir/d2bs KNOWN |
| `always_run` | `0x7986e8` | **`0x7a0660`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a0660` | Written by `0x44be80`, read by `0x44be90`/`0x44bec0`/`0x44c2c0`; matches d2bs KNOWN |
| `click_map_blocked` | `0x79d2ec` | **`0x7a5264`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a5264` | Tested/set in `0x462d00`, cleared in `0x462920`; matches KNOWN anchor |
| `player_unit_ptr` | `0x79eaf8` | **`0x7a6a70`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a6a70` | Returned by `0x463dd0` / `0x463de0`; matches d2bs KNOWN |
| `click_mode_table` | `0x79a848` | **`0x7a27c0`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a27c0` | Upgraded from RULE-CANDIDATE; indexed in `0x4538d0` (`flag <= 0x25`) |
| `client_unit_hash_base` | `0x79def8` | **`0x7a5e70`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | ~~`0x7a6e70`~~ | Upgraded & **CORRECTED** (stage-1/2 typo `+0x1000`); directly used in `0x463990` |
| `hover_state_block` | `0x79eb00` | **`0x7a6a78`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | `0x7a6a78` | Upgraded from RULE-CANDIDATE; `+0x00` id (`0x7a6a78`), `+0x14` type (`0x7a6a8c`), `+0x1c` active (`0x7a6a94`) in `0x466de0`/`0x467130` |
| `object_class_desc_array` | `0x9654b0` | **`0x96d470`** | **`+0x7fc0`** | `.data` | **BODY-VERIFIED** | ~~`0x96d428`~~ | Upgraded & **CORRECTED** (`+0x7f78` rule was OFF by `-0x48`!); base `0x96d470`, count `0x96d474` in `0x640e90` |
| `server_game_registry_obj` | `0x798718` | **`0x7a0690`** | `+0x7f78` | `.data` | **BODY-VERIFIED** | *(new)* | Static SP registry object pushed at `0x44bcdb` into `0x52c0a0` (`DAT_00883d38 = 0x7a0690`) |
| `server_game_slot_table` | `0x87ad78` | **`0x882d38`** | **`+0x7fc0`** | `.data` | **BODY-VERIFIED** | *(new)* | 1024-dword game handle slots (`0x882d38..0x883d37`) iterated by `0x52fc20` |
| `server_game_registry_ptr` | `0x87bd78` | **`0x883d38`** | **`+0x7fc0`** | `.data` | **BODY-VERIFIED** | *(new)* | Pointer to game registry object loaded by `0x52e860` & written by `0x52c0a0` |
| `server_unit_hash_offsets` | `0x6e23d8` | **`0x6e10e0`** | **`-0x12f8`** | `.rdata` | **BODY-VERIFIED** | *(new)* | 5-dword table `{0x1120, 0x1320, 0x1520, 0x1920, 0x1720}` indexed by `0x552f60`; verified directly in `priv/game/1.14d/Game.exe` `.rdata` |

### 2c. The read-order lesson (carried verbatim — plan R8)

> Exact pixels: `(wx-wy)*16 - ViewportX, (wx+wy)*8 - ViewportY` — the
> pair lives at 0x79d290: **+0 = ViewportY, +4 = ViewportX (the doc's
> older table lists them X-first; the READ order is Y,X).**

1.14d keeps the identical memory layout: **`0x7a5208` = ViewportY,
`0x7a520c` = ViewportX** — read Y first. `tools/fleet/game_control_addrs.py`
enforces `viewport_y + 4 == viewport_x` in its test suite and emits
`CTL_VIEWPORT_Y` before `CTL_VIEWPORT_X` in C headers.

### 2d. Struct offsets verified unchanged between 1.14b and 1.14d

Every field offset used by the fleet drivers was checked directly in the
decompiled 1.14d bodies and matches 1.14b byte-for-byte (exported as
`STRUCT_OFFSETS` in `tools/fleet/game_control_addrs.py`):

- **UnitAny**: `+0x00` type, `+0x04` classid, `+0x0c` unit_id, `+0x10` mode,
  `+0x14` client struct, `+0x2c` path, `+0x5c` statlist, `+0xc4` flags (bit 1
  operable), `+0xc8` flags2 (bit 7 selectable), `+0xe4` hash chain next.
- **Path**: static types 2/4/5 `+0x0c` X / `+0x10` Y; dynamic types 0/1/3
  `+0x02` u16 X (`0x6488c0`) / `+0x06` u16 Y (`0x648900`).
- **Deferred-interact queue** (`*(pPlayer+0x14)`): `+0x150` queued, `+0x154`
  kind (`0x13`), `+0x158` unit_type, `+0x15c` unit_id.
- **Hover state block** (`0x7a6a78`): `+0x00` id, `+0x14` type, `+0x1c` active,
  `+0x20` lock.
- **Object class descriptor table** (`0x96d470`): `+0x00` base ptr, `+0x04`
  count (`0x96d474`), stride `0x1c0`.
- **StatList** (`*(pUnit+0x5c)`): `+0x10` flags (`0x80000000` selects full),
  `+0x24` base `{ptr, u16 count}`, `+0x48` full `{ptr, u16 count}`, 8-byte
  sorted `{u32 key, i32 val}` records.
- **Server Game Registry & per-Game hash**: `reg = *(0x883d38)` (`0x7a0690` in
  SP), `tbl = *(reg+0x1c)`, `mask = *(reg+0x24)`, critsec `reg+0x50`, 12-byte
  buckets, `Game*` keyed by handle at `node+0` with critsec at `node+0x18`;
  per-Game server unit hash offsets `{0:0x1120, 1:0x1320, 2:0x1520, 3:0x1920,
  4:0x1720}` (5: `0x1b20`), 128 buckets/type.

## 3. Consumption contract (`tools/fleet/game_control_addrs.py`)

- **Single versioned table module:** `tools/fleet/game_control_addrs.py`
  (stdlib-only) owns both `"1.14b"` and `"1.14d"` tables with identical key
  sets (50 entries each).
- **Status-gate enforcement:** `get_addr()`, `get_entry()`, `table[key]`, and
  `emit_c_defines()` accept only `KNOWN`, `BODY-VERIFIED`, and `LIVE-VERIFIED`
  entries by default and raise `UnverifiedAddressError` on any `RULE-CANDIDATE`
  unless the caller explicitly passes `allow_unverified=True`.
- **Host probe integration (`platform/host/boot_probe.c`):**
  `python3 tools/fleet/game_control_addrs.py --format c-dual` emits a
  `#ifdef D2R_GAME_114D` / `#else` block reproducing all 7 `CTL_*` defines
  (verified byte-exact against `boot_probe.c`'s current 1.14b literals in
  `test_game_control_addrs.py`).
- **Fleet drivers (`gamectl.py`, `wp_claim.py`, `wp_probe53.py`,
  `wp_coldplains.py`):** consume `get_table(version)` at runtime once step 5
  brings up the 1.14d boot lane. `wp_coldplains.py` stays owned by its lane;
  its active server-unit chain is fully covered here.
- **Two-lane rule (plan R4):** no 1.14b default is flipped by this step. All
  1.14b literals remain intact and cross-checked by unit tests.

## 4. Verification gates remaining (plan §6)

| gate | status | what it upgrades |
|---|---|---|
| Step 4 body derivations & PE section checks | **DONE** (`test_game_control_addrs.py` 13/13 green) | Every code, `.data`, and `.rdata` row upgraded to `KNOWN` / `BODY-VERIFIED`; zero `RULE-CANDIDATE` rows |
| V5 sandbox boot (menu head, `entry=682985`) | PENDING (step 5) | Confirms 1.14d lifted boot + PE entry live |
| V6 gamectl audit (spawn `(5473,4708)`, unit-hash walk, hover triple, click-mode read, 573-token census, server-unit walk) | PENDING (step 5) | Upgrades `BODY-VERIFIED` rows to `LIVE-VERIFIED` |
| V7 postmortem clean (save-and-exit tail) | PENDING (step 5) | Upgrades interact chain end-to-end |
