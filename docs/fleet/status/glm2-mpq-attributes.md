# status — glm2-mpq-attributes (wave 44)

Lane: `(attributes)` extended-table parsing + CRC32 verification in
`tools/mpq.py`, validated against the real 1.14d patcher MPQs
(2026-10-08). Successor to the terminal mpq extraction lane.

## State: DONE

- Format pinned empirically, not from the brief's guess: the shipped
  tables are version-100 (8-byte header, then one fixed-width array per
  set flag, block-indexed; no size fields, no MD5s). Brief's
  0x04000000/0x40000000 "attributes flags" are unrelated block flags.
  Exact size fits: LoD 2732 B / classic 13988 B / 1.14b tome 2488 B.
- `tools/mpq.py` (surgical): `parse_attributes`/`build_attributes`/
  `MpqAttributes`, `MpqArchive.attributes()` (+ error accessor),
  `read_stored_sectors()` over a behavior-identical `_sector_offsets`
  refactor of `read_block`, `verify_archive()` + `verify` CLI
  (`--file NAME`, per-file OK/BAD/ABSENT/UNREADABLE + sector Adler-32).
- Real verify: 1.14d LoD 224/226 OK, classic 1162/1164 OK, 1.14b tome
  123/124 OK — 1509/1509 data/program files CRC-OK, 0 UNREADABLE. The
  one BAD per patcher is the stale `(signature)` placeholder (same
  stored CRC 0x0FC2BB52 in both, content differs); ABSENT = the
  `(attributes)` zero self-entry. CRC joins are now evidence-grade for
  sweep/probe lanes.
- Tests: 21 unittest cases (authored v100/classic fixtures, corrupt-CRC
  BAD path, CLI exit codes, sector-CRC OK/BAD/EMPTY incl. encrypted,
  opt-in real run — executes, not skipped, on this machine).
- Budgets: full LoD verify <1 s; tome (all 124 members read) ~1 min;
  no boot, no git writes, no Blizzard bytes in tracked files.

## Evidence pointers

- docs/fleet/MPQ_ATTRIBUTES.md (spec-as-implemented, results, repro)
- build/glm2-mpq-attributes/verify-{lod,classic}-114d.txt,
  verify-tome-114b.txt, make-verify.log
- tests/glm_wave2/mpq_attributes_test.py
