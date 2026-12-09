# PATCH_D2_FROM_CD — 1.14d `patch_d2.mpq` assembled over retail CD base MPQs

Status: **COMPLETE**, 2026-12-07, lane `w93-patch` ([FLEET_WAVE93.md](FLEET_WAVE93.md)).
Tooling: `tools/fleet/g2_delta.py --cd-dir` over clean-room `tools/mpq.py` (`bsdelta_apply`, `build_mpq`), independently readback-verified by both Python `tools/mpq.py` and native C `runtime/src/mpq.c` (GCC 16.1.1, Clang 23.1.5, and Clang ASan/UBSan).

**Verdict (updated 2026-12-09 — LoD-only build):** All **215 / 215** `LODPatch_114d.exe` `patch.lst` targets resolve cleanly against the 10 retail CD base MPQs **without** needing the 1.14b installer tomes or `patch_d2@1.14b`, and **without** merging Classic-only `D2Patch_114d.exe` overrides into a Lord of Destruction install:
- **Why Classic `D2Patch_114d.exe` must NOT be merged into LoD `patch_d2.mpq`:** `D2Patch_114d.exe` (`patch.cmd`) explicitly rejects LoD installs and ships **683 `data\global\chars\*.dcc` 1-direction (`ndir = 1`) lobby avatar stub sprites** for Assassin (`AI`), Druid (`DZ`), and LoD class items so Classic clients without `d2exp.mpq` can render Battle.net chat avatars. Because `Game.exe` mounts `patch_d2.mpq` at priority `5000` above `d2exp.mpq` (`3000`), merging Classic `chars/*.dcc` stubs into LoD `patch_d2.mpq` shadowed `d2exp.mpq`'s real 16-direction sprites and triggered a fatal `[Halt] failed at (846)` (`.\SRC\SpriteCache.cpp:846`, `FUN_005ff760`) whenever an Assassin, Druid, or LoD-equipped player entered town (`TN`/`NU`).
- **0 unresolved targets**, **0 carryover guesses**, **0 delta decode failures**, **0 `chars/*.dcc` overrides**;
- **86 / 86** `LODPatch_114d.exe` MPQ delta payloads find exact `(src_crc32, src_size)` sources inside the CD base MPQs (dual-chain audit still checks **227 / 227** MPQ delta sources across both patchers: `d2data.mpq`: 135, `d2exp.mpq`: 92, and **165 / 165** overlapping MPQ targets converge byte-identically);
- **209 / 209** unique named LoD MPQ members match **209 / 209** byte-for-byte against [PROVENANCE_114D_G1_members.tsv](PROVENANCE_114D_G1_members.tsv) (`fresh_in_114b == True`: 209/210, where the remaining entry `CinematicsSelectionEXP.dc6` lives in `d2exp.mpq`) with `62 / 62` `OK` Excel `.txt` validations (`0 CORRUPT`, `0 SUSPECT`, `0 RETAIL-SHAPE`).

Why no 1.14b `patch_d2.mpq` is needed: Blizzard's own `D2Patch_114d.exe` `patch.cmd` explicitly executes `DeleteFile "$(InstallPath)\patch_d2.mpq"` and rebuilds the entire 1.14d patch archive from scratch over 1.00/1.07-era base MPQs (`d2data.mpq` and `d2exp.mpq`). None of the 4 retail CD ISOs' auxiliary archives (`SETUP.MPQ`, `PLAYD2.MPQ`, etc.) were needed because every MPQ delta source already matched in the 10 extracted CD MPQs.

## 1. Inputs & CD-variant provenance

### Retail CD ISOs (read-only durable store `/data/d2-recomp-priv/iso/`)

| ISO image | SHA-256 (`SHA256SUMS.local` == `SHA256SUMS.mac`) |
|---|---|
| `Diablo II install.iso` | `5f923473a73dff3df6831affc8088c6dd6f1fd835ad338ac38d1502f5784ae9b` |
| `Diablo II play.iso` | `5419f81934b838494aeee23664654b60dc7f4109b71aa80117acd9830028b950` |
| `Diablo II Cinematics disc-.iso` | `f090c28570b528697a866176fb356dd4194f2c44fe62bf448a012424d3f8b88e` |
| `Diablo 2 Lords of Destruction.iso` | `699e532b0d82bf298443868e80183cff6a0c4db792d1b10821ca5b85d90cc9b6` |

### 10 retail CD data MPQs (`/data/d2-recomp-priv/cd/`)

| Canonical name | CD path | Size (B) | SHA-256 | Provenance label | Notes |
|---|---|---|---|---|---|
| `d2data.mpq` | `install/D2DATA.MPQ` | 267,642,202 | `99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431` | `CD-EXACT-MATCH` | == 1.14b tome pin; supplies 135/227 MPQ delta sources |
| `d2char.mpq` | `play/D2CHAR.MPQ` | 263,369,609 | `8b6a08d39f7262912f1e96e21417bc352c684ba4f6f3f4537e290da7f3b5a37d` | `CD-EXACT-MATCH` | == 1.14b tome pin |
| `d2speech.mpq` | `install/D2SPEECH.MPQ` | 163,021,838 | `7a238f808be9fbc74da55c98dc629ab7fac9a4f40c537cec3c1b042fa45d211a` | `CD-EXACT-MATCH` | == 1.14b tome pin |
| `d2video.mpq` | `cinematics/D2VIDEO.MPQ` | 441,697,807 | `7bf1bbcd6e73a415775444ff78e1bfcce83ca1af75c52b1f33998526e6e186b6` | `CD-EXACT-MATCH` | == 1.14b tome pin |
| `d2xmusic.mpq` | `lod/D2XMUSIC.MPQ` | 54,691,647 | `4aae5a0c456236693226380d062daa3f5cd36a90a9010d036a7da0ba132f71a1` | `CD-EXACT-MATCH` | == 1.14b tome pin |
| `d2xtalk.mpq` | `lod/D2XTALK.MPQ` | 60,278,192 | `305a35331629e7054c34682774e18398f5cbcbed293ddf0ce3c16e25c3f0463c` | `CD-EXACT-MATCH` | == 1.14b tome pin |
| `d2xvideo.mpq` | `lod/D2XVIDEO.MPQ` | 110,685,575 | `209c7a250e2117bac2720e40f0c3687549678cf5e993e5f74a6dbb2914c97591` | `CD-EXACT-MATCH` | == 1.14b tome pin |
| `d2exp.mpq` | `lod/D2EXP.MPQ` | 250,156,780 | `c4e48f7ef5e348743104d6d014024e30f2ca053b59294e5bcdf41896f9082284` | `CD-VARIANT` | Same size as 1.14b tome `04e35bff…`; all 92/92 1.14d delta source CRCs match |
| `d2sfx.mpq` | `install/D2SFX.MPQ` | 48,928,963 | `c8d91c1b4a2cbc999450f4a94883c66039ded992a564a0b1336020fd6afa74c8` | `CD-VARIANT` | Retail CD pressing (+1,662 B vs 1.14b tome `abfa2d1e…`) |
| `d2music.mpq` | `play/D2MUSIC.MPQ` | 345,349,632 | `107da6ea2dcf822e272e48733e47d108a888e11066dab004cf101a6086a72ac9` | `CD-VARIANT` | Retail CD pressing (-3,084,003 B vs 1.14b tome `5c367f95…`) |

### 1.14d patchers & recovered files

| Artifact | Size (B) | SHA-256 | Provenance label |
|---|---|---|---|
| `D2Patch_114d.exe` | 10,671,384 | `eea16f314fc7b806eb797c39774fa7b36a080bda11f85a1bafae68c03e9e07d1` | `PATCHER-PINNED` (G1/G3 P1 match) |
| `LODPatch_114d.exe` | 6,343,200 | `5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d` | `PATCHER-PINNED` (G1/G3 P1 match) |
| `D2.LNG` (`/data/d2-recomp-priv/recovered/D2.LNG`) | 1,536 | `443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433` | `RECOVERED-FROM-CD` / `PINNED-MATCH` (`w91-lng`) |
| `patch_d2.mpq` (`/data/d2-recomp-priv/recovered/patch_d2-1.14d/patch_d2.mpq`) | 8,844,490 | `48d859ab9a945742be5a75f866e816d9749eed2187be3e29531dae75e97c43af` | `CD-PATCH-ASSEMBLED` (LoD-only, 209 members) |

### 8 loose 1.14d binaries (`/data/d2-recomp-priv/recovered/1.14d-loose/` & `priv/game/1.14d/`)

Every loose binary derived from `LODPatch_114d.exe` matches the files root placed in `priv/game/1.14d/` byte-for-byte:

| File | Size (B) | SHA-256 | Origin |
|---|---|---|---|
| `Game.exe` | 3,618,792 | `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf` | `LoD:L210:Game.exe` (G1/G3 pin) |
| `BNUpdate.exe` | 243,688 | `4c720560d0481b0e6793b9feb88f99844596c7b2a58d6f1e5c7cf11c8499ba85` | `LoD:prepatch.lst:BNUpdate.exe` |
| `Patch.txt` | 102,646 | `322b26af6e66ba50e40e5dfda526d488c27d33dfd77e94de8881c1c667af2e1e` | `LoD:prepatch.lst:Patch.txt` |
| `binkw32.dll` | 206,824 | `0475cd223e29bfa06c5672a2ad0e2c04f0ff0b0f17b6173595db33ff11638cda` | `LoD:L214:binkw32.dll` |
| `ijl11.dll` | 186,344 | `e9a77903b1aa13465b3d82a8e99d7fa726fec849735127c663d7f0f5a38bf3c1` | `LoD:L213:ijl11.dll` |
| `SmackW32.dll` | 101,352 | `7f5de6eaff3e027fc1bfa5ad8fa8cef2ef9de9a7d5fc38df4678858408a1ec32` | `LoD:L215:SmackW32.dll` |
| `SystemSurvey.exe` | 2,075,112 | `c4375b3dd63ffa3e7b84d925ed33e7fbb16e2af3c57f5a8f4e9a1f7127d8e0c6` | `LoD:L211:SystemSurvey.exe` |
| `BlizzardError.exe` | 735,720 | `98a6e5a041abeee079a3c0af024b2f12611e32329758f66a0921866a4898d2fe` | `LoD:L212:BlizzardError.exe` |

## 2. LoD-only resolution census & Classic-exclusion fix

| Metric | Historical G2 (1.14b tome, cls+LoD) | Earlier CD-base (`w93-patch`, cls+LoD) | Current CD-base (LoD-only, fixed 2026-12-09) |
|---|---|---|---|
| `patch.lst` targets | 1,232 | 1,232 | **215** (`LODPatch_114d.exe`: 209 MPQ + 6 loose) |
| Unique named MPQ members | 1,190 | 1,190 | **209** (+ `(listfile)` = 210 blocks, 0 shadowed) |
| Classic 1-dir `chars/*.dcc` overrides | 683 (crash!) | 683 (crash!) | **0** (`d2exp.mpq` supplies all 683 16-dir DCCs) |
| Full-payload steps won / delta applied | — | 1,140 / 165 | **129 / 86** (`0` inapplicable, `0` failed) |
| Carryover / unresolved targets | 0 / 0 | 0 / 0 | **0 / 0** |
| G1 `PROVENANCE_114D_G1_members.tsv` match | — | 1,186 + 4 healed | **209 / 209 LoD MATCH** (`0 DIFF`) |
| Excel `.txt` E1 validation | 86 OK + 1 RETAIL-SHAPE | 86 OK + 1 RETAIL-SHAPE | **62 / 62 OK** (`0` non-OK) |
| `patch_d2.mpq` size / SHA-256 | 24,695,068 B | 21,868,019 B (`55174040…`) | **8,844,490 B** (`48d859ab9a945742be5a75f866e816d9749eed2187be3e29531dae75e97c43af`) |

Historical note: the earlier `w93-patch` assembly (`21,868,019 B`, `55174040…`) merged both `D2Patch_114d.exe` and `LODPatch_114d.exe`, inadvertently copying the 683 Classic-only 1-dir `chars/*.dcc` lobby stubs over `d2exp.mpq`. Keeping only `LODPatch_114d.exe` yields the clean 209-member LoD patch layer matching the retail LoD 1.14d archive structure.

## 3. Readback verification (Python + G1 comparison)

Durable output directory: `/data/d2-recomp-priv/recovered/patch_d2-1.14d/` (all files `0444`):
- `patch_d2.mpq` (8,844,490 B, sha256 `48d859ab9a945742be5a75f866e816d9749eed2187be3e29531dae75e97c43af`)
- `PATCH_D2_FROM_CD_REPORT.json` (152,407 B, full LoD provenance and dual-chain convergence audit)
- `SHA256SUMS` (`sha256sum -c SHA256SUMS` -> both `OK`)

Verification results:
1. **Python (`tools/mpq.py`)**: `209/209` named members byte-identical across block iteration and hash lookup, `blocks=210` (incl. `(listfile)`), `unnamed=0`, `0 chars/*.dcc` entries.
2. **MPQ priority stack (`patch_d2.mpq` > `d2exp.mpq` > `d2char.mpq` > `d2data.mpq`)**: all 683 previously shadowed character `.dcc` paths now resolve from `d2exp.mpq` with `ndir == 16` (`0` paths with `ndir < 8`).

## 4. Reproduction & `--cd` restore

```sh
# 1. Assemble & verify 1.14d patch_d2.mpq from retail CD MPQs + 1.14d patchers:
python3 tools/fleet/g2_delta.py \
    --pack /data/d2-recomp-priv/pack \
    --cd-dir /data/d2-recomp-priv/cd \
    --out /data/d2-recomp-priv/recovered/patch_d2-1.14d \
    --build-patch /data/d2-recomp-priv/recovered/patch_d2-1.14d/patch_d2.mpq \
    --readonly

# 2. Restore / verify priv/game/1.14d/ in CD mode (symlinks to durable store):
python3 tools/first_run/restore_game_data.py --cd --dry-run
python3 tools/first_run/restore_game_data.py --cd
python3 tools/first_run/restore_game_data.py --cd --verify-only
```

## 5. Honest boundaries

- **CD variants (`d2exp.mpq`, `d2sfx.mpq`, `d2music.mpq`)**: 7 of 10 CD MPQs are byte-identical to the 1.14b tome pins; 3 are retail CD pressings. Every 1.14d delta targeting `d2exp.mpq` (92/92) matched its exact retail CRC32/size, proving `d2exp.mpq`'s patched members agree with the tome version; non-patched audio/expansion members in those three MPQs remain CD-variant pressings and are explicitly labeled `CD-VARIANT` in `restore_game_data.py --cd`.
- **No 1.14b program tree (`priv/game/1.14b/`)**: The 1.14b `Game.exe`, `PC-100x` DLLs, `MAC/Diablo II` Mach-O, and `patch_d2@1.14b` (`81470b76…`) shipped only inside the 1.14b installer tomes and are not produced by `--cd` mode (existing tome mode remains the path for `priv/game/1.14b/`).
- **Local stored MPQ rebuild**: As in G1/G2, `patch_d2.mpq` is built via `mpq.build_mpq` (`EXISTS|SINGLE_UNIT` stored, v1 header at `0x200`, with `(listfile)`), not a retail encrypted/compressed BNUpdate output; G3 (independent retail 1.14d `patch_d2.mpq` whole-archive hash) stays unchanged.
