# status — glm2-revert-lst (wave 44)

Lane: name the 123 unclassified (`nofmt`) blocks of the 1.14b tome's
`patch_d2.mpq` via revert.lst-style identity evidence (2026-10-08).

## State: DONE

- Evidence: Blizzard's `revert.lst` (974,820 / 813,178 B) and
  `patch.lst` EXIST — as ENCRYPTED|COMPRESS members inside both 1.14d
  patcher EXEs (invisible to ASCII grep; auto-extracted by the tool
  into build/glm2-revert-probe/lst/). Format documented from the bytes:
  CRLF semicolon lists, NAMES ONLY (`path;path` / `path;basename;0x0`,
  field 3 an always-0x0 flag) — no sizes, no CRC32/MD5, so identity is
  resolved by hash-table probing with Blizzard's own names.
- Result: **123/123 nofmt blocks named, all NAMED-NONASSET, all HIGH
  confidence; 0 asset-format conflicts; 0 unresolved; 0 aliased blocks.**
  `lod_patch.lst` alone (217 names) probes 209/209 blocks — it is the
  file list of this archive's payload. Contents: 62 excel .txt + 42 .bin
  compiled tables, 9 patchstring.tbl, 4 .wav, 4 Mac .rsrc, 1 .COF, 1
  `data\IAmExpansion` marker (4.75 MB). The sweep's "123 non-asset"
  verdict is now name-corroborated by Blizzard's own lists.
- Method validated: 42 sha256-identical blocks probe to exactly their
  content-implied names (42 agree / 0 disagree); block 147 is a verified
  cross-generation rename (cinematicselectexp.dc6 ->
  CinematicsSelectionEXP.dc6). Primary names stable across runs with and
  without the embedded lists (run-001 vs run-002: 0 differences).
- Checksum manifests: `--manifest` join (size -> CRC32, size-only = LOW
  confidence) implemented + tested; per-block CRC32s reported, so a
  checksum-bearing manifest joins offline. Tests: 19 synthetic-fixture
  unittests; real-run test skips when sweep inputs are absent.

## Evidence pointers

- build/glm2-revert-probe/run-002/revert_probe.{json,md} (per-block:
  name, size, sha256, CRC32, evidence + Blizzard-list provenance)
- build/glm2-revert-probe/run-002/lst_only_coverage.txt (lod_patch.lst
  alone: 209/209 blocks, 123/123 nofmt)
- build/glm2-revert-probe/lst/ (extracted revert.lst/patch.lst copies)
- docs/fleet/REVERT_PROBE.md (sources, join method, honesty notes)
