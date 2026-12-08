# status — glm2-crc-identity (wave 44)

Lane: fold the mpq-attributes CRC32 API into the asset sweep + revert
probe as the THIRD identity tier (1 size, 2 name/probe, 3 CRC32) —
2026-10-08.

## State: DONE

- Acceptance met: **all 27,229 sweep records carry a three-tier
  identity row** (crc32 on 27,229/27,229; 27,020 rows have name+size+
  crc32 — the 209 unnamed 1.14b blocks carry size+CRC32 and are named
  by the probe).
- New fleet evidence: **d2exp ships `(attributes)` v100 flags=0x3
  crcs[9888]** (a fourth archive with the table beyond
  MPQ_ATTRIBUTES.md's three) and all **7,950/7,950 d2exp candidates
  verify against Blizzard's shipped CRC32, 0 BAD** — first
  content-integrity verification of the LoD base tome.
- Probe upgraded: 209/209 rows carry t3_crc32 (207 computed from the
  extracted block, 2 sha256-inherited for never-extracted dups); the
  documented cross-generation rename block 147
  (`CinematicSelectEXP.dc6` probe == 1.14d
  `CinematicsSelectionEXP.dc6` bytes) is now CRC-corroborated against
  d2exp's shipped table (`t3_check: match:sweep:d2exp:...`). 112 nofmt
  rows record `crc32!=mpq:d2exp:...` — patch variants of base files
  with the same name (expected, evidence not error).
- Implementation: sweep computes CRC32 in the SAME read pass as sha256
  (tree files: one-pass `sha256_crc32_file`); state fields additive,
  version stays 1, resume backfills missing crc/ship fields without
  re-deciding verdicts (verified: rerun 5.0 s, identical verdicts).
  Probe: `attrs_crc` on every hash-probe hit, shipped-CRC-by-name join
  (`crc32==`/`crc32!=` evidence), sha256-inheritance, and a
  machine-readable `identity` dict per row.
- Tests: 15 new stdlib-unittest cases on synthetic fixtures (CRC32
  check value, one-pass hashing, extract ship/match incl. the 0="not
  set" rule, resume backfill, report identity block, probe attrs
  attach, three-tier join, mismatch-as-evidence, missing-CRC
  handling); the pre-existing 19 revert_probe tests stay green.

## Evidence pointers

- build/glm2-crc-identity/run-001/sweep.{json,md} (identity block;
  per-archive crc32/ship/ok/bad columns) + state.json (per-record
  crc32/ship_crc32/crc_ok)
- build/glm2-crc-identity/revert-probe-run-001/revert_probe.json
  (per-row `identity`: t1_size / t2_name+t2_source /
  t3_crc32+t3_source+t3_check)
- docs/fleet/CRC_IDENTITY.md (model, implementation, honesty notes)
- Re-verified post-relaunch (fresh FULL backfill from the pristine
  pre-CRC sweep state, 0/27,229 crc32 at start):
  build/glm2-crc-identity/run-003-reverify/ + revert-probe-run-002/
  — identical numbers (155.1 s; 27,229/27,229 crc32; 7,950/7,950
  attrs OK; probe 209/209 t3_crc32, 1 match / 112 mismatch).
