# outbox — glm2-mpq-attributes (wave 44)

FILES:
- tools/mpq.py ((attributes) parse/build + MpqArchive.attributes() +
  read_stored_sectors + verify_archive + `verify` CLI; read_block's
  sector-table parse factored into _sector_offsets, behavior identical)
- tests/glm_wave2/mpq_attributes_test.py (new, 21 cases)
- docs/fleet/MPQ_ATTRIBUTES.md (new, 70 lines)
- docs/fleet/status/glm2-mpq-attributes.md (new)
- docs/fleet/outbox/glm2-mpq-attributes.md (this file)

VERIFY (from repo root; real outputs in the session report):
1. python3 tests/glm_wave2/mpq_attributes_test.py
   -> "Ran 21 tests ... OK" (real-run case EXECUTES against the LoD
   patcher and pins 226 files / crc OK=224 BAD=1 ABSENT=1 / the
   (signature) stored=0x0FC2BB52 BAD / monstats.txt OK).
2. python3 tools/mpq.py verify <LODPatch_114d.exe>
   -> "--- verify: 226 file(s) | crc OK=224 BAD=1 ABSENT=1
   UNREADABLE=0 | sector-crc files=0 ..."; exit 1 (the real
   (signature) BAD — asserted by the suite's real-run case).
3. python3 tools/mpq.py verify <D2Patch_114d.exe> -> 1164 files,
   OK=1162 BAD=1 ABSENT=1, exit 1.
4. python3 tools/mpq.py verify "Installer Tome.mpq" -> 124 files,
   OK=123 BAD=0 ABSENT=1, exit 0 (v100 flags=0x5, patch_times[124]).
5. python3 tools/test_mpq.py -> "all tests passed" (refactor is
   behavior-identical); python3 tools/test_intake.py -> OK;
   tests/glm_wave2/revert_probe_test.py -> OK.
6. make poc test runtime -> exit 0 (tail pasted).
7. python3 tools/repo_guard.py tree -> clean (0 violations).

PROPOSALS: none outside my files. (mpq_inventory lane, if it lands
later, can call MpqArchive.attributes()/.crc_of() for a
attributes-coverage column.)

NEXT: fold `attributes.crc_of()` into tools/asset_sweep_full.py /
revert_probe state as a third identity tier (probe+content+crc32) —
the patcher MPQ members (incl. the 1.14b tome's install tree) then
carry shipped, verified CRC keys for asset-pipeline provenance.
