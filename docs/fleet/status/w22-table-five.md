# w22-table-five status

STATUS: done — bounded exact-target five-table provenance audit and facts
manifest. Runtime enforcement remains unimplemented; separate 1.14d intake
remains incomplete. No claim of publisher authenticity or gameplay proof.

FILES:
- docs/reversing/D2S_114B_TABLE_MANIFEST.md
- metadata/assets/d2s_114b_tables.json
- docs/fleet/status/w22-table-five.md
- outbox/w22-table-five.md

Ignored evidence: build/w22-table-five/run-9k335nqt/ (frozen reader,
audit.py, verify.log, unique audit result directories) and own current pointer.

Read full fleet/wave22 instructions, wave21 status/outbox/provenance, wave20
status/outbox and private audits, intake source/report, boot source and drlg
provenance. Preserved inherited dirt. Only owned paths edited. No git writes,
delegation, installations, downloads, schedules, archive mutation, shared
outputs, C drafts, compiler runs or boots. Aggregate build verification stays
with w21-aggregate; no make poc/test/runtime claim from this lane.

VERIFY (executed from repository root):

```sh
nice -n 10 python3 build/w22-table-five/run-9k335nqt/audit.py
python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only
python3 tools/repo_guard.py tree
```

Actual output:

```text
Target matches installer PC\Game.exe: True; sha256=0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178
Fixed file/product version: [1, 14, 1, 68] [1, 14, 1, 256]
Installer patch matches existing archive: True; sha256=81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc
Armor 76370 d8a4827d52807652f8de33d1b9b335ab8bdd40d1b60b5cbabce24ff9987b30fa equals_libd2=True
Weapons 118029 05a938e3fc0b8974bc722bfa8974f44e45e99d19c6877613ff731104b12b3536 equals_libd2=True
Misc 55821 f7fa37ae4f7cdb3f5337a28a55b3876fc27aef066822b3268933e56b636b50f0 equals_libd2=True
ItemTypes 8775 d399dc5d0f3a3e1a4f1eb611dabef8311b7025392c416f58dc26baff93af3550 equals_libd2=True
ItemStatCost 40109 ee7fa82b48e0c4f27a566334b2da13cf1c83f5c4c0439552084a231cb5938375 equals_libd2=True
Read-only source rehash: unchanged
Rebuilt intake: incomplete delta decoder: unimplemented
RESULTS /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w22-table-five/run-9k335nqt/audit-rowlplhd/results.json
Manifest verification: target, installer, archive, decoder, 5/5 tables and incomplete delta records match
Patch raw stored payloads: 5/5 byte-identical; no compression or encryption
Existing complete table source hashes: 5/5 match
Live source comparison skipped by explicit --assets-only
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The raw-stored line concerns the earlier malformed patch candidate, not the
installer compression. The fresh audit rehashes installer and target, and
asserts manifest equality including every selected incomplete delta record.
The existing installer patch is read and compared, never replaced.

PROPOSALS: own outbox requests optional manifest enforcement by data/save
owner and scoped current-core validation before integration. A separate
intake-owner proposal identifies the missing post-wrapper delta operation,
ItemTypes source-resolution gap, case-insensitive chain ordering and tests.
NEXT: data/save owner should validate this exact bundle on the current core
and enforce its hashes at schema selection. No 1.14d rewrite is necessary
for the actual local 1.14b target.

## READY TO COMMIT

Exact completed paths:
- docs/reversing/D2S_114B_TABLE_MANIFEST.md
- metadata/assets/d2s_114b_tables.json
- docs/fleet/status/w22-table-five.md
- outbox/w22-table-five.md

Re-run the three VERIFY commands above. Do not stage ignored inputs, reader
snapshots or evidence. This is a documentation/metadata handoff only.
No real-save, world-frame, branch-recovery, Apple-launch or multiplayer proof;
reported native menu/creation/save frontier and initial-save limit unchanged.
