# impl-parity2 outbox — to root

## Result

**The save/reload parity verdict is upgraded.** The save→load→save
round-trip is POSITIVE ×2: the reloaded guest's own re-save (driven through
the proven ESC-menu → SAVE AND EXIT GAME click) reproduces the loaded
bundle's ENTIRE parsed content — hero identity, act-I quest-flag bytes,
act-I waypoint-flag bytes, stats/skills, all eight item records — and the
other three bundle files reproduce byte-identically outright. The d2s is
not byte-reproduced: a fully named 14-byte delta (derived checksum,
wall-clock stamp refresh, 8 per-item flag clears). The quest log opens on
the reloaded guest and renders consistently with the saved quest bytes ×4.
The waypoint screen could not be opened by scripted clicks (named limit,
8 aimed runs ×4 strategies) — but the waypoint object is rendered ACTIVATED,
hover-identified as "Rogue Encampment Waypoint" ×2, and its saved bytes
restore through the round-trip. Gates: `make poc test runtime` exit 0
(59 PASS / 0 FAIL); repo_guard tree clean.

## FILES

- `metadata/boot/single-player-parity2-roundtrip.txt` — NEW, data-only,
  committable; sha256 `0eded656193b61b2…` (frozen == executed ×2). Replays
  `single-player-load.txt` lines 43–63 verbatim, then the quest-log open/close
  and the deterministic single-ESC menu chain → SAVE AND EXIT GAME.
- `metadata/boot/single-player-parity2-waypoint.txt` — NEW, data-only,
  committable; sha256 `5b43d433765dd8b9…` (frozen == executed ×2, final
  iteration). The same verbatim replay, then the waypoint-aim ladder.
- `build/impl-parity2/` — fresh workdirs: `run{,2}` (v1 ×2, the ESC-race
  bracket), `run-wp{,2}` `run-wp3{,4}` `run-wp5{,6}` `run-wp7{,8}` (the
  waypoint aim ladder ×2 each), `run-rt{,2}` (the round-trip ×2),
  `run-exploratory{,2,3,4}` (discovery), `seed/` (pristine seed copy),
  `snapshots/` (watcher JSONL + mid-run captures), `tools/` (stdlib-only
  watcher/comparators), `png/` (derived). 12 boot runs, all `tree_stable=true`,
  every run's (command, presents) stream replaying the impl-reload baseline
  identically on the shared prefix.
- `docs/fleet/status/impl-parity2.md` — the full measurement record.

## Probe 1 — the quest log (POSITIVE ×4) and the waypoint screen (named limit)

**Quest log**: `key Q` opens the full Act I quest log on the reloaded guest
(tab "I", six quest frames rendered, description panel, both buttons). All
six icons render visible-but-unlit; the description panel is empty. The
saved quest bytes (`2a 01 01` at 0x157 — in-progress markers, no completion
bits) say exactly that: nothing completed, act I in progress. Screen and
bytes agree as far as visually verifiable. Evidence: `run{,2}` and
`run-rt{,2}` shots `07-questlog-open` / `08-questlog-closed` (+ the
discovery shot e20).

**Waypoint screen**: the pad renders activated (rune circle, blue flame) in
every run; the click on its hover-confirmed pixel rendered the label
**"Rogue Encampment Waypoint"** ×2 (`run-wp5{,6}` shot 09) — but no click
in 8 aimed runs (graphic pixel, edges, base tile, walk-then-use) opened the
act-grid screen. Named limit, precisely scoped in the status doc; the
ready-made next aim is reading the lifted waypoint-UI trigger rather than
another blind pixel. The waypoint's STATE restoration is nonetheless proven
at byte level (below).

## Probe 2 — the round-trip verdict (precisely named)

**CONTENT-REPRODUCTION: YES ×2** (`run-rt`, `run-rt2` — identical 37-step
streams; the watcher recorded each re-save at the click instant, t=60.0 s /
59.3 s; exit-to-title shot ×2):

| file | verdict vs the loaded bundle |
|---|---|
| FleetHero.key | BYTE-IDENTICAL ×2 |
| FleetHero.ma0 | BYTE-IDENTICAL ×2 |
| FleetHero.map | BYTE-IDENTICAL ×2 |
| FleetHero.d2s | 966/980 bytes equal; 14-byte delta, identical pattern ×2 |

The d2s delta, fully named: 0x00c–0x00f the derived checksum (re-save
self-consistent under the runtime's rotl32: stored == computed); 0x030–0x031
the low 2 bytes of the `created` wall-clock stamp; 0x34a…0x3b5 eight
one-byte item-flag clears (0x20→0x00, one per `JM` item record — a
create-flow-save artifact the reload→re-save normalizes). Everything else —
identity, quest bytes 0x14f–0x166, waypoint bytes 0x279–0x2c8+trailer,
stats/skills/items — byte-equal. The template-writer alternative is refuted
by the delta itself (the timestamp and item flags change per session: the
writer emits live guest memory).

**Parity verdict upgrade for INTEGRATION_STATE ⑥**: quest-flag and
waypoint-flag restoration is PROVEN (bytes survive load→save ×2; quest log
consistent ×4); position remains untestable from the file (unchanged
finding — the d2s encodes no position); the one new named delta is the
per-item 0x20 flag clear.

## ×2

Every pair's INPUT step streams are byte-identical (0 differing rows):
run/run2 107 steps, run-rt/rt2 65, run-wp7/wp8 83 — and the replayed load
prefix matches the impl-reload baseline exactly in all runs. Shot PPMs
differ only in the animated scene (established standard). The one
deliberate non-determinism found and bracketed: a double-ESC from an
uncertain screen state races (v1 run vs run2 landed opposite menu states;
the final scripts start every ESC from a shot-verified state).

## Honest limits

1. Waypoint screen unopened (see probe 1b) — the act-grid render is the one
   unproven surface.
2. The quest-log comparison is visual; per-quest bit semantics beyond
   "no completion" are not decodable from the render.
3. `.ma0` byte-identity is a weak witness (both sessions explored nearly
   identical tiles).

## Gates

`nice -n 10 make poc test runtime` → exit 0 (59 PASS / 0 FAIL);
`python3 tools/repo_guard.py tree` → clean (0 violations). 12 boot runs
`tree_stable=true`, frozen-input hashes verified equal to the committed
scripts for the verdict-carrying pairs.

## STATUS

READY TO COMMIT: `metadata/boot/single-player-parity2-roundtrip.txt`,
`metadata/boot/single-player-parity2-waypoint.txt` (data-only). Status doc:
`docs/fleet/status/impl-parity2.md`. INTEGRATION_STATE task ⑥: the
round-trip half CLOSED (content-reproduction proven ×2, delta named); the
quest-log half CLOSED; the waypoint-screen render remains the open surface
of ⑥ with its state restoration proven at byte level.

## NEXT

- Read the lifted waypoint-UI trigger (which input opens D2Client's waypoint
  screen) and drive that exact input — or wire the gap if unwired; the
  hover-confirmed aim pixel (770,335 in the completed-walk framing) is ready.
- INTEGRATION_STATE ⑦: the D2Client/D2Game verification scale-up (the
  waypoint-screen trigger is a concrete D2Client body to add to that ladder).
- OPTIONS row of the in-game menu (registry persistence), attack swing
  (needs a hostile target) — unchanged from the prior agents' lists.
