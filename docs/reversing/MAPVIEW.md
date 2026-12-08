# MAPVIEW.md — DS1/DT1 viewer and cross-check oracle

Owner: w15-mapview (wave 15). Predecessor: asset-finisher (wave 10)
mission of record; the tool arrived as an untracked inherited draft and
was recovered this wave. Format facts live in
[MAP_ASSETS.md](MAP_ASSETS.md) (the C decoder package this tool
cross-checks); this file documents the tool itself.

## What it is

`tools/mapview.py` — stdlib-only Python implementations of the DT1 and
DS1 decoders plus an isometric compositor. Purpose: an independent
oracle for `runtime/src/{dt1,ds1}.c` on real assets (per-tile FNV-1a
hashes and the DS1 layer hash must match the C decoders byte for byte),
and a quick private preview renderer (floors → shadows → lower walls →
upper walls → roofs, painter order). It renders nothing in-game and
makes no gameplay claims.

## Usage

    mapview.py dt1 FILE.dt1 [--pal pal.dat] [--tile N] [-o out.png] [--hash]
    mapview.py ds1 FILE.ds1 [--hash]
    mapview.py render FILE.ds1 --tiles a.dt1 [b.dt1 ...] --pal pal.dat \
            [--pl2 Pal.pl2] [--scale S] -o out.png

`ds1` prints the parsed header (version, grid, act/subst, stream
counts, file references) and the layer hash. `dt1` prints one line per
tile with a canvas hash; with `--tile N --pal P -o OUT` it also writes
that tile as a PNG. `render` composes a DS1 with its DT1s; missing
`(orientation, style, sequence)` keys are reported as a WARNING and
skipped (deterministic pick `opts[prop % n]` where the game rolls a
seeded random — fine for previews, not a game-render oracle).

## Error contract (fixed this wave)

Input/path problems exit non-zero with a one-line
`tool: path: reason` message on stderr — never a traceback. Exit 0 on
success, 1 on data/input errors, 2 on argparse usage errors. Covered:
missing files, directories passed as files, short palettes/PL2s,
truncated DT1s (header, tile body, block headers, block data, RLE
pairs) and truncated DS1s (layer streams, unterminated file names,
object/substitution/NPC-path tables — the latter three crashed with
raw `struct.error`/`ValueError` before), `--scale` < 1, `-o` without
`--pal`, and out-of-range `--tile`.

## Defects found and fixed this wave (both inherited)

1. **Layer-hash stream order.** `ds1_layer_hash` hashed all wall grids,
   then all orientation grids. The C `build/ds1_test` FILE-mode oracle
   (and the tool's own docstring) interleave `(wall, orient)` grid
   *pairs*: wall0, orient0, wall1, orient1, floors, shadow, subst. The
   two only agreed when `walls == 1`, so single-wall fixtures could
   never catch it. On `townN1.ds1` (walls=2) Python reported
   `a1919a65` where C reported `63df7e45`; after the fix both report
   `63df7e45`.
2. **Isometric row decode.** The iso branch wrote `enc[idx]` (the row's
   first byte) to every pixel of a row, advancing `idx` only once per
   row; the format is one byte per pixel (15 rows totalling 256). Fixed
   to `enc[idx + k]`. Before the fix, Python per-tile hashes on real
   iso tiles diverged from C; after, all match (below).

No gameplay semantics, render order, or C-decoder behaviour was
changed; `runtime/src/{dt1,ds1}.c` are untouched.

## Verification evidence (all commands run in the worktree)

Synthetic suite (`tests/test_mapview.py`, no game assets; outputs to
unique per-run dirs under gitignored `build/w15-mapview/`):

    nice -n 10 python3 tests/test_mapview.py
    -> Ran 25 tests in 0.4s — OK

    25 tests: RLE tile decodes to exact authored indices; iso tile
    decodes the documented 256-pixel diamond; v2 DS1 golden layer hash
    363063e5; wall/orient interleave pinned against a 2-wall dict;
    v18 objects/NPC paths parse; missing file, directory input, and
    seven truncation shapes exit non-zero with clean messages and no
    traceback (in-process and via subprocess exit codes); usage errors
    (`-o` without `--pal`, `--scale 0`) exit 2; render PNG dimensions
    and byte-determinism across reruns.

Real-asset read-only cross-check (private gitignored inputs under
`build/assets/map/`; C binaries are w13's verified frozen builds):

    python3 tools/mapview.py ds1 build/assets/map/townN1.ds1 --hash
    -> version 18, 57x41 cells, act=0 subst=0, streams=6,
       nonzero-cells=3120, layerhash=63df7e45   [= C decoder value]

    for f in floor fence trees objects: (C vs Python per-tile hashes)
    -> floor: 144/144 match, fence: 31/31, trees: 110/110 decodable
       (117 in header, 7 bad-dims skipped by both), objects: 91/91 —
       376/376 tile hashes identical to build/w13-map-assets/dt1_test_gcc

Private preview (deterministic, byte-identical rerun, sha256
516f1937fad77b9176496f4c9102708e4f84533f867a3f74bb6845bc44985a43):

    mapview.py render build/assets/map/townN1.ds1 --tiles floor.dt1
      fence.dt1 trees.dt1 objects.dt1 --pal pal.dat --pl2 Pal.PL2
      -o build/w15-mapview/townN1-preview/townN1.png
    -> 7840x3928 PNG; wall/fence/tree geometry composes at correct
       diamond positions; 215 tile keys warned missing, so floors are
       mostly absent — townN1 references .tg1 groups (floor.tg1 etc.)
       not present as DT1s here; .tg1->.dt1 mapping is DRLG/pipeline
       territory, not this tool.

`python3 tools/repo_guard.py tree` -> clean. No Blizzard bytes in
tracked files: tests are synthetic; real assets and previews live only
under gitignored `build/`.

## Known limitations

- The tile pick for previews is deterministic (`prop % n`), not the
  game's seeded random — previews, not render-oracle evidence.
- PL2 use is limited to the 50% shadow blend table at fixed offset
  0x13500 (see `d2r/d2pal.h`); other transforms are not applied.
- `.tg1` tileset expansion is out of scope (w15-map-trace domain).
- Windows-only field semantics (e.g. DS1 v18 `act` 0- vs 1-based) are
  as documented in MAP_ASSETS.md "Known open questions".
