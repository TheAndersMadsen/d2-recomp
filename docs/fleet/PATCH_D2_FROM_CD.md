# PATCH_D2_FROM_CD — 1.14d `patch_d2.mpq` assembled over retail CD base MPQs

Status: **COMPLETE**, 2026-12-07, lane `w93-patch` ([FLEET_WAVE93.md](FLEET_WAVE93.md)).
Tooling: `tools/fleet/g2_delta.py --cd-dir` over clean-room `tools/mpq.py` (`bsdelta_apply`, `build_mpq`), independently readback-verified by both Python `tools/mpq.py` and native C `runtime/src/mpq.c` (GCC 16.1.1, Clang 23.1.5, and Clang ASan/UBSan).

**Verdict:** All **1,232 / 1,232** `patch.lst` targets (`D2Patch_114d.exe` then `LODPatch_114d.exe`) resolve cleanly against the 10 retail CD base MPQs **without** needing the 1.14b installer tomes or `patch_d2@1.14b`:
- **0 unresolved targets**, **0 carryover guesses**, **0 delta decode failures**;
- **227 / 227** MPQ delta payloads across both patchers find exact `(src_crc32, src_size)` sources inside the CD base MPQs (`d2data.mpq`: 135, `d2exp.mpq`: 92); the sole unmatched delta (`classic:L1147` `binkw32.dll`, `src_crc32=409f37d5`, 263,168 B) is an old loose DLL superseded by two later full payloads (`classic:L1152`, `LoD:L214`);
- **165 / 165** overlapping MPQ targets between classic and LoD converge to **byte-identical** outputs (**0 divergent** MPQ targets; the sole classic-vs-LoD divergence is the loose `Game.exe`, where LoD wins);
- **1,190 / 1,190** unique named MPQ members (36/36 case-variant `patch.lst` pairs verified byte-identical and deduplicated, leaving 0 shadowed/unnamed data blocks) compare against tracked G1/G2 pins as **1,186 / 1,190 exact byte match** to [PROVENANCE_114D_G1_members.tsv](PROVENANCE_114D_G1_members.tsv) + the exact **4 / 4** G2 healed delta-terminal targets from [PROVENANCE_114D_G2.md](PROVENANCE_114D_G2.md) §2.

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
| `patch_d2.mpq` (`/data/d2-recomp-priv/recovered/patch_d2-1.14d/patch_d2.mpq`) | 21,868,019 | `551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9` | `CD-PATCH-ASSEMBLED` (this lane) |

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

## 2. Resolution census & G1/G2 cross-check

| Metric | G2 (1.14b tome base) | CD-base (`w93-patch`) |
|---|---|---|
| `patch.lst` case-sensitive targets | 1,232 | **1,232** (1,226 MPQ + 6 loose) |
| Unique case-insensitive MPQ members | 1,190 (+36 shadowed dup blocks) | **1,190** (0 shadowed blocks) |
| Full-payload steps won / terminal targets | 1,140 / 1,068 | **1,140 / 1,068** |
| Delta steps applied / terminal targets | 165 / 164 | **165 / 164** |
| Delta steps inapplicable | 63 | **63** (1 loose `binkw32.dll` + 62 already-satisfied dual-chain steps) |
| Delta decode failures | 0 | **0** |
| Carryover / unresolved targets | 0 / 0 | **0 / 0** |
| Direct delta source matches (out of 228) | 227 / 228 | **227 / 228** (`d2data.mpq`: 135, `d2exp.mpq`: 92) |
| Classic-vs-LoD MPQ overlap convergence | — | **165 / 165** byte-identical, **0** divergent |
| Case-variant `patch.lst` pair convergence | — | **36 / 36** byte-identical, **0** mismatches |
| G1 `PROVENANCE_114D_G1_members.tsv` match | 1,186 / 1,190 + 4 healed | **1,186 / 1,190** exact match + **4 / 4** G2 healed |
| Excel `.txt` E1 validation (87 files) | 86 OK + 1 RETAIL-SHAPE | **86 OK + 1 RETAIL-SHAPE** (`TreasureClass.txt`, 0 CORRUPT/SUSPECT) |

### The 4 delta-terminal targets healed beyond G1

These are the exact 4 targets where G1's delta-skipping intake retained pre-1.14d bytes and G2's delta decoder derived the true 1.14d bytes ([PROVENANCE_114D_G2.md](PROVENANCE_114D_G2.md) §2):

| Member | Origin | Source | G1 fresh size / SHA-256 | CD-base 1.14d size / SHA-256 | Format check |
|---|---|---|---|---|---|
| `data\global\items\invscl.DC6` | `classic:L878:invscl.DC6` | `d2data.mpq` (1,992 B) | 1,992 B `a6de0f6e530a…` | 2,004 B `e6a2ae0f7bffaae5841f33df177c991dc3d438cbdc800ce0aa49ec85c5bfc26d` | DC6 v6, 1 dir × 1 frame |
| `data\global\monsters\3d\cof\3dnuhth.cof` | `classic:L881:3dnuhth.cof` | `d2data.mpq` (181 B) | 181 B `299982ac2b89…` | 181 B `96cd796d0fbefbca3ead61c060eece8f0306892e4ecd13ef4ebd886dc4b85956` | COF 1 layer, 16 fpd, 8 dirs |
| `data\global\objects\GA\cof\GAONHTH.COF` | `classic:L884:GAONHTH.COF` | `d2data.mpq` (97 B) | 97 B `d350fcb86274…` | 97 B `2221180478bbf21a5c49ec3399f11901b00d9f93232d562db64e23cec48082c2` | COF 2 layers, 17 fpd, 1 dir |
| `data\global\ui\FrontEnd\OpenBetaLogo.dc6` | `classic:L1014:OpenBetaLogo.dc6` | `d2data.mpq` (488,892 B) | 488,892 B `7ad4315f268f…` | 488,892 B `c19068a89fb14a5ea37d9c433be128345f53d13b933982aaae40004ce3cab851` | DC6 v6, 1 dir × 12 frames |

All 160 remaining delta-terminal targets (including `armor.txt`, `weapons.txt`, `Levels.txt`, `charstats.txt`, `ElemTypes.txt`, all Act 4 Diablo Sanctuary `.ds1` files, etc.) independently re-derived from the CD MPQs match `PROVENANCE_114D_G1_members.tsv` **160 / 160** byte-for-byte.

### Case-variant deduplication (why 21,868,019 B vs G1's 24,682,927 B)

`D2Patch_114d.exe` and `LODPatch_114d.exe` ship 36 target paths under two different casings (15 `data\GLOBAL\Excel\*.txt` vs `data\global\excel\*.txt`, 9 Act 4 `ACT4` vs `Act4` `.ds1` maps, 9 `LOCAL` vs `local` `patchstring.tbl`, 3 `D2Resources.rsrc` vs `d2resources.rsrc`). All 36 pairs produce byte-identical outputs. Because MPQ hash lookup is ASCII case-insensitive, G1's case-sensitive assembly wrote 36 duplicate shadowed blocks (~2.8 MB of unreachable dead bytes). `g2_delta.py --cd-dir --build-patch` deduplicates case-insensitively while preserving the exact canonical casing from `PROVENANCE_114D_G1_members.tsv`, producing **1,190 named members + `(listfile)` = 1,191 blocks** with **0 unnamed/shadowed data blocks** and **21,868,019 B** total size (`551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9`).

## 3. Dual readback verification (Python + native C)

Durable output directory: `/data/d2-recomp-priv/recovered/patch_d2-1.14d/` (all files `0444`):
- `patch_d2.mpq` (21,868,019 B, sha256 `551740407e1f9d1f300d2ede505233ba4e6ba8b10a58268f74c2bbddf09a86d9`)
- `PATCH_D2_FROM_CD_REPORT.json` (554,183 B, full per-target provenance and dual-chain audit)
- `SHA256SUMS` (`sha256sum -c SHA256SUMS` -> both `OK`)

Independent verification results:
1. **Python (`tools/mpq.py`)**: `1190/1190` named members byte-identical across block iteration and hash lookup, `blocks=1191` (incl. `(listfile)`), `unnamed=0`.
2. **Native C (`runtime/src/mpq.c`)**: scratch verifier `build/w93-114d/patch/verify_patch_mpq.c` compiled cleanly (`-std=c11 -Wall -Wextra -Werror`) under GCC 16.1.1, Clang 23.1.5, and Clang ASan+UBSan (`detect_leaks=1`):
   - Direct archive open + `(listfile)` enumeration + `d2r_mpq_read_file` SHA-256 check: **1,190 / 1,190 members OK**, `missing=0`, `failures=0`, `bytes=21768358`.
   - 11-archive `d2r_mpq_stack` (all 10 CD data MPQs in D2 priority order + `patch_d2.mpq` on top, tested both directly against `/data/d2-recomp-priv/` and via `priv/game/1.14d/` symlinks): **1,190 / 1,190 patch members byte-identical**, `failures=0`.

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
