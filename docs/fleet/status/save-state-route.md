# Save-state route readiness — 2026-10-11

STATUS: done; READY TO COMMIT.

FILES: `docs/fleet/WAYPOINT_NEXT_ROUTE.md`, this status file.

Bounded readonly inspection found no Cold Plains exit/waypoint position in the
named walkfix/actexit/waypoint evidence. Both walkfix automap captures were
visually inspected. Town grid artifacts only explain camp bridge collision.
Waypoint owner independently confirms no retained Cold Plains coordinates.

Concrete prerequisite: existing corridor route belongs to walkfix seed bundles
with map ID `0x27defd11`, whereas current waypoint seed is `0x28f250c7`; exact
six save/sidecar paths and hashes are in the report. Difference does not prove
complete RNG state. Recommend a private matching walkfix replay plus bounded
exploration, not transplanting current pad clicks or assuming an exit position.
Canonical archive exists now, so W45's old missing-input status is historical;
current-source rebuild/gameplay acceptance remains separate.

VERIFY:

- `python3 build/save-state-route/verify_seeds.py` -> exit 0, three d2s IDs/hashes
  and three .map hashes match the report. This independently reads offset 0xAB.
- Readonly inventory/hash script -> exit 0; output retained in
  `build/save-state-route/inventory.json`; exact archive sizes/hashes in report.
- No boot, build, extraction, original-save write or git action performed.

PROPOSALS: root owns next bounded gameplay run and reproducibility work.
NEXT: establish Blood Moor replay baseline, then discover Cold Plains using
ordinary inputs and fresh visible evidence. No invented coordinates.
