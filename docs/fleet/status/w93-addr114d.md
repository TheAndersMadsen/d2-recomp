# w93-addr114d status (REPOINT_114D Step 4)

Task: Derive and body-verify the complete LoD 1.14d game-control address table
(REPOINT_114D_PLAN.md §1.4 & §3 step 4) plus the `wp_coldplains.py` server-unit
registry/Game hash chain, deliver the versioned stdlib module and test suite,
and update `docs/fleet/GAME_CONTROL_API_114D.md`.

## State: DONE — 50/50 entries derived & body-verified (0 RULE-CANDIDATE; awaiting V5/V6 live boot)

- **Ghidra MCP read-only derivation (`/Game.exe-11e940` <-> `/Game114d.exe-af0ea9`):**
  - Derived all 34 code entries (every `TO DERIVE` function row in
    `REPOINT_114D_PLAN.md` §1.4(a), drain call site `0x44a855 -> 0x44f126`,
    statlist bsearch `0x624e10 -> 0x624b90`, CRT cookie `0x68e662 -> 0x68c8a5`,
    and the 4 active server-unit chain functions `0x52d660 -> 0x52fc20`,
    `0x52c290 -> 0x52e860`, `0x52c090 -> 0x52e650`, `0x550fc0 -> 0x552f60`).
  - Independently body-verified all 15 `.data` globals and 1 `.rdata` offset
    table directly from 1.14d function bodies (zero entries rely on heuristics).
  - Verified all driver struct offsets (`UnitAny`, `Path`, deferred-interact
    queue, hover block, object class descriptor table, `StatList`, game
    registry, per-Game server unit hash) are unchanged in 1.14d.
- **Key findings & corrections caught against stage-1/2 candidate docs:**
  1. **Piecewise `.data` shift (NOT uniform `+0x7f78`):**
     - `0x79xxxx` (D2Client band, 12 globals incl. `server_game_registry_obj`
       `0x798718 -> 0x7a0690`): **`+0x7f78`**.
     - `0x87xxxx` / `0x96xxxx` (D2Game & D2Common bands: `server_game_slot_table`
       `0x87ad78 -> 0x882d38`, `server_game_registry_ptr` `0x87bd78 -> 0x883d38`,
       `object_class_desc_array` `0x9654b0 -> 0x96d470`): **`+0x7fc0`**
       (`+0x48` bytes above `+0x7f78`).
     - `.rdata` `server_unit_hash_offsets` (`0x6e23d8 -> 0x6e10e0`): **`-0x12f8`**;
       raw dwords `{0x1120, 0x1320, 0x1520, 0x1920, 0x1720}` verified identical
       in `priv/game/1.14d/Game.exe`.
  2. **Stage-1/2 candidate bugs fixed:**
     - `client_unit_hash_base` (`0x79def8`): stage-1/2 wrote `0x7a6e70`
       (`+0x1000` arithmetic typo); verified true 1.14d VA is **`0x7a5e70`**
       (in `0x463990`).
     - `object_class_desc_array` (`0x9654b0`): stage-1/2 `+0x7f78` candidate
       `0x96d428` was wrong by `-0x48` bytes; verified true 1.14d VA is
       **`0x96d470`** (count at `0x96d474`, in `0x640e90`).
  3. **Non-uniform `.text` deltas** confirmed across bands: `+0x47c0..+0x49e0`
     (D2Client `0x44..0x46`), `+0x4190..+0x41d0` (D2Client `0x47d`),
     `+0x1fa0..+0x25d0` (D2Game `0x52..0x55`), `-0x280..-0x260` (D2Common
     `0x62`), `-0x1460..-0x1390` (D2Common `0x64`), `-0x2b6d`/`-0x1dbd` (CRT).
  4. **Honesty boundary:** 0 rows in 1.14d are `LIVE-VERIFIED` yet (awaiting
     step-5 V5/V6 sandbox boot); 1.14d rows are `KNOWN` (`process_entry`
     `0x682985`) or `BODY-VERIFIED` (remaining 49 rows).

## Files owned & delivered

- `tools/fleet/game_control_addrs.py` (new): stdlib-only versioned `1.14b` /
  `1.14d` tables (50 entries each), status-gate enforcement refusing
  `RULE-CANDIDATE` unless `allow_unverified=True`, `STRUCT_OFFSETS`, and
  `emit_c_defines` / `emit_dual_c_header` + CLI.
- `tools/fleet/test_game_control_addrs.py` (new): 13 unit tests verifying
  parity, zero duplicates/collisions, exact match with every `CTL_*` define in
  `platform/host/boot_probe.c` and every active 1.14b literal in `gamectl.py`,
  `wp_claim.py`, `wp_probe53.py`, and `wp_coldplains.py`, live PE header and
  section membership checks against `priv/game/1.14d/Game.exe` (skip-safe if
  absent), `.rdata` hash-offset bytes verification, status-gate enforcement,
  and non-uniform delta regressions.
- `docs/fleet/GAME_CONTROL_API_114D.md` (updated): full body-verified 1.14d
  table, Y-first viewport read-order lesson carried verbatim (plan R8),
  piecewise `.data` delta audit, unchanged struct offsets, and consumption
  contract.
- `docs/fleet/status/w93-addr114d.md` (this file).

## Verification

- `python3 -m unittest -v tools/fleet/test_game_control_addrs.py`: 13/13 OK
  (against live `priv/game/1.14d/Game.exe` `631066c1...`).
- `python3 tools/repo_guard.py tree`: clean (0 violations).
- Build hygiene: `build/w93-114d/addr/` clean (0 scratch bloat).

## READY TO COMMIT

All 4 owned tracked files are ready for root review and commit. No git writes
performed by this lane.
