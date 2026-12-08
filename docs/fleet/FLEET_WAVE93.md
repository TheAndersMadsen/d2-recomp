# FLEET_WAVE93 — 1.14d CD-base intake, full 1.14d lift & boot, 1.14d address table, and w90-gates regressions

Launched 2026-12-07 by root on branch `t3/configure-recurring-scheduler-tick` (base `5dd2c8e9`).
Single round build directory per `AGENTS.md`: `build/w93-114d/`.

## Context & durable recovery

On 2026-12-07 the worktree was clean with `priv/` and `build/` absent (following post-2026-10-28 cleanups), while durable game data survived outside the worktree:

- `/data/d2-recomp-priv/iso/` — all 4 retail CD ISOs (`SHA256SUMS.{local,mac}` matched);
- `/data/d2-recomp-priv/cd/` — all 10 retail data MPQs extracted (`7/10` exact 1.14b/1.14d pins; `D2EXP`, `D2SFX`, `D2MUSIC` CD variants);
- `/data/d2-recomp-priv/recovered/D2.LNG` — exact pin match `443b06d9…` (1,536 B, recovered by wave 91 `w91-lng`);
- Pack 1.14d patchers (`D2Patch_114d.exe` `eea16f31…`, `LODPatch_114d.exe` `5ee5b6f0…`) — root re-extracted and pin-verified all 8 1.14d loose binaries (`Game.exe` `631066c1…`, `BNUpdate.exe`, `Patch.txt`, `binkw32.dll`, `ijl11.dll`, `SmackW32.dll`, `SystemSurvey.exe`, `BlizzardError.exe`) into both `priv/game/1.14d/` and `/data/d2-recomp-priv/recovered/1.14d-loose/`;
- Ghidra MCP (`~/GhidraProjects/agent.gpr`) — `/Game.exe-11e940` (1.14b) and `/Game114d.exe-af0ea9` (1.14d) remain loaded and analyzed;
- Backup tarball `/srv/dev/backups/stale-worktrees-20261025/d2-recomp_t3code-0a611284-untracked.tgz` — carries 2026-10-16 WIP `metadata/boot/boot_path_114d.toml` and `required_imports_114d.txt` candidates.

## Lanes (strict disjoint file ownership)

| lane | role | build subdir | owned tracked files | goal |
|---|---|---|---|---|
| `w93-patch` | Patch & CD Intake Engineer | `build/w93-114d/patch/` | `tools/first_run/restore_game_data{,_test}.py`, `tools/fleet/g2_delta.py` (if needed), `docs/fleet/PATCH_D2_FROM_CD.md`, `docs/fleet/status/w93-patch.md` | Assemble 1.14d `patch_d2.mpq` over CD bases + patchers, verify Python+C readback, wire `priv/game/1.14d/` symlinks, add `--cd` restore mode + tests, notify `w93-lift114d` |
| `w93-lift114d` | 1.14d Lifter & Boot Engineer | `build/w93-114d/lift/` | `metadata/boot/boot_path_114d.toml`, `metadata/boot/required_imports_114d.txt`, `tools/recomp/build_game.py`, `tools/recomp/run_boot.py`, `docs/fleet/status/w93-lift114d.md` | Fresh 1.14d Ghidra seeded P-code export, verify 1.14d boot plan, lift `libgame114d.a`, run 1.14d IAT preflight + cookie + native entry boot against `priv/game/1.14d/` |
| `w93-addr114d` | 1.14d Reverse Engineer | `build/w93-114d/addr/` | `docs/fleet/GAME_CONTROL_API_114D.md`, `tools/fleet/game_control_addrs.py`, `tools/fleet/test_game_control_addrs.py`, `docs/fleet/status/w93-addr114d.md` | Derive & body-verify all 1.14d `GAME_CONTROL_API` code/data rows + server-unit chain via read-only Ghidra MCP across 1.14b/1.14d, emit versioned address module + tests |
| `w93-gates` | Build & Regression Engineer | `build/w93-114d/gates/` | `Makefile` (wraps), `tools/check_all.sh` (`.github` snapshot), `tests/astra_wave{23,33,41,48,50,55,62,66,71}/*`, `tests/glm_wave{1,66,75}/*`, `docs/fleet/status/w93-gates.md` | Baseline gcc 16.1.1 + clang 23.1.5, land w90-gates P1–P5 + pin cascade, verify all 15 previously failing targets green |
| `w93-shims114d` | 1.14d Win32 Import Shims Engineer | `build/w93-114d/shims114d/` | `metadata/win32-import-contracts.json`, `runtime/include/d2r/win32_114d_adapters.h`, `runtime/src/win32_114d_adapters.c`, `tests/w93/win32_114d_adapters_test.c`, `docs/fleet/status/w93-shims114d.md` | Add the 37 1.14d-only Win32 contracts (16 `kernel32_w` + 21 new shims) and implement `d2r_register_win32_114d` to bring 1.14d preflight from 334/371 to 371/371 and unblock native 1.14d boot past `CreateEventW` |

Root fixed Clang 23.1.5 `-Wunused-but-set-global` in `runtime/src/user32shim.c` (`g_clipboard_hwnd`, `g_clip_active`). Workers never write to git; root reviews, cross-verifies, integrates, and commits.
