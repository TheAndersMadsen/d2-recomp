# MPQ `(attributes)` extended table + CRC verification

Lane: wave 44 `glm2-mpq-attributes` (successor to the terminal mpq
extraction lane). Implementation: `tools/mpq.py` (stdlib only); tests:
`tests/glm_wave2/mpq_attributes_test.py` (21 cases incl. opt-in real
run); outputs under `build/glm2-mpq-attributes/`.

## Spec as implemented (empirically pinned, not guessed)

The `(attributes)` file is a normal block-table member whose PAYLOAD is
the extended table. The brief's guessed block-flag bits (0x04000000
"FILE_CRC32", 0x40000000) are wrong — those are unrelated block flags
(0x04000000 = SECTOR_CRC). The real table, version-100 layout (every
Blizzard archive here that ships one): `u32 version=100`, `u32 flags`
(0x1 CRC32 | 0x2 FILETIME | 0x4 patch-FILETIME | 0x10 locale |
0x20 platform), then ONE fixed-width array per set flag in that order —
exactly nblocks entries, indexed by BLOCK-TABLE slot. No size fields,
no MD5s. Verified: LoD patcher fsize 2732 = 8+227·(4+8); classic 13988
= 8+1165·12; 1.14b tome 2488 = 8+124·12 — exact fits, and the CRC
anchor of every readable member sits at `8 + 4·block_index`. Flag 0x2
carries u64 Windows FILETIMEs (2016-dated in all three); StormLib names
0x2 "ATTR_TICKET/MD5" in the older version 0/1/2 size-field layout,
which `parse_attributes` also supports defensively (not observed in D2).
A zero CRC entry means "not set": placeholder slots of non-EXIST blocks,
and `(attributes)` itself (cannot contain its own CRC).
Separate mechanism: block flag SECTOR_CRC (0x04000000) delimits a
trailing per-sector Adler-32 payload over the STORED sector bytes
(pre-encryption) — `read_stored_sectors()` exposes it, `verify` checks
it (the reader previously ignored the payload).

## CLI

    python3 tools/mpq.py verify <archive> [--file NAME]

Per-file `OK / BAD stored=… actual=… / ABSENT / UNREADABLE` + summary;
exit 1 iff any BAD (sector-BAD counts too; ABSENT/UNREADABLE do not).

## Real-verify results (2026-10-08, shipped archives, read-only)

| archive | (attributes) | files | OK | BAD | ABSENT | exit |
|---|---|---|---|---|---|---|
| LODPatch_114d.exe (MPQ @0x29000) | v100 flags=0x3 crcs[227] filetimes[227] | 226 | 224 | 1 | 1 | 1 |
| D2Patch_114d.exe (MPQ @0x29000) | v100 flags=0x3 crcs[1165] filetimes[1165] | 1164 | 1162 | 1 | 1 | 1 |
| Installer Tome.mpq (1.14b) | v100 flags=0x5 crcs[124] patch_times[124] | 124 | 123 | 0 | 1 | 0 |

The single BAD per patcher is `(signature)`: Blizzard stored the SAME
placeholder CRC 0x0FC2BB52 in both, while the 72-byte unsigned stub
(8 zero bytes + blob) differs per archive — stale metadata, not data
damage. Every data/program member verifies: **1509/1509 CRC-OK** (e.g.
monstats.txt 0x7B3F5B06, wingN1.ds1 0x0934DC9E, both listfiles). 0
UNREADABLE.

## Asset-identity value for sweep/probe lanes

Sweep/probe identity joins were probe-hash + sha256 only; the 1.14d
patcher MPQs now also carry shipped per-file CRC32s that `verify`
confirms content-accurate (1509/1509) — CRC joins are evidence-grade.
`MpqArchive.attributes()` exposes `.crc_of(block_index)` / `.filetimes`
for tools. The 1.14b `patch_d2.mpq` still has NO `(attributes)`
(REVERT_PROBE conclusion unchanged), but the tome's installed program
tree is now CRC-covered.

## Reproduce

    python3 tests/glm_wave2/mpq_attributes_test.py   # real case SKIPs w/o pack
    python3 tools/mpq.py verify "$PACK/Diablo.II.Lord.Of.Destruction.v1.14d.Patch/LODPatch_114d.exe"
    python3 tools/mpq.py verify "$PACK/Diablo.II.v1.14b/Installer Tome.mpq"
    python3 tools/test_mpq.py && python3 tools/repo_guard.py tree

Raw outputs: `build/glm2-mpq-attributes/verify-{lod,classic,tome}-*.txt`.
