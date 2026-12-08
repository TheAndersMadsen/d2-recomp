# Lane Status — `w94-corpus114d`

- **Lane:** `w94-corpus114d`
- **Date:** 2026-12-07
- **State:** **DONE — ALL GATES GREEN**
- **Build dir:** `build/w94-100pct/corpus114d/` (temporary MPQ copies and `build/difftest/` cache cleaned; `build/` = 3.9 GiB, `/srv/dev` = 56% used)
- **Tracked files written:**
  - `docs/fleet/REPOINT_114D_CORPUS_AND_MP.md`
  - `docs/fleet/status/w94-corpus114d.md`
  - (`tools/recomp/build_game.py` untouched — no `--unicorn-python` edit was needed)

## Summary of Results

1. **REPOINT_114D V8 — 1.14d Unicorn Differential Verification:**
   - **10/10 VERIFIED-IDENTICAL** (40/40 seeds, 0 mismatches) on the 10 pinned 1.14d animdata consumer-chain functions (`0x611d20`..`0x66aa80`, mean oracle insn coverage 61.8%).
   - **19/19 VERIFIED-IDENTICAL** (76/76 seeds, 0 mismatches) on the 19 verified `gameexe114d` leaf corpus functions (`0x413f30`..`0x6735f0`, mean oracle insn coverage 48.8% — exact match to `GAMEEXE_CORPUS.md`).
   - Combined: **29/29 functions (116/116 seeds) VERIFIED-IDENTICAL** against `priv/game/1.14d/Game.exe` (`631066c1…`) + `build/w94-100pct/lift/ghidra/pcode.jsonl`.
2. **Real 1.14d ↔ 1.14d Native TCP/IP Multiplayer Loopback:**
   - Two native ARM64 Linux processes (`host` PID 1926158 + `join` PID 1926165) running lifted 1.14d `Game.exe` (`libgame114d.a` `68c61c69…`) over real `winsock_adapters.c` inside an isolated `unshare -rn` namespace (`127.0.0.1/8`, `10.80.0.1/32`, external UDP `ENETUNREACH`).
   - Host bound `0.0.0.0:4000` and accepted both its own client and `join` (`127.0.0.1:4000`, `game_version=14`, Sorceress `JoinSorc`).
   - Both heroes (`FleetHero` and `JoinSorc`) verified visually in the same Rogue Encampment and on each other's Party screen (`INVITE`).
   - `tools/mp/wslog.py`: all 3 TCP connection pairs byte-identical (`identical=True`), `blocked=0`, `violations=0`, `ok=True`.
   - Both processes exited **6** (clean teardown, zero traps, zero unresolved dispatch).
3. **Real 1.14d Native C Asset Decoder Verification:**
   - `lng_test` (10,593 checks on live `D2.LNG`), `tbl_test` (620 checks on live `D2.LNG`), `pe_image_test` + 1.14d `Game.exe` load (`entry=0x00682985`, 5 sections, 371 thunks), `mpq_test` (synthetic + live `d2data.mpq` 10,814/10,814, `patch_d2.mpq` 1,190/1,190, `d2video.mpq` 16/16, `d2exp.mpq` 9,851/9,855 with 4 known retail-CD corrupt `4X` entries), `dc6_test`, `dcc_test`, `dt1_test`, `ds1_test`, `animdata_test`, `cof_test`, `d2pal_test`, `pl2_shade_test` (127,487 checks) — all **PASS**.
   - `tests/astra_wave18/cine_verify.py` against live `priv/game/1.14d/d2video.mpq` (`New_Bliz640x240.bik`, 90 frames + PCM WAV) + GCC/Clang normal & ASan/UBSan `cine_test` (6,743 checks) — **PASS (0 failures)**.
4. **Gates:** `python3 tools/repo_guard.py tree` clean.
