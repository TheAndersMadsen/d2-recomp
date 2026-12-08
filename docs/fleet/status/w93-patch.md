# w93-patch — 1.14d `patch_d2.mpq` from retail CDs + `--cd` restore mode (wave 93)

Status: **DONE** (2026-12-07, base `5dd2c8e9`). Lane `w93-patch` ([FLEET_WAVE93.md](../FLEET_WAVE93.md)). No git writes. All scratch artifacts confined to `build/w93-114d/patch/` (2.4 MiB).

## Result

1. **1,232 / 1,232 `patch.lst` resolution over the 10 retail CD data MPQs** (`tools/fleet/g2_delta.py --cd-dir`):
   - Both 1.14d patchers verified against P1 pins (`D2Patch_114d.exe` `eea16f31…`, `LODPatch_114d.exe` `5ee5b6f0…`).
   - All **1,232** case-sensitive `patch.lst` targets (1,226 MPQ + 6 loose) resolve cleanly with **0 unresolved targets**, **0 carryover guesses**, **0 delta decode failures** (`full=1,140`, `delta_applied=165`, `delta_inapplicable=63`; 1,068 full-terminal + 164 delta-terminal).
   - **227 / 227** MPQ delta payloads find exact `(src_crc32, src_size)` sources in the 10 CD MPQs (`d2data.mpq`: 135, `d2exp.mpq`: 92 — confirming all 92 `d2exp.mpq` delta sources in the CD-variant `D2EXP.MPQ` match Blizzard's 1.14d CRCs). The 1 unmatched delta (`classic:L1147` `binkw32.dll`) is an old loose DLL superseded by two full payloads (`classic:L1152`, `LoD:L214`). No ISO auxiliary archives were needed.
   - **165 / 165** overlapping classic-vs-LoD MPQ targets converge byte-identically (0 divergent; only loose `Game.exe` diverges, where LoD wins). **36 / 36** case-variant `patch.lst` pairs are byte-identical and deduplicated to **1,190 unique named MPQ members** (0 shadowed/unnamed data blocks).
   - **G1/G2 cross-check**: **1,186 / 1,190** exact byte match to [PROVENANCE_114D_G1_members.tsv](../PROVENANCE_114D_G1_members.tsv) + exact **4 / 4** G2 healed delta-terminal targets (`invscl.DC6`, `3dnuhth.cof`, `GAONHTH.COF`, `OpenBetaLogo.dc6`; [PROVENANCE_114D_G2.md](../PROVENANCE_114D_G2.md) §2).
   - **Excel E1 mechanical validation**: **87 / 87** `.txt` files clean (`86 OK`, `1 RETAIL-SHAPE` `TreasureClass.txt`, `0 CORRUPT/SUSPECT`).
2. **Durable 1.14d `patch_d2.mpq` saved (`0444`)** at `/data/d2-recomp-priv/recovered/patch_d2-1.14d/`:
   - `patch_d2.mpq`: 21,868,019 B, sha256 `551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9` (1,190 named members + `(listfile)` = 1,191 blocks, 0 unnamed data blocks)
   - `PATCH_D2_FROM_CD_REPORT.json` (554,183 B) + `SHA256SUMS` (`sha256sum -c` OK).
3. **Dual readback verification (Python + native C)**:
   - Python `tools/mpq.py`: 1,190 / 1,190 members byte-identical across block iteration and hash lookup, 0 unnamed blocks.
   - Native C `runtime/src/mpq.c` (`build/w93-114d/patch/verify_patch_mpq.c`, `-std=c11 -Wall -Wextra -Werror` under GCC 16.1.1, Clang 23.1.5, and Clang ASan/UBSan): 1,190 / 1,190 members byte-identical on direct `(listfile)` enum + readback AND on 11-archive `d2r_mpq_stack` mounting all 10 CD MPQs + `patch_d2.mpq` on top.
4. **`priv/game/1.14d/` populated & `w93-lift114d` notified**:
   - Wired 12 symlinks (`d2data.mpq`, `d2char.mpq`, `d2sfx.mpq`, `d2speech.mpq`, `d2music.mpq`, `d2video.mpq`, `d2exp.mpq`, `d2xmusic.mpq`, `d2xtalk.mpq`, `d2xvideo.mpq`, `D2.LNG`, `patch_d2.mpq`) pointing to `/data/d2-recomp-priv/...`, leaving all 8 existing loose 1.14d binaries untouched.
   - Verified 11-archive C stack through `priv/game/1.14d/*.mpq` (1,190/1,190 OK) and messaged `w93-lift114d` immediately with exact paths and stats.
5. **`restore_game_data.py --cd` mode + tests**:
   - Added `--cd` mode (`--cd-dir` / `--recovered-dir` defaulting to `/data/d2-recomp-priv/{cd,recovered}`) with honest provenance labels (`CD-EXACT-MATCH`, `CD-VARIANT`, `RECOVERED-FROM-CD/PINNED-MATCH`, `CD-PATCH-ASSEMBLED`, `PATCHER-DERIVED`), durable symlink placement for CD/recovered files, on-the-fly `g2_delta.py --cd-dir` assembly when `recovered/patch_d2-1.14d/patch_d2.mpq` is absent, no-overwrite semantics, and full `--dry-run` / `--verify-only` / `--list-pins` support. All existing tome pins, exit codes, and 27 original tests are unchanged.
   - Added 12 new tests in `tools/first_run/restore_game_data_test.py` (10 `CdModeTests` incl. real `bsdelta` delta assembly + 2 `PinTableTests` verifying every CD pin is cited in tracked docs) -> 39 / 39 pass under `-W error -X dev`.

## FILES
- `tools/fleet/g2_delta.py` (modified: added `--cd-dir` / `--build-patch` / dual-chain convergence / G1 comparison / Excel validation; existing `--fresh` tome mode 100% preserved)
- `tools/first_run/restore_game_data.py` (modified: added `--cd` restore mode, `cd_pins()`, provenance labels, symlink no-overwrite install)
- `tools/first_run/restore_game_data_test.py` (modified: added `CdFixture`, 10 `CdModeTests`, 2 CD pin-citation/list tests)
- `docs/fleet/PATCH_D2_FROM_CD.md` (new)
- `docs/fleet/status/w93-patch.md` (new, this file)
- `/data/d2-recomp-priv/recovered/patch_d2-1.14d/{patch_d2.mpq,PATCH_D2_FROM_CD_REPORT.json,SHA256SUMS}` (durable `0444`)
- `priv/game/1.14d/{d2data,d2char,d2sfx,d2speech,d2music,d2video,d2exp,d2xmusic,d2xtalk,d2xvideo,patch_d2}.mpq`, `priv/game/1.14d/D2.LNG` (symlinks to `/data/d2-recomp-priv/...`)
- `build/w93-114d/patch/` (scratch probes, `patch_d2_members.tsv`, `verify_dual_readback.py`, `verify_patch_mpq.c` + gcc/clang/ASan binaries)

## VERIFY
1. `python3 tools/fleet/g2_delta.py --pack ... --cd-dir /data/d2-recomp-priv/cd --out /data/d2-recomp-priv/recovered/patch_d2-1.14d --build-patch /data/d2-recomp-priv/recovered/patch_d2-1.14d/patch_d2.mpq --readonly`:
   - rc 0; `1232` targets (`1190` unique MPQ, `36` case-variant pairs, `6` loose), `full=1140`, `delta_applied=165`, `delta_inapplicable=63`, `delta_failed=0`, `carryover=0`, `unresolved=0`; `G1: 1186/1190 MATCH, 4 DIFF`; `Excel: 86 OK, 1 RETAIL-SHAPE`; `patch_d2.mpq` `21,868,019 B`, `551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9`.
2. `(cd /data/d2-recomp-priv/recovered/patch_d2-1.14d && sha256sum -c SHA256SUMS)`: both `OK`, mode `0444`.
3. `python3 build/w93-114d/patch/verify_dual_readback.py`: `1190/1190 members byte-identical, blocks=1191 (incl. (listfile)), unnamed=0`.
4. Native C verifier (`gcc 16.1.1`, `clang 23.1.5`, `clang -fsanitize=address,undefined` at `-std=c11 -Wall -Wextra -Werror`) against both `/data/d2-recomp-priv/` and `priv/game/1.14d/`:
   - `C-MPQ enum+readback: 1190/1190 members OK, missing=0, failures=0, bytes=21768358`
   - `C-MPQ stack (11 archives): 1190/1190 patch members byte-identical, failures=0`
5. `D2R_RESTORE_TEST_DIR=build/w93-114d/patch/tests python3 -W error -X dev tools/first_run/restore_game_data_test.py`: `Ran 39 tests in 1.704s — OK` (rc 0).
6. `python3 -W error -X dev tools/first_run/restore_game_data.py --cd --verify-only` and `--cd --dry-run` against real `priv/`: `SUMMARY OK 20`, `EXIT 0 (OK)`.
7. Real end-to-end `--cd` restore into scratch `build/w93-114d/patch/cd-restore-smoke-priv` + `--cd --verify-only`: `INSTALLED 20`, `SUMMARY OK 20`, `EXIT 0 (OK)` (scratch pruned after).
8. `python3 -W error -X dev tools/first_run/restore_game_data.py --dry-run` (tome mode): `rc=3` (`INPUT MISSING`, existing behavior preserved).
9. `python3 tools/test_mpq.py && python3 tools/test_intake.py`: all tests passed.
10. `python3 tools/repo_guard.py tree` (+ file check on all 5 owned files): `clean (0 violations)`.
11. `df -h /srv/dev/.t3`: 56% used; `du -xsh build/w93-114d/patch`: `2.4M`.

## STATUS
done.

## PROPOSALS (files not owned by this lane)
1. `tools/first_run/smoke.sh`: add the 1.14d CD-assembled `patch_d2.mpq` (`21868019` B, `551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9`) and optionally a `--cd` flag accepting the 3 documented `CD-VARIANT` MPQ pins (`d2exp.mpq` `c4e48f7e…`, `d2sfx.mpq` `c8d91c1b…`, `d2music.mpq` `107da6ea…`) so `smoke.sh --game-dir priv/game/1.14d` reports green on CD-restored trees.
2. `docs/platform/RESTORE_GAME_DATA.md`: document the new `--cd` mode alongside the existing 1.14b tome flow (linking `docs/fleet/PATCH_D2_FROM_CD.md`).
3. `Makefile` `test` target: include `tools/first_run/restore_game_data_test.py` (building on w90-kit's proposal; now covers both tome and `--cd` modes in ~1.7 s).

## NEXT
`w93-lift114d` can now execute the real 1.14d native entry/boot against `priv/game/1.14d/` using the 10 CD MPQs + `D2.LNG` + CD-assembled `patch_d2.mpq` (`55174040…`).
