# w21-table-provenance status

STATUS: done — bounded provenance investigation and actionable selection
gate documented. Complete five-table version matching remains unestablished;
no production integration or archive replacement is claimed.

FILES:
- docs/reversing/D2S_TABLE_PROVENANCE.md
- docs/fleet/status/w21-table-provenance.md
- outbox/w21-table-provenance.md (explicit user-owned path)
- Ignored: build/w21-table-provenance/current and run-j6zs8zth/

Read fleet instructions, wave21 brief, wave20 full status/outbox and itemdb
report, private audits/input hashes/results, local manifests, intake report,
intake/boot source metadata, asset-view report and libd2 checkout metadata.
No git writes, installations, downloads, schedules, delegation, archive
writes, validation changes, shared outputs or unowned edits. No C added;
compiler checks do not apply. Two distinct table members compared across
three existing archives; no complete-set extraction or broad suite rerun.

VERIFY (executed from repository root):

```sh
python3 build/w21-table-provenance/run-j6zs8zth/verify.py
python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only
python3 tools/repo_guard.py tree
```

Actual output (member hashes are fully recorded in document/results.json):

```text
suspect Armor sha256=5477308b3df9f6d08499e1a7f266c6152666b6a29ded96cddd8a5ecc158e96f0 cells={'74': 158} equals_libd2=False
suspect Weapons sha256=49fd3b01cd86f54ff5a011382574fa79046670ac094707bece6e9f327d88abad cells={'149': 14, '205': 9} equals_libd2=False
rebuilt Armor sha256=d8a4827d52807652f8de33d1b9b335ab8bdd40d1b60b5cbabce24ff9987b30fa cells={'74': 164} equals_libd2=True
rebuilt Weapons sha256=05a938e3fc0b8974bc722bfa8974f44e45e99d19c6877613ff731104b12b3536 cells={'149': 166, '205': 166} equals_libd2=True
installer Armor sha256=d8a4827d52807652f8de33d1b9b335ab8bdd40d1b60b5cbabce24ff9987b30fa cells={'74': 164} equals_libd2=True
installer Weapons sha256=05a938e3fc0b8974bc722bfa8974f44e45e99d19c6877613ff731104b12b3536 cells={'149': 166, '205': 166} equals_libd2=True
Independent raw seek/read: 2/2 equal; flags 0x81000000; no codec, encryption, or patch-file flag
Archive before/after SHA256: 3/3 unchanged
Rebuilt intake status: incomplete delta decoder: unimplemented
Patch raw stored payloads: 5/5 byte-identical; no compression or encryption
Existing complete table source hashes: 5/5 match
Live source comparison skipped by explicit --assets-only
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Findings: corrupt stored rows in the stale 918ab736… candidate are verified.
Current extraction/patch interpretation is not the cause. Historical stale
intake corruption is supported by existing reports, not independently
replayed. Installer-derived and later rebuilt Armor/Weapons match libd2;
this does not authenticate the other three tables or distinguish 1.14b
from 1.14d. The later intake explicitly leaves LoD Armor L2 and Weapons
L127 delta results unverified, despite classic full-payload records and
matching retained lengths/hashes. Never automatically select that candidate.

PROPOSALS: own outbox proposes immutable five-table provenance/hashes,
case-insensitive final patch target reconciliation, fail-closed schema
selection, and preservation of existing validation/unknown-item policy.
NEXT: data owner can authorize a complete installer-derived 1.14b bundle
audit against the actual executable; this lane stops at its two-member bound.

## READY TO COMMIT

Exact completed documentation paths:
- docs/reversing/D2S_TABLE_PROVENANCE.md
- docs/fleet/status/w21-table-provenance.md
- outbox/w21-table-provenance.md

Re-run the three VERIFY commands above. Do not stage ignored evidence or
assets. No full integration, real-save, world-frame, Apple-launch or
multiplayer acceptance. Existing 335-byte initial-save limit unchanged.
Aggregate checks remain with the assigned build owner; no broad shared
build was run by this documentation-only lane.
