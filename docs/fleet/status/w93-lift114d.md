# w93-lift114d — Game.exe 1.14d whole-program lift, boot metadata, and first native Rogue Encampment boot

Wave 93 (REPOINT_114D Steps 2–3 + live 1.14d native bring-up on m1box).
No git writes; root reviews and commits.

STATUS: **done**. Fresh Ghidra 12.1.4 relocation-seeded P-code export, decode-only
gap recovery, inline world jump-table recovery, whole-program lift/compile
(`libgame114d.a`, Clang 23.1.5 `-O1`, 0 errors, 0 warnings), verified
`metadata/boot/boot_path_114d.toml` + `metadata/boot/required_imports_114d.txt`,
371/371 IAT binding (`--require-bound all`), and the first live native ARM64 Linux
boot of Diablo II: Lord of Destruction **1.14d** through main menu (`V 1.14D`),
character creation (`FleetHero`), and **Rogue Encampment** (Warriv + Barbarian +
HUD + `FleetHero.d2s`, 1,082 GDI presents, 81,125,292 import calls, 0 traps, 0
unresolved).

## 1. Fresh Ghidra 12.1.4 seeded export (`priv/game/1.14d/Game.exe`)

Input PE: `priv/game/1.14d/Game.exe` (`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`,
3,618,792 B, base `0x400000`, entry `0x682985`, image size `0x5ba000`).
Persistent project `/tmp/opencode/ghidra-keep/w93-game114d` (`MAXMEM=16G`);
deleted after export (`~/GhidraProjects/agent.gpr` untouched).

- **Baseline** (wall 111 s, auto-analysis 100 s): **13,048** functions, 73
  exports, 371 imports (all with IAT slots), 5,587 strings (`capped=False`).
  Matches `GAMEEXE_CORPUS.md`'s 13,048 function census.
  `baseline_meta.json` sha256 `ae3e4d982d925898…` (2,414,724 B).
- **Relocation seeds** (`boot_trace.py codeptrs --code`): 5,970 relocated code
  pointers in data; **1,466** targets outside any function (`seeds.json`), 118
  inside function bodies.
- **Seeded export** (`tools/ghidra/seed_functions.py`, wall 136 s, `d2r-seed: [OK]`):
  - `meta.json`: **14,549** functions (14,413 non-thunk + 136 thunks), 73
    exports, 371 imports (all with IAT), 5,587 strings; sha256
    `ba0b8d4933d98afa…` (2,645,966 B). Matches the 2026-10-16 REPOINT_114D
    stage-2 headline count (14,549) exactly.
  - `pcode.jsonl`: **14,413** unique non-thunk entries, **3,785,370** raw P-code
    ops, 54 distinct opcodes, **0 `PCODEFAIL`**; `BRANCHIND` 701 (595 resolved,
    106 unresolved), `CALLIND` 4,799, direct `CALL` 76,111, 205 x87 float
    functions; sha256 `15610b5aa4a8080a…` (844,851,915 B).
  - Post-seed residual scan (`codeptrs --code`): 66 outside any function, 113
    inside function bodies.

## 2. Boot metadata verification (`boot_path_114d.toml` + `required_imports_114d.txt`)

Extracted the 2026-10-16 WIP candidate from
`/srv/dev/backups/stale-worktrees-20261025/d2-recomp_t3code-0a611284-untracked.tgz`
into scratch `build/w93-114d/lift/candidates/` and machine-checked it against our
fresh `build/w93-114d/lift/boot_index.json` (`c9ecc7b16bfd89e8…`, 14,413
functions, 4,799 `CALLIND`, 106 unresolved `BRANCHIND`):

- Every stage VA, root, stop, and pointer table in the 31-stage candidate
  resolved with **0 VA/root/table errors**. The WIP file had left all per-stage
  `imports = []` arrays empty (241 missing-import check errors).
- Populated all 241 per-stage `imports = [...]` entries into
  `metadata/boot/boot_path_114d.toml` (`01f24dbc8b2e7fd3…`, 20,996 B) and
  regenerated `metadata/boot/required_imports_114d.txt` (`7e6700bdbfbff61a…`,
  9,377 B — **byte-identical** to the 2026-10-16 candidate).
- `boot_trace.py check` result: **31 stages, 1,170 functions, 228 imports in
  slice (188 core / 1,049 functions, 40 diag-only); 0 errors, 1 warning**
  (non-jump metadata thunk `0x0069004a` `thunk_FUN_0069006e`, size 18 — the
  exact 1.14d twin of 1.14b's `0x00690bfd`, recovered by decode-only gaps below).

## 3. Gap recovery & world jump-table supplement

1. **Canonical decode-only gaps** (`build/w93-114d/lift/scripts/gaps_driver.py`,
   identical to `recover_boot_targets.py gaps` with throwaway projects under
   `/tmp/opencode/w93-lift114d-gaps-*`, deleted after every round):
   - Round 0: 207 seeds (207 new) → 211 records, 3,014 instructions, 4 problems.
   - Round 1: 3 seeds (2 new) → 0 records, 0 instructions, 2 problems.
   - Round 2: fixpoint (0 new).
   - Output `build/w93-114d/lift/ghidra/game114d_gaps.jsonl`
     (`3f4f566bb980c354…`, 3,444,615 B): **211 records, 3,014 instructions,
     15,191 ops, 8 alt seeds**, problems `{'undecodable': 4, 'overlaps-listed': 2}`.
     Confirms `0x0069004a` (non-jump thunk) is decoded as a body.
2. **1.14d unresolved inline jump-table recovery**
   (`build/w93-114d/lift/scripts/world_gaps_driver.py`):
   - Initial live `single-player-create.txt` run created `FleetHero.key` and
     trapped entering world setup on unresolved `BRANCHIND` at `0x00555368`
     (`f_00555230+0x138`, `cmp dword [ebp-4], 5; ja 0x555443; jmp [eax*4 + 0x5554e8]`,
     the 1.14d twin of 1.14b's `0x0055340f` world jump table).
   - Binary-wide scan of all 106 unresolved `BRANCHIND`s in 1.14d found only
     **2** unresolved inline `jmp [reg*4 + table]` sites: `0x00555368` (6
     relocated slots at `0x5554e8`, 6 unique targets) and `0x006bdfbe` (26
     relocated slots at `0x6be128`, 9 unique targets).
   - Decoded all 15 targets (`world_114d_gaps.jsonl`, `0fc1ee6d5cbfef15…`,
     71,920 B): **14 records, 105 instructions, 321 ops, 0 alt seeds, 0
     problems**, plus the `jumptables` header for both sites.

## 4. Whole-program lift and compile (`libgame114d.a`)

Toolchain: Clang 23.1.5 (`aarch64-unknown-linux-gnu`), `-std=c11 -O1
-fno-strict-aliasing -Wall -Wextra -Wno-unused-parameter`, `-j6`.
`tools/recomp/build_game.py` gained a minimal `--libname` parameter (defaulting
unchanged to `libgame114b.a`).

Final archive with `pcode.jsonl + game114d_gaps.jsonl + world_114d_gaps.jsonl`
and `metadata/win32-import-contracts.json` (380 contracts, after `w93-shims114d`):

- **14,638 functions + 135 thunks + 113 cross-body alt entries = 14,886 dispatch
  targets** (`targets.c` sha256 `882f78692b5a3872…`, 491,514 B).
- **74 shards (200/TU), 77 TUs**, **0 errors, 0 warnings**, lift 8.8 s, full
  compile wall 75.1 s (incremental `contracts.c`-only rebuild wall 1.0 s).
- Coverage: **3,800,854 / 3,800,882 ops lifted (99.999%)**, 2 hooked, 26
  trapped in 26 functions (`INT6-swi=16, INT3-swi=8, INT1-swi=1, INT4-swi=1`),
  313 fall-through edges.
- Archive `build/w93-114d/lift/game/libgame114d.a`: **61,387,104 B (61.4 MB),
  77 objects, sha256 `68c61c693cf0d8b311a5e4e50315da04d7f7f1a9acf60704e7f8bc883867c26c`**.

## 5. `run_boot.py` 1.14d support and live native boot progression

`tools/recomp/run_boot.py` gained minimal 1.14d support while keeping every
1.14b default untouched:

- `--game-version {1.14b,1.14d}` (default `1.14b`) and named plans
  `cookie114d` (`0x68c8a5`) and `entry114d` (`0x682985`), auto-selecting 1.14d
  image/metadata defaults and waiving the 2 1.14b-only default-lane shims
  (`KERNEL32!GetProfileStringA`, `USER32!RegisterWindowMessageA`, still logged
  as `UNUSED ... allowed`).
- Added `"win32_114d"` to `CENSUS_SPECULATIVE_LANES` so 1.14b boots remain
  unaffected by 1.14d-only shims.
- Aliases `--entry-va`, `--required-imports`, `--install-dir`; `--patch-d2`
  overlay option; dereferenced `cp -L --reflink=auto` in `install_data()` so
  symlinked CD/recovered MPQs in `priv/game/1.14d/` land as confined regular
  files inside each sandbox (0 confinement escapes).

### Measured boot progression (all runs `tree_stable=True`, `confinement.ok=True`)

| Run | Out dir | IAT bound | Result | Key evidence |
|---|---|---|---|---|
| 1. Pre-shims preflight (`--no-run`) | `boot-preflight` (before `w93-shims114d`) | **334/371** (37 unbound: 16 `rejected` in `kernel32_w` + 21 `none`; 18/18 sidecars bound) | `preflight` (rc 0) | Exact 37-import list fed `w93-shims114d`; first core blocker `fog_init`: `KERNEL32!CreateEventW`. |
| 2. Pre-shims `cookie` + `entry` (no MPQs) | `boot-nompq` | 334/371 | `cookie` returned (`eax=00a09540`, 5 imports); `entry` blocked at `0x4029a3` (`f_00402980+0x23`) | 1,198 imports through `version_paths` (#6), stopped at `KERNEL32!CreateEventW` in `fog_init` (#7). |
| 3. Post-`w93-shims114d` preflight (`--require-bound all`) | `boot-preflight` | **371/371 (0 unbound, 0 `LEVEL-MISMATCH`)** | `preflight` (rc 0) | `build: ok; 0 warnings`; `LANE win32_114d linked rc=0 registered=21`; `contracts=380`. |
| 4. `cookie114d` (`0x68c8a5`, `--require-bound all`) | `boot-cookie114d` | **371/371** | **`returned` (rc 0)** | `eax=9c6bb9d2`, 5 imports, 0 unresolved. |
| 5. Live `entry114d` menu boot (`priv/game/1.14d`, 25 s) | `boot-114d-full` | **371/371** | timeout rc 4 in `frame_loop` (`ret=004fa67a`) | **501 GDI presents**, 800×600 `entry114d.frame.png` (`d76ccc32…`) visually verified showing LoD main menu + **`V 1.14D`**, 67,044,052 imports, 0 unresolved, 0 traps (`UN_IMPL`: `WINTRUST!WinVerifyTrust` ×1). |
| 6. Live `entry114d` + `single-player-create.txt` (base+gaps) | `boot-114d-world` (run 1) | **371/371** | cpu-trap at `0x00555368` | Reached character select, named Barbarian `FleetHero`, wrote `FleetHero.key`, hit unresolved inline jump table `0x00555368 -> 0x0055536f`. |
| 7. Live `entry114d` + `single-player-create.txt` (+ `world_114d_gaps.jsonl`, 60 s) | `boot-114d-world` | **371/371** | timeout rc 4 in live world (`ret=006c7dc9`) | **39/39 input steps executed**, **1,082 GDI presents**, **81,125,292 imports, 0 unresolved, 0 traps**. `05-world-or-blocker.png` (`48f18d2c…`) visually verified in **Rogue Encampment** (Barbarian `FleetHero`, Warriv with quest marker, stash, rain, campfire, full HUD). Created `Save/FleetHero.d2s` (335 B, `2f259a00…`), `.key` (1,142 B), `.map` (24 B). |

## FILES

Tracked files created/modified (strictly within lane ownership):

- `metadata/boot/boot_path_114d.toml` (new — 31 verified 1.14d stages with full per-stage `imports`)
- `metadata/boot/required_imports_114d.txt` (new — 228 imports: 188 core, 40 diag-only)
- `tools/recomp/build_game.py` (minimal `--libname` parameter; 1.14b defaults unchanged)
- `tools/recomp/run_boot.py` (1.14d `--game-version`/`cookie114d`/`entry114d`, `"win32_114d"` in `CENSUS_SPECULATIVE_LANES`, `--install-dir`/`--patch-d2`/`--entry-va`/`--required-imports`, symlink-safe `cp -L --reflink=auto` into sandbox; 1.14b defaults unchanged)
- `docs/fleet/status/w93-lift114d.md` (this report)

Scratch / ignored artifacts retained under `build/w93-114d/lift/` (total `build/`
usage: 6.4 GiB; `/srv/dev` 57% used):

- `build/w93-114d/lift/ghidra/` (`baseline_meta.json`, `seeds.json`, `meta.json`, `pcode.jsonl`, `summary.txt`, `game114d_gaps.jsonl`, `world_114d_gaps.jsonl`)
- `build/w93-114d/lift/boot_index.json`
- `build/w93-114d/lift/game/` (`src/`, `obj/`, `libgame114d.a`, `build_report.json`)
- `build/w93-114d/lift/boot-{preflight,cookie114d,nompq,114d-full,114d-world}/`
- `build/w93-114d/lift/scripts/{gaps_driver.py,world_gaps_driver.py}`

Temporary Ghidra projects `/tmp/opencode/ghidra-keep/w93-game114d` and
`/tmp/opencode/w93-lift114d-*` are deleted.

## VERIFY

```sh
python3 tools/recomp/boot_trace.py check build/w93-114d/lift/boot_index.json \
    metadata/boot/boot_path_114d.toml --exe priv/game/1.14d/Game.exe
# -> 31 stages, 1170 functions, 228 imports in slice; 0 errors, 1 warnings (0x0069004a)

python3 tools/recomp/build_game.py \
    --pcode build/w93-114d/lift/ghidra/pcode.jsonl \
    --meta build/w93-114d/lift/ghidra/meta.json \
    --supplement build/w93-114d/lift/ghidra/game114d_gaps.jsonl \
    --supplement build/w93-114d/lift/ghidra/world_114d_gaps.jsonl \
    --image priv/game/1.14d/Game.exe --out build/w93-114d/lift/game \
    --libname libgame114d.a -j6
# -> 14,638 funcs + 135 thunks + 113 cross-body = 14,886 targets; 0 errors, 0 warnings

python3 tools/recomp/run_boot.py --game-version 1.14d \
    --lib build/w93-114d/lift/game/libgame114d.a \
    --out build/w93-114d/lift/boot-preflight --no-run --require-bound all
# -> preflight: 371/371 IAT imports bound; 0 unbound; 0 warnings

python3 tools/recomp/run_boot.py --plan cookie114d \
    --lib build/w93-114d/lift/game/libgame114d.a \
    --out build/w93-114d/lift/boot-cookie114d --require-bound all
# -> returned (rc=0), eax=9c6bb9d2, 5 imports

python3 tools/recomp/run_boot.py --plan entry114d \
    --lib build/w93-114d/lift/game/libgame114d.a \
    --install-dir priv/game/1.14d --input metadata/boot/single-player-create.txt \
    --out build/w93-114d/lift/boot-114d-world --timeout 60 --require-bound all
# -> 39/39 input steps, 1,082 presents, 81,125,292 imports, 0 unresolved, Rogue Encampment + FleetHero.d2s

python3 tools/recomp/test_build_game.py          # 26/26 OK
python3 tools/recomp/test_boot_trace.py          # 13/13 OK
python3 -m unittest tools/first_run/restore_game_data_test.py  # 39/39 OK
python3 tools/repo_guard.py tree                 # clean, 0 violations
```

## PROPOSALS (root-owned files)

1. **Track the 1.14d world jump-table seeds:** add
   `metadata/indirect/world-target-seeds-114d.jsonl` (or a 1.14d twin of
   `metadata/indirect/world-target-seeds.jsonl`) recording the 2 proven inline
   jump-table sites (`0x00555368`: 6 targets at `0x5554e8`; `0x006bdfbe`: 9
   unique targets at `0x6be128`) so future clean 1.14d re-lifts reproduce
   Rogue Encampment entry mechanically without re-discovering `0x00555368`.
2. **Promote/reference `libgame114d.a`:** decide whether to symlink or promote
   `build/w93-114d/lift/game/libgame114d.a` (`68c61c69…`) for downstream 1.14d
   gameplay/gamectl verification (REPOINT_114D Step 5 / V6 game-control audit
   against `w93-addr114d`'s `tools/fleet/game_control_addrs.py`).
3. **Update `tests/glm_wave1/abi_contract_test.py:86`:** flagged by
   `w93-shims114d` — still asserts `len == 343` instead of the new 380-contract
   catalogue.

## NEXT

1. Wire `w93-addr114d`'s 1.14d address table into `boot_probe.c` (`CTL_*`) and
   `gamectl.py`, then run REPOINT_114D V6 live game-control audit against
   `build/w93-114d/lift/game/libgame114d.a` + `priv/game/1.14d/` (live-verifying
   the 4 rule-candidate `.data` rows and `walkto` in Rogue Encampment).
2. Run a save-and-exit gameplay tail (REPOINT_114D V7) and verify the resulting
   1.14d `FleetHero.d2s` checksum/structure with the existing d2s postmortem
   checker.
3. Run the 1.14d corpus smoke subset (REPOINT_114D V8) before any default-flip
   commit.
