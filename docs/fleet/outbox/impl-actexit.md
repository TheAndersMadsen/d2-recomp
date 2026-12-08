# impl-actexit — the act-exit probe (wave-44)

Status: LANDED 2026-10-11. The act-exit milestone is **NOT closed: the
area transition did not fire in 11 instrumented runs** — the gap is
precisely named with instrumented negative evidence.

## What was proven

- The proven create prefix reaches world entry at presents=888 every run.
- Walk-hold + two SE legs put the hero at the camp's east corner beside
  Warriv's cart.
- **Two-stage spawn replication** (the key invention): the sealed w32
  bridge-exit route started from a saved-character load whose spawn tile
  is 1–2 tiles off the create spawn (pixel-identical frames, different
  click destinations — the root cause of iterations 1–7's failures).
  Stage 1 (`single-player-actexit-save.txt`) saves the hero unwalked;
  stage 2 (`single-player-actexit-route.txt`) seeds it via
  `--state-dir files/` and replays the sealed winning route.
- Runs 8–11 walked the hero OUT of the Rogue Camp: outside the stockade
  on the exit road, past the gate's stone steps, the Rogue sentry and
  the red flanking statues in frame, onto the bridge head at the moat
  crossing (run10/11) — the deepest in-world progression from a fresh
  create on this tree.

## The area-transition evidence (negative, instrumented)

- The automap label stays "Rogue Encampment" in every shot.
- Presents pacing is a flat 126–136/leg (no loading hitch).
- The API-kind surface is unchanged vs the 89-step baseline (22 kinds
  both; +FindNextFileA from the load flow, −DeleteFileA from the create
  flow; 624 vs 619 request lines).
- New-area state: NOT reached.

## The precisely-named gap

The last road segment — from the camp's SE-corner junction/bridge head
to the level border (~5–8 tiles per the sealed w32 observer; their
border crossed at tile (5019,4245), ~65 units past their entrance tile)
— is not reachable by scripted clicks at the reproducible framing
tolerance. The walkable band between the stockade and the moat is
narrower than the click tolerance; every aimed bearing (17 distinct
points + holds, all shot-bracketed) resolves onto the water/bank or
returns to the junction. Compounding cause measured: the loaded spawn
differs sub-tile from the sealed SaveHero tile, so each choke truncates
1–2 tiles early (the w32 lane itself needed 3 iterations for this
theater).

## Secondary named finding — the save-surface bound

Out-of-town SAVE-AND-EXIT completes to the title but the d2s rewrite
carries only the wall-clock stamp + sparse flags — the writer encodes
no walked position/level state (the 0x30 field is the timestamp,
refuting the position hypothesis), so the byte-level transition proof
cannot come from the d2s on this writer.

## Verification

`make poc test runtime` exit 0; repo_guard clean; tree delta = 8
data-only input scripts; no git commands, no Blizzard bytes.

## NEXT

1. Offline walkability read of the Rogue Camp town ds1 around the gate
   (the runtime has the ds1 parser) to derive sub-tile-accurate walk
   targets for the final band.
2. Or a 1-tile click sweep hugging the wall base (y≈255–275 at
   x≈500–650, ~half a tile lower than tried).
3. Or close the v1.6 automap-alignment surface and aim from the live
   map.
4. The save-surface question (no position encoding in the 980-byte
   writer) is worth a lane of its own — it bounds what any save-byte
   proof can show.
