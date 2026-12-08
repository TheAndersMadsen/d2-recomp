# FLEET_WAVE91 — CD-image intake

Launched 2026-10-28 by the root (Claude Opus 5.5), as Workflow run
`wf_6c9a25cb-880` (background task `w1yn88m99`). It runs alongside wave 90's
w90-lift and w90-apple lanes.

## Inputs (root, 2026-10-28)

The user supplied four retail CD images from their Mac: install, play,
cinematics and LoD. Root copied them to `/data/d2-recomp-priv/iso/` and
verified each with sha256 against the Mac copy. This is a durable store
outside the worktree.

Root extracted the ten data MPQs to `/data/d2-recomp-priv/cd/` (0444, hashes
in `SHA256SUMS`). Against the 1.14b-install pins:
- seven are exact matches: d2data, d2char, d2speech, d2video, d2xmusic,
  d2xtalk and d2xvideo;
- three are CD variants: d2exp (same size, different bytes), d2sfx and
  d2music.

Still missing from the old install:
- the 1.14b `patch_d2.mpq`, which shipped only in the LoD tome;
- `D2.LNG`. The install disc's `SETUP.MPQ` entry 27 is exactly 1,536 bytes,
  but it is encrypted and the archive has no listfile.

## Lanes (Opus 5.5 workflow agents; each has one refuting verifier)

| lane | owns | goal |
|---|---|---|
| w91-lng | `build/w91-lng/`; `/data/d2-recomp-priv/recovered/D2.LNG*`; optional new `tools/mpq_keyrecover*.py`; status | Recover `D2.LNG` from `SETUP.MPQ` (name or key recovery) and check it against pin `443b06d9…` |
| w91-patch | `build/w91-patch/`; `/data/d2-recomp-priv/recovered/patch_d2-1.14d/`; `docs/fleet/PATCH_D2_FROM_CD.md`; status | Build the 1.14d `patch_d2.mpq` over the CD bases, resolving the 164 delta targets. Measure 1.14b compatibility against the tracked member pins. |
| w91-cd (after both) | `tools/first_run/restore_game_data{,_test}.py`; new `tools/first_run/iso9660.py`; `RESTORE_GAME_DATA.md`; the data files in `priv/game/**`; status | Add a `--cd` restore mode, place the data into `priv/` as durable symlinks, and label the provenance of every file |

Next, once w90-lift has produced `libgame114b.a` and wave 91 has an
install, a boot lane runs the native entry → title → character → world
path with screenshots. It owns any `run_boot.py --patch-d2` override.

## Wave 92a (launched in parallel, 2026-10-28)

Workflow run `wf_0b1439bb-1e2` (task `wvzch9jai`). Lane **w92-lift114d**
covers steps 2 and 3 of REPOINT_114D_PLAN §3:
- the 1.14d boot plan, verifying the 2026-10-16 WIP candidates from the
  backup;
- the seeded export and `build_game.py` for 1.14d, with the 1.14b default
  path regression-proven byte-identical;
- the import preflight and the entry plan.

It owns `metadata/boot/*_114d.*`, minimal changes to `build_game.py`,
`boot_trace.py` and `seed_functions.py`, and `tools/ghidra/**`. It does not
own `run_boot.py`.
