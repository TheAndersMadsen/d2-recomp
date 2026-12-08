# Restore the game data (priv/) and boot again

Audience: the user (and root) after the 2026-10-25 worktree loss. Tool:
[`tools/first_run/restore_game_data.py`](../../tools/first_run/restore_game_data.py)
(tests: [`restore_game_data_test.py`](../../tools/first_run/restore_game_data_test.py)).
Written 2026-10-28 by lane w90-kit ([status](../fleet/status/w90-kit.md)).

## 1. What was lost, and why

- **2026-10-15**: both `Installer Tome.mpq` files were moved out of the pack
  into `/srv/dev/agent-archives/d2-installers-20261015/{base,expansion}/`.
  Symlinks were left in their place (the symlink mtimes are Oct 15 23:29).
- **By 2026-10-19**: `/srv/dev/agent-archives/` had been emptied. The two
  symlinks have been dangling since then.
- **2026-10-25**: a host cleanup deleted this worktree as "stale". It was
  re-created from git on 2026-10-28. Git only restores tracked files, so
  every gitignored tree was gone: `priv/` (your extracted game files) and
  `build/` (lifted C, `libgame114b.a`, run evidence, screenshots, venvs).

What survived: the rest of the pack, including both 1.14d patchers
(`D2Patch_114d.exe` and `LODPatch_114d.exe`, which pass their pins) and
`Installer.exe`/`Installer.app`. The Ghidra MCP project also kept byte-exact
copies of a few executables, which lane w90-pe has already put back into
`priv/` (see the [w90-pe status](../fleet/status/w90-pe.md)):

- Game.exe 1.14b and 1.14d;
- three DLL-era modules;
- the patcher-derived loose files.

**No MPQ data exists anywhere on this machine.** Every data archive, the
1.14b patch layer, the remaining 17 DLL-era modules and the Mac twin can only
come from the two tomes.

## 2. What to supply

Two files, both named `Installer Tome.mpq`. Keep them in separate folders.

| File | From | Pinned identity (tracked docs) |
|---|---|---|
| classic tome | the **Diablo II** (classic) **1.14b** installer | no whole-file hash was ever recorded. It must contain `Common\d2char/d2data/d2music/d2sfx/d2speech/d2video.mpq` + `Common\patch_d2.mpq` at their pinned sizes, so it is at least 1,537,007,697 B. The tool prints its sha256 so that it can be pinned from now on. |
| LoD tome | the **Diablo II: Lord of Destruction 1.14b** installer | 490,397,999 B, sha256 `8f8613c4b658f50a031ec2936a1012ddb3f187cb4b0c3c769c23fceaa47e00cc` ([D2S_114B_TABLE_MANIFEST.md](../reversing/D2S_114B_TABLE_MANIFEST.md)). It must contain `PC\Game.exe` `0680e266…` and `Common\patch_d2.mpq` `81470b76…` |

Where to get them: the classic installer downloads in your own Blizzard
account (the same installers whose `Installer.exe`/`Installer.app` halves
are still in the pack). The pins are for the **1.14b** installers. If the
account now serves a newer installer, the LoD pin will not match, and the
tool stops with exit 4 instead of building on unverified data. G3 cross-pinned
only the 1.14d *patchers* (MD5 `8f8e7896…` LoD, `0819cfe7…` classic). No
tracked document has an external MD5 for either tome.

Where to put them (either option works):

- **A (recommended)**: copy each file over its dangling symlink in the pack.
  Every tool with a default path then works unchanged (`intake.py`,
  `run_boot.py --install-data auto`, `g2_delta.py`, `asset_sweep_full.py`):
  - `…/pack/Diablo.II.v1.14b/Installer Tome.mpq`
  - `…/pack/Diablo.II.Lord.Of.Destruction.v1.14b/Installer Tome.mpq`
- **B**: put them anywhere and pass `--tome-classic` and `--tome-lod`. The tool
  then also writes `priv/pack-view/`, a symlink tree laid out like the pack.
  Export `D2R_PACK_DIR=<repo>/priv/pack-view` before
  `run_boot.py --install-data auto`.

## 3. The one command

```sh
cd /home/anders/.t3/worktrees/d2-recomp/t3code-0a611284
python3 tools/first_run/restore_game_data.py --dry-run   # checks inputs, writes nothing
python3 tools/first_run/restore_game_data.py             # restore + verify
#   option B:  ... --tome-classic /path/a/Installer\ Tome.mpq --tome-lod /path/b/Installer\ Tome.mpq
python3 tools/first_run/restore_game_data.py --verify-only   # later re-check of priv/
python3 tools/first_run/restore_game_data.py --list-pins     # the pin table (JSON)
```

What it does, in order:

1. Validates the inputs. It checks presence (and names dangling symlinks),
   size, and sha256/md5 where pinned. It checks tome membership through the
   block table plus in-tome member hashes, and says when the two tomes look
   swapped. It also runs each tome's own `(attributes)` CRC32 table through
   `mpq.verify_archive`.
2. Runs `tools/intake.py`, which builds the 1.14d tree. This is the pipeline
   G1 proved deterministic.
3. Runs `tools/fleet/g2_delta.py`, which writes the G2 delta-terminal
   members. Skip it with `--no-g2`.
4. Mirrors the LoD tome's program tree (everything except `Common\`) into
   `game/1.14b/`.
5. Installs into `priv/` with **no-overwrite** semantics:
   - an absent file is created (hard link, or copy) and made `0444`;
   - an identical existing file is left alone;
   - a **different** existing file is refused and reported. Nothing is ever
     deleted, so the files w90-pe restored are kept as they are.
6. Verifies every pin and prints the OK / MISSING / MISMATCH table. Then it
   writes `priv/manifest.json` (only if absent) and
   `priv/restore-reports/<UTC>.json`.

Budget: intake took about 30 s in G1. Here it took 27 s on synthetic tomes
with the real patchers. g2 has not been timed on real data. The `(attributes)`
CRC pass takes about 1 min per tome; skip it with `--no-attributes-check`.
Peak memory is estimated at a few GB, because the MPQ reader loads an
archive whole. Disk use in `priv/` is about 2 GB (G1). The
`reextract-2026-10-15/` copy costs nothing because it is hard links.

| Exit | Meaning |
|---|---|
| 0 | success (dry-run: inputs valid; verify-only: all required pins OK) |
| 2 | usage error (unsafe `--priv`/`--staging`) |
| 3 | **INPUT MISSING** — prints "WHAT TO SUPPLY" with the exact paths (today's state) |
| 4 | **INPUT INVALID** — wrong size/hash/membership/CRC, or swapped tomes |
| 5 | **STAGE FAILED** — intake/g2/tree failed; successful stages are still installed |
| 6 | **CONFLICT** — an existing priv/ file differs and was left untouched |
| 7 | **VERIFY FAILED** — a required pin is MISSING/MISMATCH or a report check failed |

When several apply, the precedence is 3, 4, 5, 7, 6.

### Layout it reconstructs (and who reads it)

| priv/ path | Produced by | Consumers (tracked) |
|---|---|---|
| `game/1.14b/PC/Game.exe` (+ `binkw32.dll`, `D2.LNG`, …) | LoD tome `PC\*` | `run_boot.py` DEF_IMAGE, `build_game.py`, `mac_twin.py`, PIPELINE.md, SIDECAR_ABI |
| `game/1.14b/PC-100x/*.dll`, `D2VidTst.exe` (1.07 DLL era) | LoD tome `PC-100x\*`, placed by content if named differently | the 20 `tests/glm_wave2/*_difftest_test.py` families |
| `game/1.14b/MAC/Diablo II` (+ the `.app` tree) | LoD tome `MAC\Diablo II.app\Contents\MacOS\Diablo II` | `tools/recomp/mac_twin.py` |
| `game/1.14d/*.mpq`, `D2.LNG`, `Game.exe`, loose files, `MANIFEST.txt`, `INTAKE_REPORT.json` | `tools/intake.py` | `run_boot.py --install-data auto` (10 MPQs + D2.LNG), `smoke.sh`, glm_wave2 tests |
| `game/1.14d/reextract-2026-10-15/` | the same files (hard links) | `g1_verify.py`, `g2_delta.py --fresh`, `scratch_114d_sandbox.py` |
| `game/1.14d/delta-2026-10-15/` | `tools/fleet/g2_delta.py` | `scratch_114d_sandbox.py`, `g2_pair_validation.py` |
| `manifest.json`, `restore-reports/` | this tool | bookkeeping (G7) |

Two honest limits:

- **`game/1.14d/patch_d2.mpq` comes back as G1's fresh `410e37ac…`
  (24,682,927 B), not the old `918ab736…`.** The old file was the
  stale-reader rebuild that G1 proved corrupt, and the current reader cannot
  reproduce it. The table lists the old value as SUPERSEDED.
  `tools/first_run/smoke.sh` still accepts only the old value; see the
  proposals.
- **The classic tome's own program tree is not extracted.** Nothing tracked
  references it.

## 4. First-boot runbook (ARM64 Linux host)

These are the steps that previously took the native build from nothing to
title, then character, then world entry. Sources:
[BOOT_INVENTORY_RESUME §6](../fleet/BOOT_INVENTORY_RESUME.md),
[BOOT_RUNNER](../reversing/BOOT_RUNNER.md),
[PIPELINE](../reversing/PIPELINE.md),
[BUILD_GAME](../reversing/BUILD_GAME.md),
[INTEGRATION_STATE](../fleet/INTEGRATION_STATE.md),
[W49_CHARACTER_CREATE](../fleet/W49_CHARACTER_CREATE.md).

Shared rules: use `nice -n 10`, at most `-j6`, and `MAXMEM=16G`. Each round
writes into its own `build/<round>/` (AGENTS.md); `<round>` below is yours.

The **Checked** column says what w90-kit could verify on 2026-10-28. Everything
marked NOT RUN still has to be executed.

| # | Step | Command | Checked 2026-10-28 |
|---|---|---|---|
| 0 | Gates on today's toolchain | `nice -n 10 make -j1 poc test runtime` | NOT RUN by w90-kit; [w90-gates](../fleet/status/w90-gates.md) reports green (gcc 16.1.1 / clang 22.1.8) |
| 1 | Check inputs | `python3 tools/first_run/restore_game_data.py --dry-run` | **RUN**: exit 3, both tomes "dangling symlink -> /srv/dev/agent-archives/…" |
| 2 | Restore priv/ | `python3 tools/first_run/restore_game_data.py` | NOT RUN (needs tomes). The pipeline ran end to end on synthetic tomes + the real patchers: 1.14d Game.exe/BNUpdate.exe/Patch.txt pins OK, intake stats full=1140 / targets=1232 / problems=0 == G1, g2 P1 pins MATCH |
| 3 | Pre-boot smoke | `bash tools/first_run/smoke.sh --fast --game-dir priv/game/1.14d` | **RUN** on today's partial priv/: 33 pass / 10 fail. The fails are exactly the 8 required tome MPQs, D2.LNG and patch_d2.mpq; the optional d2video/d2xvideo are SKIP. After step 2, expect one remaining FAIL (the patch_d2 identity; see proposals) |
| 4 | Ghidra seeded export of Game.exe 1.14b (needs only `priv/game/1.14b/PC/Game.exe`, already restored) | `MAXMEM=16G tools/ghidra/run_headless.sh -k game114b priv/game/1.14b/PC/Game.exe build/ghidra/game114b_next/baseline_meta.json` → `python3 tools/recomp/boot_trace.py codeptrs --code …baseline_meta.json priv/game/1.14b/PC/Game.exe -o …/seeds.json` → `MAXMEM=16G tools/ghidra/run_headless.sh -k game114b priv/game/1.14b/PC/Game.exe tools/ghidra/seed_functions.py …/seeds.json …/meta.json …/pcode.jsonl …/summary.txt`; wait for `d2r-seed: [OK]`, then publish to the canonical `build/ghidra/game114b_{meta.json,pcode.jsonl}` (PIPELINE.md "Canonical artifacts") | NOT RUN by w90-kit; [w90-lift](../fleet/status/w90-lift.md) is running it (baseline 10,517 functions == PIPELINE.md) |
| 5 | Gap supplement + recovery overlays | `tools/recomp/recover_boot_targets.py` (instrs / classify / thunks / seeds / postscript / validate); overlays re-decoded from `metadata/indirect/world-target-seeds.jsonl`; reviewed list via `tools/recomp/make_recovery_manifest.py` | NOT RUN; w90-lift owns it. The 7 `recovery/*/decoded.jsonl` were lost with build/ |
| 6 | Lift → `libgame114b.a` | `nice -n 10 python3 -B tools/recomp/build_game.py -j 6 --out build/<round>/game` (or `--supplement-manifest …` per BUILD_GAME.md) | NOT RUN. A plain build is a **new** archive identity. The historical `c4b27253…` was base + w22 overlay + contracts re-seal, so do not expect that hash |
| 7 | Boot preflight (no guest run) | `nice -n 10 python3 tools/recomp/run_boot.py --no-run --lib build/<round>/game/libgame114b.a --out build/<round>/preflight` | NOT RUN (needs step 6). Expect build ok and IAT preflight 334/334, unbound=0 |
| 8 | **Title → character → world** (create smoke, 39 steps) | `nice -n 10 python3 tools/recomp/run_boot.py --plan entry --timeout 65 --install-data auto --lib build/<round>/game/libgame114b.a --input metadata/boot/single-player-create.txt --out build/<round>/boot-create` (option B: prefix `D2R_PACK_DIR=$PWD/priv/pack-view`) | NOT RUN (needs steps 2 + 6). Expected (recorded ×2): input 39/39, stage frame_loop #30, `FleetHero.d2s` 335 B, plan status blocked rc=4 = the designed watchdog end, runner exit 0 |
| 9 | Walk / save / reload | Recipe B (`single-player-walkfix-route.txt`, `--timeout 260 --state-dir <seed>`), then C (`single-player-savepos-load.txt`, `--timeout 120`), as in BOOT_INVENTORY §6 | NOT RUN. The seed saves (`build/impl-walkfix/seed{1,2}`) are lost. Rebuild a seed: run 8, then a route boot whose SAVE AND EXIT writes the 980 B save, then copy that sandbox's `Diablo II/Save/` into `build/<round>/seed1/files/…` |
| 10 | Live game control (`gamectl.py`, `lane_run.sh`) | `tools/fleet/lane_run.sh RUN INPUT -- GAMECTL_ARGS` | BLOCKED: `lane_run.sh` boots through `build/w82-run3/run3.py`, which was never tracked and is lost (see proposals) |
| 11 | Apple build/export | [MAC_FIRST_RUN.md](MAC_FIRST_RUN.md); lane w90-apple | NOT RUN |

Screenshots from step 8 are written to `build/<round>/boot-create/entry.shots/`
as binary PPM, named `NN-<label>.ppm`. The final frame goes to
`entry.frame.ppm`. These are game pixels: they stay in `build/` and are never
committed. Any image viewer that reads PPM can open them. The recorded runs
(W49 run2 and impl-contracts ×2) showed:

| Shot | What a good run shows |
|---|---|
| `00-menu.ppm` | the title / main menu (after 300 presents); Single Player is clicked next at (400, 307) |
| `01-hero-before.ppm` | the character-class selection screen |
| `02-selected-form.ppm` | Barbarian selected, the name form open |
| `03-named-form.ppm` | the name `FleetHero` typed |
| `04-after-create.ppm` | OK clicked; the game is loading / creating |
| `05-world-or-blocker.ppm` | **world entry**: the Rogue Encampment with Warriv in frame. Any other picture means the blocker frame. Read the run's `report.json` |

The earlier PNG conversions are gone with `build/`. Regenerate them inside
`build/` only.

## 5. PROPOSAL (not implemented): keep the game files outside the worktree

The loss happened because the only copies of user-supplied data lived inside
paths that cleanups treat as disposable: a gitignored dir inside a worktree,
and an "agent archive". Proposal for root and the user:

1. Keep the real files at a durable host path outside every worktree and
   archive, for example `/data/d2-recomp-priv/`. It would hold `installers/`
   (the two tomes, the two patchers, a `SHA256SUMS`) and `priv/` (the
   restored tree).
2. Make `<worktree>/priv` a **symlink** to `/data/d2-recomp-priv/priv`, so a
   worktree cleanup only deletes the link. Point the pack's tome entries (or
   `D2R_PACK_DIR`) at `/data/d2-recomp-priv/installers/`.
3. Add the path to the host cleanup's never-delete list, and keep one off-box
   copy of the two tomes. They are the only inputs that cannot be re-derived.
4. Prerequisite code change (also a proposal): two tools resolve symlinks
   and then demand the result be under `<repo>/priv` or `<repo>/build`:
   `tools/intake.py destination()` and `tools/ghidra/seed_functions.py
   private_path()`. With `priv` as a symlink they would refuse
   `priv/game/...` paths. Both need to also accept the resolved target of
   `<repo>/priv`. `restore_game_data.py` already stages under `build/` and
   accepts any `--priv`; `run_boot.py` only reads `priv/`.

Related proposals for files this lane does not own (details in the
[w90-kit status](../fleet/status/w90-kit.md)):

- `tools/first_run/smoke.sh`: accept the G1 fresh `patch_d2.mpq` identity
  `410e37ac…` (24,682,927 B) next to `918ab736…`. Otherwise a restored
  `priv/game/1.14d` fails its patch_d2 check.
- Track the w82 boot runner `run3.py`, so that `tools/fleet/lane_run.sh` and
  `gamectl.py` runs (step 10) can be reproduced after a `build/` loss. It
  only ever lived in `build/w82-run3/`.
