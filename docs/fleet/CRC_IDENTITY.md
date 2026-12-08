# Three-tier asset identity — size, name/probe, CRC32

Lane: wave 44 `glm2-crc-identity` (the mpq-attributes NEXT). Folds the
`(attributes)` CRC32 API (`tools/mpq.py` `attributes().crc_of()`,
real-verified 1509/1509) into both identity consumers as the THIRD
tier. Acceptance met: **every swept file carries a three-tier identity
row.** Files: sweep/probe tools + tests (terminal-lane successions).

## Tier model

- **T1 size** (`sz`): byte length — free, universal, weak alone.
- **T2 name/probe** (`n`): listfile name, hash-table probe
  (name1+name2+slot, ~2^-64 FP) or sha256-identity naming; names can
  rename across patch generations.
- **T3 CRC32** (`crc32`): zlib.crc32 of the content — a
  transport-integrity check, NOT cryptographic; sha256 stays the
  primary evidence hash. Blizzard ships it in `(attributes)`: a
  computed-vs-shipped match is Blizzard's own checksum statement.

## Sweep side (`asset_sweep_full.py`)

- Every record gains `crc32` (zlib.crc32, SAME read pass as the
  sha256; tree files via one-pass `sha256_crc32_file`). Where the
  swept archive ships `(attributes)`, records also gain `ship_crc32`
  (entry 0 = Blizzard "not set" -> None) and `crc_ok`.
- State fields additive; version stays 1: a rerun backfills only
  missing crc/ship fields WITHOUT re-deciding verdicts or hash
  ownership (resume rerun: 5.0 s, identical verdicts). Census JSON
  (`identity` block) + MD tables wired.
- d2exp SHIPS `(attributes)` (v100 flags=0x3 crcs[9888]) — a fourth
  archive with the table beyond MPQ_ATTRIBUTES.md's three.

## Probe side (`revert_probe.py`)

- `probe_hash_table` attaches `attrs_crc` (the probed archive's own
  shipped CRC32) to every hit; no table -> `absent`.
- Shipped-CRC-by-name join: matches add `crc32==...` evidence,
  mismatches `crc32!=...` — recorded, never dropped (same name,
  different content: a patch variant). Dups never extracted inherit
  `crc32` from a sha256-identical record (`sha256-inherited` src).
- Every row carries a machine-readable `identity` dict:
  `t1_size / t2_name+t2_source / t3_crc32+t3_source+t3_check`.

## Results (2026-10-08, real data, read-only)

- Sweep (run-001, 155.1 s): **crc32 on 27,229/27,229 records; 27,020
  three-tier rows** (the 209 unnamed 1.14b blocks carry size+CRC32,
  named by the probe); **d2exp 7,950/7,950 attrs-verified, 0 BAD** —
  first content-integrity verification of the LoD base tome.
- Probe (run-001): **209/209 rows carry t3_crc32** (207 computed, 2
  sha256-inherited); 1 match / 112 mismatch vs shipped CRCs. The
  match is block 147 — the documented cross-generation rename
  (`CinematicSelectEXP.dc6` == 1.14d `CinematicsSelectionEXP.dc6`) —
  now CRC-corroborated; mismatches are nofmt patch tables whose
  names also exist in d2exp with different content.

## Reproduce

    python3 tests/glm_wave2/crc_identity_test.py   # 15 tests
    S=build/glm2-crc-identity/state.json  # cp of the sweep state
    python3 tools/asset_sweep_full.py --state $S --out-dir build/glm2-crc-identity/run-<uniq>   # ~155 s backfill
    python3 tools/revert_probe.py  --state $S --out-dir build/glm2-crc-identity/revert-probe-run-<uniq>

## Honesty notes

- CRC32 detects corruption/repack damage, not adversarial change;
  identity CLAIMS rest on tier 2 + sha256. A NAME-joined mismatch is
  not damage; a nonzero sweep `bad` column (d2exp) WOULD be — it is 0.
- No game bytes left this lane: CRC32s, sizes, counts, names only.
