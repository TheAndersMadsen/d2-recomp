# w90-pe — restore the original executables into priv/ + inventory what is missing

Status: **DONE** (2026-10-28, HEAD `f47d5be7`, branch
`t3/configure-recurring-scheduler-tick`). Both Game.exe pins restored
byte-exact. The boot path is still blocked on data that only the two lost
`Installer Tome.mpq` files carry (section 4).

## 1. Result

| Restored file (all `0444`) | Size | SHA-256 | Source | Pin |
|---|---:|---|---|---|
| `priv/game/1.14b/PC/Game.exe` | 3,590,120 | `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178` | Ghidra `_Game.exe-11e940.gzf`, FileBytes original bytes | RECOMP_STATE.md:23, smoke.sh `PINNED_GAME_EXE_114B_*` — **EXACT** |
| `priv/game/1.14d/Game.exe` | 3,618,792 | `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf` | 4 agreeing derivations (section 2) | RECOMP_STATE.md:25, smoke.sh `PINNED_GAME_EXE_114D_*`, PROVENANCE_114D_G3 — **EXACT** |
| `priv/game/1.14b/PC-100x/D2Client.dll` | 1,175,609 | `f9cb265e6bda8437a474bf53436ea782515620c4b64d84bb62ef1b8cbcc13b7a` | Ghidra `_D2Client.dll-bdd77e.gzf` | FLAG_POLICY_DIVERGENCE.md:19 (full) — EXACT |
| `priv/game/1.14b/PC-100x/D2CMP.dll` | 159,798 | `08535bef41b29b1f2951dd66d670008a5e3ab727c99f676020bde4a937ac8765` | Ghidra `_D2CMP.dll-6ac794.gzf` | W47_DT1_ORACLE.md:13 (full) — EXACT |
| `priv/game/1.14b/PC-100x/D2gfx.dll` | 81,974 | `e0368aa137784da3897b000605bbbcc059b324ece0c39d1157349ead20e3b7e5` | Ghidra `_D2gfx.dll-dd4cf2.gzf` | `tests/glm_wave2/d2gfx_difftest_test.py:63` (full) — EXACT |
| `priv/game/1.14d/BNUpdate.exe` (+ copy in `reextract-2026-10-15/`) | 243,688 | `4c720560d0481b0e6793b9feb88f99844596c7b2a58d6f1e5c7cf11c8499ba85` | both patchers' `prepatch.lst` extract (LoD wins) == Ghidra `_BNUpdate.exe-31bb6f.gzf` FileBytes | prefix `4c720560d0481b0e` PROVENANCE_114D_G2.md:28 + tools/mpq.py:1610 |
| `priv/game/1.14d/Patch.txt` (+ copy) | 102,646 | `322b26af6e66ba50e40e5dfda526d488c27d33dfd77e94de8881c1c667af2e1e` | LoD `prepatch.lst` extract | prefix + size PROVENANCE_114D_G1.md:80 |
| `priv/game/1.14d/binkw32.dll` (+ copy) | 206,824 | `0475cd223e29bfa06c5672a2ad0e2c04f0ff0b0f17b6173595db33ff11638cda` | LoD:L214 full payload | size only (mpq-notes.md:254) |
| `priv/game/1.14d/ijl11.dll` (+ copy) | 186,344 | `e9a77903b1aa13465b3d82a8e99d7fa726fec849735127c663d7f0f5a38bf3c1` | LoD:L213 full payload | size + all 6 export RVAs == SIDECAR_ABI.md:116-117 |
| `priv/game/1.14d/SmackW32.dll` (+ copy) | 101,352 | `7f5de6eaff3e027fc1bfa5ad8fa8cef2ef9de9a7d5fc38df4678858408a1ec32` | LoD:L215 full payload | size only |
| `priv/game/1.14d/SystemSurvey.exe` (+ copy) | 2,075,112 | `c4375b3dd63ffa3e7b84d925ed33e7fbb16e2af3c57f5a8f4e9a1f7127d8e0c6` | LoD:L211 full payload | size only |
| `priv/game/1.14d/BlizzardError.exe` (+ copy) | 735,720 | `98a6e5a041abeee079a3c0af024b2f12611e32329758f66a0921866a4898d2fe` | LoD:L212 full payload | size only |

"(+ copy)" means the same bytes are also at `priv/game/1.14d/reextract-2026-10-15/<name>`,
the G1 tree's loose layer, where `Game.exe` sits too. The machine-readable manifests are
`priv/RESTORE_w90-pe.tsv` (path, size, sha256, source, pin reference) and
`priv/RESTORE_w90-pe.sha256` (`sha256sum -c` format). I named them apart on purpose:
the lost `priv/game/1.14d/MANIFEST.txt` was intake's whole-tree manifest, and a partial
file under that name would mislead its readers (smoke.sh, the glm_wave2 provenance tests).

Nothing went to `build/w90-pe/unpinned/`. Every Ghidra-held binary has a tracked pin.

## 2. Method and evidence

**FileBytes export.** `build/w90-pe/scripts/gzf_filebytes.py` uses pyghidra 3.1.0 and
Ghidra 12.1.4. It restores each `.gzf` (copied read-only from the MCP `gzfs/` dir; the
copies `cmp` equal to the originals) into the throwaway project `/tmp/opencode/w90-pe-proj`
with `DomainFolder.createFile(name, packedFile, monitor)`. For every `FileBytes` it writes
`getOriginalBytes()`. It also hashes the `getModifiedBytes()` view and counts the bytes
that differ. Results:

| gzf | program exec SHA-256 (metadata) | FileBytes | original sha == pin | user-modified bytes |
|---|---|---|---|---|
| `_Game.exe-11e940` | `0680e266…` | 1 × 3,590,120 | yes | 0 |
| `_Game114d.exe-af0ea9` | `631066c1…` | 1 × 3,618,792 | yes | 0 |
| `_Game.exe-af0ea9` (a second 1.14d program, used as an extra witness) | `631066c1…` | 1 × 3,618,792 | yes | 0 |
| `_D2Client.dll-bdd77e` / `_D2CMP.dll-6ac794` / `_D2gfx.dll-dd4cf2` | `f9cb265e…` / `08535bef…` / `e0368aa1…` | 1 each | yes | 0 |
| `_BNUpdate.exe-31bb6f` | `4c720560…` | 1 × 243,688 | yes | 0 |

**1.14d re-derivation from the patchers.** `build/w90-pe/scripts/patch_loose.py` reuses
`tools/intake.py` `read_patch_archive` + `walk_chains` and the g1_verify pins. The steps:

- **P1 (patcher pins).** `LODPatch_114d.exe` is 6,343,200 B, `5ee5b6f0…d6434d`, and matches.
  `D2Patch_114d.exe` is 10,671,384 B, `eea16f31…e9e07d1`, and matches. These are the
  `g1_verify.PIN_*` values, also listed in PROVENANCE_114D_G1/G3.
- **P2 (patcher CRC tables).** Each patcher MPQ's own `(attributes)` CRC32 table checks
  out: LoD 224 OK, classic 1,162 OK. The only BAD row is `(signature)`, the known blanked
  signature, same as G1.
- **Loose chains.** These need no 1.14b data:
  - `Game.exe`: classic FULL 3,614,696, then LoD:L210 FULL 3,618,792 (LoD wins).
  - `SystemSurvey`, `BlizzardError`, `ijl11`, `SmackW32`: FULL in both patchers.
  - `binkw32`: classic:L1147 DELTA (its source is the 1.00-era file; not applicable),
    then FULL, then LoD:L214 FULL.
  - Walk stats: 12 full, 1 delta skipped, 0 missing, 0 unresolved.
- **Native cross-check.** Every loose member was also extracted with the in-tree C reader
  `runtime/src/mpq.c`. I wrote a scratch driver, `build/w90-pe/scripts/mpq_member.c`, which
  builds clean under gcc and clang with `-Wall -Wextra -Werror`. The C reader agrees
  byte-for-byte with the Python reader on all 8 outputs.
- **Four-way equality.** For the 1.14d Game.exe, the bytes from FileBytes(`_Game114d.exe-af0ea9`),
  FileBytes(`_Game.exe-af0ea9`), the Python intake internals and the native C reader are
  identical (`cmp`).

**PE identity facts.** These were re-checked on the restored bytes against tracked facts:

| | 1.14b Game.exe | 1.14d Game.exe |
|---|---|---|
| Entry VA | 0x6854F2 (BOOT_RUNNER.md) | 0x682985 (commit `e8f57669`) |
| Timestamp | — | 0x574DDFBC (mpq-notes.md) |
| VS_FIXEDFILEINFO | signature at offset 3,450,116, file 1.14.1.68 / product 1.14.1.256 (D2S_114B_TABLE_MANIFEST.md) | file 1.14.3.71 (patch.cmd gate, mpq-notes.md) |

## 3. Verify (re-runnable; real output)

```
$ sha256sum -c priv/RESTORE_w90-pe.sha256          # 20 lines, all ": OK"
$ stat -c '%s %a %n' priv/game/1.14b/PC/Game.exe priv/game/1.14d/Game.exe
3590120 444 priv/game/1.14b/PC/Game.exe
3618792 444 priv/game/1.14d/Game.exe
$ cmp build/w90-pe/filebytes/_Game114d.exe-af0ea9/0_Game114d.exe build/w90-pe/patch114d/loose/Game.exe \
  && cmp build/w90-pe/patch114d/loose/Game.exe build/w90-pe/native/lod_Game.exe \
  && cmp build/w90-pe/native/lod_Game.exe build/w90-pe/filebytes/_Game.exe-af0ea9/0_Game.exe && echo 4-way
4-way byte-identical
$ python3 -I build/w90-pe/scripts/patch_loose.py "$PACK" build/w90-pe/patch114d "$PWD"   # 24 s
  pins: classic match=true, LoD match=true; attributes: classic ok 1162 bad [(signature)], LoD ok 224 bad [(signature)]
$ python3 -I build/w90-pe/scripts/pe_exports.py priv/game/1.14d/ijl11.dll
  ordinal 1..6 rva 0x19fb0 0x187d0 0x18ba0 0x19260 0x19870 0x19fc0  (== SIDECAR_ABI.md:116-117)
```

**Test effect.** I ran each suite twice: once in the restored tree, and once in a priv-less
`git archive HEAD` copy for comparison.

| Suite | priv-less copy | Restored tree |
|---|---|---|
| `ijl11_abi_test` | 0 run (whole-suite skip) | 8 run, OK, 1 skip |
| `sidecar_abi_test` | 0 run | 9 run, OK |
| `test_import_census` | 20 OK, 5 skip | 20 OK, 0 skip |
| `fls_family_test` | 15 skip | 14 run, OK, 1 skip |
| `gameexe_verified_sweep_test` | FAILED, errors=3 | FAILED, errors=3 (identical) |

The `gameexe_verified_sweep_test` errors exist without priv/ too. They come from lost
`build/` evidence files that the test reads with no existence gate, so they are not caused
by this restore. The other 20 suites I ran are unchanged and OK: the d2client/d2cmp/d2gfx
difftest+widen tests, trigger/cof/drlg/deadflag/tbl, `test_d2s_bundle`, and `test_crt_match`.

`make poc test runtime` (BUILD_DIR=build/w90-pe/make, -j6): see STATUS.
`python3 tools/repo_guard.py tree`: see STATUS.

## 4. Inventory — every priv/ file the native boot -> title -> character -> world path reads

The boot path is `tools/recomp/run_boot.py --plan entry --install-data auto` (BOOT_RUNNER.md,
BOOT_INVENTORY_RESUME.md §6). `tools/fleet/gamectl.py` drives an already-booted run
directory and reads nothing from priv/. The Apple path (`platform/apple/apple_assets.c`
allowlist, MAC_FIRST_RUN.md §6, `tools/first_run/smoke.sh`) needs the same set.

| # | priv/ path (or source) | Size | Pinned SHA-256 (tracked pin) | Read by | Status |
|---|---|---:|---|---|---|
| 1 | `priv/game/1.14b/PC/Game.exe` | 3,590,120 | `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178` (RECOMP_STATE, smoke.sh, BOOT_INVENTORY §1) | run_boot.py `DEF_IMAGE` (guest image; copied into the install as Game.exe); build_game.py `DEF_IMAGE` (lift); PIPELINE.md Ghidra export; export_game_sources.sh (Apple bundle); apple allowlist `Game.exe`; boot_trace/crt_match/indirect_targets defaults; `runtime/src/pe_image_test.c` | **RESTORED** |
| 2 | `priv/game/1.14d/d2data.mpq` | 267,642,202 | `99e53768ddb87ca70b54529ff15043aaa71353cc250e757ae20e9c3d002ca431` (smoke.sh, XCHECK_BOUNDED_REAL) | run_boot.py `INSTALL_BASE_FILES` -> `build/boot-lead/install-1.14b/`; apple allowlist; asset lanes | **NEEDS-INSTALLER-TOME** (base `Common\d2data.mpq`) |
| 3 | `priv/game/1.14d/d2char.mpq` | 263,369,609 | `8b6a08d39f7262912f1e96e21417bc352c684ba4f6f3f4537e290da7f3b5a37d` | same | **NEEDS-INSTALLER-TOME** (base) |
| 4 | `priv/game/1.14d/d2sfx.mpq` | 48,927,301 | `abfa2d1e4e2a990d007fcdc7bf87c8a689388cca8294b87ba8a7e85f0ac36c00` | same + `platform/host/sdl_audio.c` (mpq dir `priv/game/1.14d`) | **NEEDS-INSTALLER-TOME** (base) |
| 5 | `priv/game/1.14d/d2speech.mpq` | 163,021,838 | `7a238f808be9fbc74da55c98dc629ab7fac9a4f40c537cec3c1b042fa45d211a` | same | **NEEDS-INSTALLER-TOME** (base) |
| 6 | `priv/game/1.14d/d2music.mpq` | 348,433,635 | `5c367f95694cd45a60dc0c02ed9d7c349c05b0f701be787c172087544ddd2e65` | same | **NEEDS-INSTALLER-TOME** (base) |
| 7 | `priv/game/1.14d/d2video.mpq` | 441,697,807 | `7bf1bbcd6e73a415775444ff78e1bfcce83ca1af75c52b1f33998526e6e186b6` | run_boot.py install set; `platform/host/cine_ffmpeg.c` / host.mk `CINE_MPQ_DIR`; Apple-optional | **NEEDS-INSTALLER-TOME** (base) |
| 8 | `priv/game/1.14d/d2exp.mpq` | 250,156,780 | `04e35bffeae8d9959042832055702f8b5b4567ca5505ff1df0cf3fd6d5beb6c2` | run_boot.py install set; apple allowlist | **NEEDS-INSTALLER-TOME** (LoD `Common\d2exp.mpq`) |
| 9 | `priv/game/1.14d/d2xmusic.mpq` | 54,691,647 | `4aae5a0c456236693226380d062daa3f5cd36a90a9010d036a7da0ba132f71a1` | same | **NEEDS-INSTALLER-TOME** (LoD) |
| 10 | `priv/game/1.14d/d2xtalk.mpq` | 60,278,192 | `305a35331629e7054c34682774e18398f5cbcbed293ddf0ce3c16e25c3f0463c` | same | **NEEDS-INSTALLER-TOME** (LoD) |
| 11 | `priv/game/1.14d/d2xvideo.mpq` | 110,685,575 | `209c7a250e2117bac2720e40f0c3687549678cf5e993e5f74a6dbb2914c97591` | run_boot.py install set; Apple-optional | **NEEDS-INSTALLER-TOME** (LoD) |
| 12 | `priv/game/1.14d/D2.LNG` | 1,536 | `443b06d96aea1465b43f25c7921c9e4ea5ee391fed79108b461e232321f77433` (smoke.sh class `locale`, BOOT_INVENTORY §1) | run_boot.py install set (guest `LoadLibraryExA` datafile); apple allowlist; `runtime/src/lng_test.c` / `tbl_test.c` evidence (skip when absent) | **NEEDS-INSTALLER-TOME** (LoD `PC\D2.LNG`) |
| 13 | 1.14b `patch_d2.mpq` (not in priv: run_boot.py `prepare_install()` extracts it from the pack's LoD tome into `build/boot-lead/install-1.14b/`) | 3,915,305 | `81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc` (run_boot.py `PATCH_D2_114B`, smoke.sh `patch_114b`) | run_boot.py `prepare_install`; apple allowlist `patch_d2.mpq` | **NEEDS-INSTALLER-TOME** (LoD `Common\patch_d2.mpq`) |
| 14 | pack `Diablo.II.Lord.Of.Destruction.v1.14b/Installer Tome.mpq` (dangling symlink) | 490,397,999 | `8f8613c4b658f50a031ec2936a1012ddb3f187cb4b0c3c769c23fceaa47e00cc` (D2S_114B_TABLE_MANIFEST.md, metadata/assets/d2s_114b_tables.json) | run_boot.py `LOD_114B_TOME`; tools/intake.py `TOME_LOD` | **NEEDS-INSTALLER-TOME** (this is the tome) |
| 15 | pack `Diablo.II.v1.14b/Installer Tome.mpq` (dangling symlink) | — | **no tracked pin** | tools/intake.py `TOME_BASE` (source of rows 2-7) | **NEEDS-INSTALLER-TOME** (this is the tome) |

What the boot path needs that is NOT a priv/ file (all gitignored `build/`, all lost):

- `build/game/libgame114b.a` (`c4b27253…`). Rebuilding needs the Ghidra export of row 1,
  then `tools/recomp/build_game.py`; per BOOT_INVENTORY §2.2 a plain rebuild does not
  reproduce that exact archive.
- `build/ghidra/game114b_{meta.json,pcode.jsonl,gaps.jsonl}`. These can be regenerated now
  that row 1 is restored (PIPELINE.md, `-k game114b`).
- The seed saves `build/impl-walkfix/seed{1,2}`. Recipe A recreates a fresh hero.
- `priv/transfer/game-bundle-20261012T061217Z.tar.gz` (`580ce598…`, the Apple bundle).
  `platform/apple/scripts/export_game_sources.sh` can regenerate it from row 1 plus a lift.
  The bytes will not equal the smoke.sh pin, so expect a re-pin.

Referenced elsewhere but not on the boot path:

| priv/ path | Pin | Status |
|---|---|---|
| `priv/game/1.14d/{Game.exe, binkw32, ijl11, SmackW32, SystemSurvey, BlizzardError, BNUpdate, Patch.txt}` | §1 | **RESTORED / RESTORED-FROM-PATCH-EXE** (1.14d target image + sidecar ABI evidence; IJL11_ABI/SIDECAR_ABI suites now green) |
| `priv/game/1.14d/reextract-2026-10-15/` loose layer (same 8 files) | §1 | **RESTORED-FROM-PATCH-EXE** |
| `priv/game/1.14d/reextract-2026-10-15/patch_d2.mpq` | 24,682,927 B, `410e37ac015e6c8ad2d215976c00ca9992592960267a82d00bcb785351ab6971` (PROVENANCE_114D_G1) | **NEEDS-INSTALLER-TOME**: intake rebuilds it from the 1.14b patch carryover plus the search-order base MPQs; also needs `INTAKE_REPORT.json`/`MANIFEST.txt` |
| `priv/game/1.14d/delta-2026-10-15/{decoded/, G2_DELTA_REPORT.json}` (scratch_114d_sandbox.py) | G2 doc | **NEEDS-INSTALLER-TOME**: g2_delta.py needs the G1 tree's data MPQs as delta sources |
| `priv/game/1.14d/patch_d2.mpq` (retained stale-reader rebuild) | 24,695,068 B, `918ab736…` (smoke.sh `patch_114d`) | **UNRECOVERABLE as bytes** and superseded by the fresh rebuild. It was a corrupt local rebuild (PROVENANCE_114D V2), not retail |
| `priv/game/1.14d/MANIFEST.txt`, `INTAKE_REPORT.json`, `priv/manifest.json` | — | **NEEDS-INSTALLER-TOME**: regenerated by `tools/intake.py`; `priv/manifest.json` was hand bookkeeping (already stale per G7) |
| `priv/game/1.14d/{Diablo II.exe, Files/Win32/Uninstall/*}` | `84ff0fb3…` prefix only | **NEEDS-INSTALLER-TOME** (LoD `PC\`, `Files\`) |
| `priv/game/1.14b/PC/binkw32.dll` | 200,704 B, `3cd2c70b7245d5d358a5d7d36c8ec68195818a3197cf02d72debeb6f7cd4f273` (CINE_ABI.md, metadata/abi/cine_*_verified.json, game_audio_imports_verified.json) | **NEEDS-INSTALLER-TOME** (LoD `PC\binkw32.dll`). The patchers only carry a 1.00-era to 1.14b DELTA for it, whose source is not shipped |
| `priv/game/1.14b/PC/{ijl11.dll, SmackW32.dll}` (1.14b sidecar twins, SIDECAR_ABI) | none | **NEEDS-INSTALLER-TOME** |
| `priv/game/1.14b/PC-100x/{Storm, Fog, D2Game, D2Common, D2Launch, D2MCPClient, D2Win, D2sound, D2Net, D2Lang, D2Gdi, D2DDraw, Bnclient, D2Direct3D, D2Glide, D2Multi}.dll`, `D2VidTst.exe` | per-module `*_MODULE_DIFFTEST.md` | **NEEDS-INSTALLER-TOME** (difftest corpus only; no Ghidra copy exists) |
| `priv/game/1.14b/MAC/Diablo II` (MAC_TWIN naming oracle) | 4,213,104 B, `79113c95…` prefix (d2-114-corpus.md §3.6) | **NEEDS-INSTALLER-TOME** (LoD `MAC\Diablo II.app\Contents\MacOS\Diablo II`) |
| `priv/game/notes.md`, `priv/game/excel_reference.bin` | — | lost, not tome-derived; unknown origin |

**The user's restore checklist.** Only two files gate everything marked
NEEDS-INSTALLER-TOME:

1. `Diablo.II.v1.14b/Installer Tome.mpq` (base). No tracked hash.
2. `Diablo.II.Lord.Of.Destruction.v1.14b/Installer Tome.mpq`, 490,397,999 B, `8f8613c4…`.

Once both are back in the pack:

1. Run `python3 tools/intake.py "$PACK" priv/game/1.14d/reextract-<date>` into a **fresh**
   directory. The restored `0444` files make an existing destination unwritable to intake.
2. Copy the 10 MPQs and `D2.LNG` into `priv/game/1.14d/` (`INSTALL_BASE_SRC`).
3. `run_boot.py --install-data auto` then re-extracts the 1.14b `patch_d2.mpq` (pinned).
4. Cross-check the tome's `PC\Game.exe` against the restored `0680e266…`.

## FILES
- `docs/fleet/status/w90-pe.md` (this report)
- `priv/**` (ignored): `priv/game/1.14b/PC/Game.exe`; `priv/game/1.14b/PC-100x/{D2Client,D2CMP,D2gfx}.dll`;
  `priv/game/1.14d/{Game.exe,binkw32.dll,ijl11.dll,SmackW32.dll,SystemSurvey.exe,BlizzardError.exe,BNUpdate.exe,Patch.txt}`;
  the same 8 under `priv/game/1.14d/reextract-2026-10-15/`; `priv/RESTORE_w90-pe.{tsv,sha256}`
- `build/w90-pe/**` scratch: `ghidra/*.gzf` copies, `filebytes/`, `patch114d/`, `native/`,
  `scripts/{gzf_filebytes.py,patch_loose.py,mpq_member.c,pe_exports.py}`, `tests/`, `make/`, logs

## STATUS
**done.** `game114b_restored=true`, `game114d_restored=true`. Both are exact size and
SHA-256 matches; 1.14d is matched by 4 independent derivations.

- `nice make -j6 -k BUILD_DIR=build/w90-pe/make poc test runtime`: rc=0 in 2m47s.
  36/36 `PASS runtime/*`. `pe_image_test` now loads the real restored image ("Game.exe:
  loaded 3590120 bytes -> base 0x00400000 … entry 0x006854F2", rebased load/unload PASS).
- `python3 tools/repo_guard.py tree`: clean, 0 violations. `git diff --check`: clean.
- `/tmp/opencode/w90-pe-*` was deleted. `du -xsh build` = 585M; `df -h /srv/dev` = 42%.
- No boot ran and no lib was built. The boot is blocked on the tome-only data (section 4).

## PROPOSALS
- `tools/first_run/smoke.sh`: the comment "Sources: priv/game/1.14d/MANIFEST.txt" now points
  at a file that no longer exists. Add `priv/RESTORE_w90-pe.tsv` as the current Game.exe pin
  source, or regenerate MANIFEST.txt via intake once the tomes are back.
- `tests/glm_wave2/gameexe_verified_sweep_test.py`: 3 tests (`test_canonical_constants_repointed`,
  `test_refreshed_family_tables_and_overlap`, `test_target_list_is_the_canonical_gameexe_ul_universe`)
  read build/ evidence with no existence gate and ERROR on this box with or without priv/.
  Add `skipTest` gates matching the file's other "pruned from build/" guards.
- Promote `build/w90-pe/scripts/gzf_filebytes.py` to a tracked tool,
  e.g. `tools/ghidra/gzf_original_bytes.py`. The Ghidra MCP `gzfs/` dir is now the only
  surviving copy of the DLL-era modules, and an off-box backup of priv/ is advisable.
- docs/fleet/PROVENANCE_114D.md §2: the retained `patch_d2.mpq` (`918ab736…`) and the old
  loose files are gone for good. The fresh loose layer is now in both `priv/game/1.14d/`
  and `reextract-2026-10-15/`.

## NEXT
1. Regenerate the 1.14b Ghidra export from the restored image (`MAXMEM=16G
   tools/ghidra/run_headless.sh -k game114b priv/game/1.14b/PC/Game.exe …`, PIPELINE.md),
   then `tools/recomp/build_game.py` to rebuild `build/game/libgame114b.a`.
2. In parallel, the user must restore the two 1.14b `Installer Tome.mpq` files. Without them
   no boot can reach the title screen: there is no MPQ data on the box.
