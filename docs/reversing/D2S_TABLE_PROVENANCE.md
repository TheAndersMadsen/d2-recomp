# Save-table provenance: bounded wave 21 investigation

The local `priv/game/1.14d/patch_d2.mpq` contains malformed stored Armor
and Weapons TXT data. This is not a demonstrated save-parser defect or a
current extraction error. The archive is a locally rebuilt candidate;
its directory name does not establish retail 1.14d provenance. No complete
version-matched five-table schema is approved by this investigation.

## Verified bytes

Private reproducible evidence: `build/w21-table-provenance/run-j6zs8zth/`.
Only two distinct members were extracted, Armor.txt and Weapons.txt under
`data\global\excel\`, from three already-local archives. No installer tome
or patch executable was newly extracted, and no archive was changed.

The suspect archive is 24,695,068 bytes, SHA256
`918ab73631e95ca6e652df939e808380856c79265068d7c9e7c9fa82ecc0c10f`.
Both members have flags `0x81000000` (EXISTS | SINGLE_UNIT), with stored
size equal to file size. Neither has compression, encryption or PATCH_FILE
flags. A frozen current `tools/mpq.py` located and read each member;
separate file seek/read operations at the wave20 offsets reproduced the
same bytes and hashes without invoking any MPQ codec or patch handling.
This independent raw-offset check does not constitute an independent
compressed-data decoder or an independent derivation of directory offsets.

- Armor: absolute offset 1,065,748, size 76,370; SHA256
  `5477308b3df9f6d08499e1a7f266c6152666b6a29ded96cddd8a5ecc158e96f0`.
  Physical line 74 has 158 cells against a 164-cell header.
- Weapons: absolute offset 2,016,078, size 118,029; SHA256
  `49fd3b01cd86f54ff5a011382574fa79046670ac094707bece6e9f327d88abad`.
  Physical lines 149 and 205 have 14 and 9 cells against a 166-cell header.

Wave20's complete audit also found shifted required cells, rejected the
item tables with ERR_SCHEMA (11), and independently compared all five raw
members. Its separate ItemStatCost span359 success is not an integrity
certificate. Re-running its assets-only audit still passes. See
[D2S_ITEMDB.md](D2S_ITEMDB.md) for the earlier frozen-core tests; those
659-item tests were not rerun or extended to the later save-policy core.

## Local provenance and comparisons

`priv/game/1.14d/MANIFEST.txt` identifies the directory as a candidate whose
complete patched-data provenance is unverified and records the exact suspect
hash above. [ASSET_VIEW.md](ASSET_VIEW.md) records that this archive predates
the Python partial-word/CRC correction and had another corrupt member.
That historical account supports a stale intake explanation; this lane did
not replay the old decoder and does not establish the exact corruption
mechanism for every changed byte. Current raw extraction faithfully exposes
already malformed data. No evidence requires interpreting these two stored
TXT members as BNUpdate deltas.

The pre-existing rebuilt archive at
`build/claude-wave4/asset_view/intake/patch_d2.mpq` is 24,682,927 bytes,
SHA256 `410e37ac015e6c8ad2d215976c00ca9992592960267a82d00bcb785351ab6971`.
Its Armor/Weapons use the same raw offsets and lengths as the suspect
archive, but differ in 64/214 bytes. The same two good payloads occur in
`build/drlg-harness/installer-patch_d2.mpq` (3,915,305 bytes, SHA256
`81470b762c497a8fcaf9a09990c0e869a4175395ef1fae13bd85cfec7b688ddc`).
Existing boot metadata and the drlg-harness outbox tie that archive to
`Common\patch_d2.mpq` in the local LoD 1.14b installer. This lane verified
its hash, not a fresh end-to-end extraction from that installer.

Both archives' extracted members exactly match the pre-existing libd2
files used by wave20:

- Armor: SHA256
  `d8a4827d52807652f8de33d1b9b335ab8bdd40d1b60b5cbabce24ff9987b30fa`;
  physical line 74 has 164 cells.
- Weapons: SHA256
  `05a938e3fc0b8974bc722bfa8974f44e45e99d19c6877613ff731104b12b3536`;
  physical lines 149 and 205 each have 166 cells.

The libd2 checkout is shallow at
`54340748a14327ea5e0b6326add2d0ad179fa3d1`. Its local README describes its
engine and data package as 1.14d. That is an upstream version assertion,
not an archive-to-table provenance chain. Equality of these two tables
with installer-derived 1.14b content cannot distinguish versions that share
them, and does not authenticate Misc, ItemTypes or ItemStatCost. The full
659-item set remains version-unverified.

The rebuilt candidate's INTAKE_REPORT.json is particularly consequential:
status `incomplete`, delta decoder `unimplemented`, 210 unverified targets,
and patch archive status `candidate_unverified`. Its case-variant target
records include:

- Armor: classic L1117 full payload with the good hash, but LoD L2 delta
  unimplemented; final lowercase target is `base_retained_unverified`.
- Weapons: classic L1133 full payload with the good hash, but LoD L127
  delta unimplemented; final lowercase target is `base_retained_unverified`.

These retained targets use the good hashes, but matching result sizes and
retained bytes do not prove the intended LoD delta results. Case-variant
records also require explicit case-insensitive final-target reconciliation;
this lane did not certify the writer's collision/override behavior. Thus
there are two separate findings: malformed bytes in the stale candidate,
and unresolved patch application/provenance in the later candidate. Merely
choosing the later candidate would not solve the second problem.

## Proposed schema selection gate (not implemented)

The app/data owner should require one approved, immutable bundle manifest
before enabling version-matched save import:

1. Bind the target executable hash/version and intended data revision to
   Armor, Weapons, Misc, ItemTypes and ItemStatCost. Record each exact
   archive/member identity, archive hash, member hash, size, extraction tool
   hash and effective archive precedence. Identical tables may legitimately
   span versions; evidence must establish the intended bundle, not infer a
   version from a row count, save version 96, folder name or README.
2. Resolve every selected table's final case-insensitive patch target.
   Require verified full output or a validated delta output tied to its
   source hash/size/CRC and intended result. Reject missing or uncertain
   selected targets, including `base_retained_unverified`. Whole-archive
   uncertainty must remain visible even if a future scoped table proof
   resolves all five selected members.
3. Verify the approved hashes at load time and run existing itemdb and ISC
   validation on the entire bundle. Publish the database/schema together
   only on success; retain the existing failure behavior on any error.
   Never silently mix tables, substitute libd2/base files, normalize damaged
   rows, or weaken validation to make a candidate load.
4. Where the application opts into complete item coverage, use the published
   unknown-item rejection policy as well. That policy is an additional
   coverage check; it cannot authenticate table versions or repair widths.

Current decision: reject the suspect patch as a complete schema source;
keep libd2 as an explicitly version-unverified test input; retain both the
rebuilt and installer-derived archives as provenance leads. For the actual
1.14b boot target, the existing installer-derived archive is the strongest
next candidate for an explicitly authorized five-member bundle audit.
This lane's two-member limit leaves that work outstanding.

## Verification and scope

From repository root:

```sh
python3 build/w21-table-provenance/run-j6zs8zth/verify.py
python3 build/w20-table-compat/run-ivkwo404/audit.py --assets-only
python3 tools/repo_guard.py tree
```

Actual output excerpts:

```text
Independent raw seek/read: 2/2 equal; flags 0x81000000; no codec, encryption, or patch-file flag
Archive before/after SHA256: 3/3 unchanged
Rebuilt intake status: incomplete delta decoder: unimplemented
Patch raw stored payloads: 5/5 byte-identical; no compression or encryption
Existing complete table source hashes: 5/5 match
Live source comparison skipped by explicit --assets-only
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

`results.json` records all six member comparisons, source hashes and the
four intake target records; `verify.log` retains the full output. Extracted
bytes and the frozen decoder remain ignored. No C was authored or compiled,
no runtime integration was changed, and no shared aggregate outputs were
written. Aggregate build verification remains with its existing owner.
No real-save acceptance, world frame, Apple launch or multiplayer proof is
claimed. The inherited 335-byte initial-save limitation is unchanged.
The reported boot frontier (menu/hero/save, D2LNG and first missing branch
fixed; 00464e42 → 00464e58 assigned to w20-world-state2) was not exercised.
