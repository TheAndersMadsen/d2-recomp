# outbox — glm2-revert-lst (wave 44)

FILES:
- tools/revert_probe.py (new)
- tests/glm_wave2/revert_probe_test.py (new)
- docs/fleet/REVERT_PROBE.md (new)
- docs/fleet/status/glm2-revert-lst.md (new)
- docs/fleet/outbox/glm2-revert-lst.md (this file)

VERIFY (from repo root; outputs pasted in the report):
1. Real run: python3 tools/revert_probe.py --out-dir
   build/glm2-revert-probe/run-002
   -> "HEADLINE: named 123/123 nofmt blocks; asset-format conflicts 0;
   unresolved 0; probe validation 42 agree / 1 renamed / 0 disagree
   (sha256-identical blocks)"; corpus 32,003 names incl. the embedded
   Blizzard lists; 209/209 blocks probed, 0 aliases; 0 new extracted
   bytes (sweep-state reuse).
2. Suite: python3 -m unittest tests.glm_wave2.revert_probe_test
   -> "Ran 19 tests ... OK" (synthetic fixtures; real-run test skips
   without sweep inputs).
3. make poc test -> green; make runtime -> 30/31 PASS, sole failure
   runtime/kernel32_rsrc_adapters (segfault) is ANOTHER lane's
   in-progress work (their kernel32_rsrc_adapters_test.c newer than the
   rebuilt binary); not this lane's files.
4. python3 tools/repo_guard.py tree -> clean.

STATUS: done. Key findings: (1) Blizzard's revert.lst/patch.lst DO ship
here — embedded ENCRYPTED in both 1.14d patcher EXEs (974,820/813,178 B
revert.lst; a grep-only search misses them), and they carry NAMES ONLY
(no sizes/CRC32/MD5; patch.lst field 3 is an always-0x0 flag); (2)
lod_patch.lst alone probes 209/209 blocks incl. 123/123 nofmt — the 123
are the patch's excel txt/bin tables, patch strings, wav sfx, Mac rsrc,
COF and the LoD marker: game data, not mis-sniffed assets.

PROPOSALS: none for the census (no block flipped to a decodable format).
For the mpq.py owner (optional): a public helper to read ENCRYPTED|
COMPRESS members by name already works (used here); nothing to change.

NEXT: the named tables (excel .txt/.bin, patchstring.tbl) are a ready
corpus for a future game-data lane (item DB, monster stats, strings).
