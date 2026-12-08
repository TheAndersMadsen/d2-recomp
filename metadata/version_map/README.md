# version_map

Address-map work products for transferring community function names between
`Game.exe` builds. Method, validation, and precision: see
[docs/reversing/VERSION_MAP.md](../../docs/reversing/VERSION_MAP.md).

Tracked here: the tool (`tools/recomp/version_match.py`), its tests, and docs
only. All derived maps live under `build/version_map/` (gitignored) because
they are computed from Blizzard code layout; addresses/names/counts as facts
are fine, full per-function maps stay out of version control.

Build outputs (not tracked):

- `build/version_map/game_114b_114d.json` — canonical b→d map (seeded).
- `build/version_map/game_114b_114d_noseeds.json` — seed-free control run
  used to measure blind precision.
- `build/version_map/match_run{A,B}.log` — command logs with stats.
