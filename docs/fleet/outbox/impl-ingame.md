# impl-ingame outbox — to root

## Result

**The in-world input extension EXECUTED: 50 new steps beyond the 39-step
baseline, 89/89 executed ×2, the guest consumed them alive in-world**
(message-pump +20, `TranslateAcceleratorA` 0→20 — a new API surface, HUD
text +67.5k calls, 8 new in-world screenshots: walk with camera scroll,
Warriv's greeting text box, hero re-pathed to Warriv, the in-game
OPTIONS/SAVE AND EXIT menu animating). Watchdog boundary unchanged by
design: rc=4, alive in the frame loop. Preflight 334/334 ×2.

## FILES (all new; nothing cited touched; no code changed)

- `metadata/boot/single-player-ingame.txt` — data-only input script,
  sha256 `725f4611…4e8bdd3` (frozen==executed, both report.json manifests).
  Replays the cited 39-step script verbatim, then 50 in-world steps.
- `build/impl-ingame/run/`, `build/impl-ingame/run2/` — the ×2 runs
  (tree_stable, sanitizer clean, 619 paths / 143 failed — identical
  request surface to baseline).
- `build/impl-ingame/png/` — PNG conversions of run 1's shots for review.
- `docs/fleet/status/impl-ingame.md` — full per-step measurement table.

## ×2

INPUT step streams (index/line/command/presents) byte-identical between the
runs; INPUT done at presents=1144 both; every replay-step present count
byte-matches the cited baseline before divergence. Shot PPM bytes differ
across runs — as they do in the cited baseline's own ×2 (animated rain/
torches/pentagram); the step stream is the reproducible layer.

## Honest limits

No attack swing is provable from town (grammar is target-agnostic; no
monster under any cursor — the attempt click resolved as a walk, visibly).
The inventory `I` toggle remains unproven: my ESC opened the modal in-game
menu which swallowed both presses. Both are precisely scoped in the status
doc with rerun shapes.

## Gates

`make poc test runtime` exit 0 (59 PASS / 0 FAIL); repo_guard clean (0
violations); boot ×2 as above.
