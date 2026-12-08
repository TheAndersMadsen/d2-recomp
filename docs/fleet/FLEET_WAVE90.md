# FLEET_WAVE90 — recovery after the 2026-10-25 worktree loss

Launched 2026-10-28 by the root (Claude Opus 5.5), as Workflow run
`wf_5762af08-928` (background task `w2ekhdxvr`) in session
`e467fa4b-5e25-4b83-a123-6e2a994410ef`.

## Why this wave exists

On 2026-10-25 a host cleanup deleted this worktree as "stale". It was
re-created from git on 2026-10-28 at HEAD `f47d5be7`. Every gitignored tree
was lost:
- `priv/`, the user's extracted game files;
- `build/`, the lifted C, `libgame114b.a`, and all run evidence and
  screenshots.

Both `Installer Tome.mpq` files in the pack are now dangling symlinks. They
point into `/srv/dev/agent-archives/`, which had been emptied by 2026-10-19.
No MPQ data exists on m1box.

What survives:
- the 1.14d patch exes in the pack;
- byte-exact Game.exe 1.14b (`0680e266…`) and 1.14d (`631066c1…`) inside the
  Ghidra MCP project gzfs;
- the uncommitted WIP from 2026-10-16, in
  `/srv/dev/backups/stale-worktrees-20261025/`. Root triages it; it is not to
  be applied blindly.

## Lanes (Opus 5.5 workflow agents; each has one independent refuting verifier)

| lane | owns | goal |
|---|---|---|
| w90-pe | `priv/**`, `build/w90-pe/`, status | Restore Game.exe 1.14b/1.14d byte-exact from the Ghidra FileBytes. Cross-derive 1.14d from LODPatch_114d.exe. Write the inventory of files that still need the installer tomes. |
| w90-gates | `build/w90-gates/`, status; minimal toolchain-drift fixes in `runtime/**` and `tests/**` | Gate baseline on gcc 16 / clang 22 / Python 3.14. Classify failures as NEEDS-PRIV, TOOLCHAIN-DRIFT or REAL-REGRESSION. |
| w90-kit | `tools/first_run/restore_game_data{,_test}.py`, `docs/platform/RESTORE_GAME_DATA.md`, `build/w90-kit/`, status | One command that rebuilds `priv/` from the tomes, plus the first-boot runbook. |
| w90-lift (after pe) | `build/w90-lift/`, status; minimal fixes in `tools/recomp/**` and `tools/ghidra/**` | Ghidra P-code export, `build_game.py`, boot probe preflight and `entry` plan. Measure where the boot stops. |
| w90-apple (after lift) | `build/w90-apple/`, status; minimal fixes in `platform/apple/**` | Linux-side Apple graph and ctest, plus the Mac export bundle for gaps A3/A4. Does not contact the Mac. |

Status files are `docs/fleet/status/w90-*.md`. Workers never write to git;
root verifies and commits.

## Needs the user

1. The two `Installer Tome.mpq` files (classic Diablo II and LoD, 1.14b
   classic installers). Nothing past the first archive open can run without
   them.
2. Permission to use the Mac (macOS 27.0, Xcode 27.1)
   as the Apple build and device host.
