# Next waypoint route: bounded readiness assessment

2026-10-11, save-state-check. Recommendation: use a private copy of the retained
**walkfix seed bundle and matching retained executable** for a bounded normal
exploration extension from the proven Blood Moor crossing. The next experiment
should locate the Cold Plains transition; activation of its waypoint and actual
travel are later acceptance steps. No retained evidence inspected here supplies
Cold Plains exit or waypoint coordinates. Do not describe a complete route as
ready or transplant the current town-pad route onto a different seed.

## Evidence inspected

- `build/impl-walkfix/REPORT.md`, `build/impl-actexit/REPORT.md`,
  `docs/fleet/outbox/w32-bridge-exit.md`, and
  `metadata/boot/single-player-walkfix-route.txt`: camp-to-Blood-Moor crossing
  is reproduced twice. The calibrated aperture/crossing sequence ends in the
  moor, not at Cold Plains. W32's historical observer separately corroborated
  level1→level2 and room containment; its coordinates are not a level3 route.
- Visually inspected both `build/impl-walkfix/png{1,2}/25-route-20-automap-after.png`.
  Both label Blood Moor and show the explored camp/near-bank fragment. Neither
  shows an identifiable Cold Plains exit or destination waypoint. Different
  visible terrain/hero surroundings reinforce that the whole generated layout
  and exact position are not established merely by the shared map ID.
- `build/impl-walkfix/{townmap.py,townmap.txt,walkscan.py,grid.json,grid.txt}`
  cover townN1/townE1 and neighboring **town** stamps. These are the bridge
  collision explanation, not a generated wilderness level/exit map. Retained
  `.map`/`.ma0` files exist but were not decoded into a validated exit/object
  coordinate map in this bounded task.
- `docs/fleet/WAYPOINT_OPEN.md` and the executed run3 candidate script establish
  pad approach/opening for its own seed. Only Rogue Encampment is available.
  waypoint_resume confirms no Cold Plains coordinates in its retained evidence;
  run4 close/reopen is a UI exercise, not wilderness exploration.

This is a bounded inspection of the named evidence, not proof that no relevant
artifact exists anywhere in the repository.

## Seed identities matter

The following reads were performed directly on the current retained files.
All `.d2s` entries are 980 bytes; map ID is the little-endian u32 at `0xAB`.
All have difficulty `80 00 00` and Normal waypoint mask `01 00 00 00 00`.

| File | SHA256 | Map ID |
|---|---|---|
| `build/impl-walkfix/seed1/files/Diablo II/Save/FleetHero.d2s` | `d20cd68f37fde02a40e0674e4659c425cb881322070902adb204662186810047` | `0x27defd11` |
| `build/impl-walkfix/seed2/files/Diablo II/Save/FleetHero.d2s` | `15438e06ee9e0b8b756c7737043dd3ed76935a3186d02b9f7a1dcadd7fc8c0b1` | `0x27defd11` |
| `build/waypoint-resume/run3/sandbox/Diablo II/Save/FleetHero.d2s` | `7a50a464297fdbc2c93b6dea8e6a3609913833c63b65d120f30168d36c0f9870` | `0x28f250c7` |

| Sidecar, 24 bytes each | SHA256 |
|---|---|
| `build/impl-walkfix/seed1/files/Diablo II/Save/FleetHero.map` | `2c2e0b4d313deae7f5b7b474b4e699bca7eaaca52d107bb8f602fb8c3a0d7991` |
| `build/impl-walkfix/seed2/files/Diablo II/Save/FleetHero.map` | `2c2e0b4d313deae7f5b7b474b4e699bca7eaaca52d107bb8f602fb8c3a0d7991` |
| `build/waypoint-resume/run3/sandbox/Diablo II/Save/FleetHero.map` | `65d412f400bb5b9508fcc1b758ad4ca94cb20ef608c7d671adfdccab3c23d6fa` |

This establishes a map-ID and sidecar mismatch, **not complete RNG-state
reconstruction**, exact generated-level equivalence, or a guarantee the old
screen clicks transfer. The current seed directories are observations at audit
time; the next runner must pin their identities against its chosen historical
manifest before declaring an exact replay. Copy the entire matching save bundle;
do not mix sidecars or overwrite the source. Saving in Blood Moor still reloads
at town; a later run must replay the approach.

Independent repeat command (stdlib, no game parser):

```sh
python3 build/save-state-route/verify_seeds.py
```

The retained verifier prints all six paths/full hashes above and computes map
IDs directly from `int.from_bytes(b[0xab:0xaf], 'little')`. Snapshot metadata and
screenshot/probe hashes are in `build/save-state-route/inventory.json`.

## Shortest actionable experiment

1. Freeze a new private sandbox from a chosen walkfix run, copy its matching
   retained save bundle and executable, and record their hashes. Preserve the
   original runs. Do not append the camp-spawn route to the current pad position.
2. Replay `single-player-walkfix-route.txt` through `route-20-automap-after`.
   Replace its save/exit tail with a small, explicitly bounded exploration
   extension. First require the expected Blood Moor label and visible crossing
   landmarks. Stop if this baseline fails rather than treating later clicks as
   calibrated. An existing matching read-only room observer can corroborate
   position if available; do not invent or inject an exit destination.
3. Choose subsequent ordinary clicks from freshly captured terrain/automap,
   with a shot after each short leg. The first new acceptance is a visible
   **Cold Plains** area label, preferably corroborated by validated room-level
   observation. No specific unexplored direction or pixel coordinate is justified
   by the retained evidence. Keep death/obstruction/stall visible and stop at the
   assigned budget; a full waypoint route is not promised for one boot.
4. Once reached, locate and activate its waypoint through normal input, verify
   the second available row, execute actual travel, then save/reload and inspect
   the Normal mask at `0x283`. For a town+Cold-Plains-only save the anticipated
   low byte is `03`; treat this as an acceptance expectation requiring gameplay
   evidence, not permission to edit bits. Preserve other difficulties and unknown
   bytes; validate checksum. Act remains Act I, so no act-travel flag change is
   required by this within-act target.

## Archive recovery is a separate reproducibility task

The historical W45 missing-archive message is not today's inventory:
`build/game/libgame114b.a` exists, 55,836,248 bytes, SHA256
`c4b272536294c60767f48ce2f0037a169622c1a5c3ea991b450b776b64ccbea1`.
The private W45 replacement also exists, 55,837,040 bytes, SHA256
`527cdcff8e48c0b418caecffaded0c0280448ea655c04dcc8771d46a1dd2559c`.
These were hashed read-only, not rebuilt or accepted anew.

`W45_ARCHIVE_RECOVERY.md` records that replacement's diagnostic reached mpq_load
then guest-exit without a frame, with 322/334 bindings. Its remaining work is
proper asset/registry environment and current-build validation. That is real
engineering work but is not a prerequisite for another tightly scoped experiment
with a retained, already-running executable. Conversely, another retained-probe
success does not establish reproducibility from current sources. The two tasks
should have separate acceptance criteria and retain their own provenance.

No boots, extraction, reverse-engineering expansion, save mutations, builds or
runtime changes were performed for this assessment. All saves are generated by
this runtime; no retail equivalence is claimed.
