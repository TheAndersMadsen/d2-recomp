# outbox — glm2-crc-identity (wave 44)

FILES:
- tools/asset_sweep_full.py (crc32/ship_crc32/crc_ok per record,
  one-pass hashing, resume backfill, census JSON `identity` + MD
  columns/section)
- tools/revert_probe.py (attrs_crc on probe hits, shipped-CRC-by-name
  join, sha256-inherited CRC for dups, per-row `identity` dict,
  headline/md crc-tier counts)
- tests/glm_wave2/crc_identity_test.py (new, 15 synthetic tests)
- docs/fleet/CRC_IDENTITY.md (new, 69 lines)
- docs/fleet/status/glm2-crc-identity.md (new)
- docs/fleet/outbox/glm2-crc-identity.md (this file)

VERIFY (real outputs):
1. Suite: python3 tests/glm_wave2/crc_identity_test.py
   -> "Ran 15 tests ... OK"; plus
   python3 -m unittest tests.glm_wave2.crc_identity_test
   tests.glm_wave2.revert_probe_test tests.glm_wave2.mpq_attributes_test
   -> "Ran 54 tests ... OK" (pre-existing probe/mpq suites stay green).
2. Sweep integration (state copy under build/glm2-crc-identity/):
   python3 tools/asset_sweep_full.py --state build/glm2-crc-identity/state.json \
     --out-dir build/glm2-crc-identity/run-001
   -> HEADLINE: "swept 25999 files: 25847 OK / 29 FAIL / 0 skipped
   (budget); 1230 duplicate instance(s) deduped by sha256; 123 block(s)
   not an asset format (sniffed); crc32 identity on 27229/27229 records
   (27020 three-tier rows; 7950/7950 attrs-verified)" — 155.1 s; d2exp
   row: ship=7950 ok=7950 bad=0; verdicts identical to run-001 (backfill
   touched identity only). Resume rerun: 5.0 s, identical headline.
3. Probe integration:
   python3 tools/revert_probe.py --state build/glm2-crc-identity/state.json \
     --out-dir build/glm2-crc-identity/revert-probe-run-001
   -> HEADLINE: "named 123/123 nofmt blocks; asset-format conflicts 0;
   unresolved 0; probe validation 42 agree / 1 renamed / 0 disagree
   (sha256-identical blocks); crc32 tier 1 match / 112 mismatch vs
   shipped (attributes) [absent]"; 209/209 rows carry t3_crc32 (207
   computed + 2 sha256-inherited); block 147 t3_check =
   match:sweep:d2exp:...CinematicsSelectionEXP.dc6 (the documented
   rename, now CRC-corroborated). The 112 mismatches are patch
   variants of same-named d2exp base files — recorded evidence.
4. make poc test runtime -> exit 0, 31x "PASS runtime/".
5. python3 tools/repo_guard.py tree -> "clean — no Blizzard
   binaries/assets tracked (0 violations)".

STATUS: done. Every swept file carries a three-tier identity row;
d2exp's shipped (attributes) CRC32 cross-check is 7950/7950 OK (new
fleet evidence: d2exp is a fourth attributes-bearing archive); probe
rows carry t3_crc32/t3_source/t3_check; CRC32 documented honestly as a
transport-integrity check (sha256 stays the primary evidence hash).

PROPOSALS:
- docs/fleet/MPQ_ATTRIBUTES.md is read-only to me: it lists THREE
  archives shipping `(attributes)`; the staged LoD base tome inner
  archive d2exp.mpq is a fourth (v100 flags=0x3 crcs[9888] filetimes
  [9888]) — owner may want to note it (I documented it in
  CRC_IDENTITY.md).
- Future sweep/probe consumers can join by (size, crc32) or trust
  `t3_check` directly; a revert.lst with real CRC32 columns would now
  join via the existing manifest path (manifest-crc32) unchanged.

NEXT: optional — extend tools/mpq_inventory.py's census rows with the
same tier-3 field via attributes() (it is read-only over the same
archives), completing fleet-wide three-tier coverage.

Relaunch re-verification (2026-10-08 15:2x, same lane relaunched):
all five VERIFY items re-executed green on the committed tree.
1. Suite: "Ran 15 tests ... OK"; combined with revert_probe_test +
   mpq_attributes_test: "Ran 55 tests ... OK".
2. Sweep: fresh full backfill from a PRISTINE state copy
   (state-003.json <- build/glm2-asset-sweep/state.json, which had
   0/27,229 crc32) -> run-003-reverify: 155.1 s, headline identical —
   "crc32 identity on 27229/27229 records (27020 three-tier rows;
   7950/7950 attrs-verified)"; d2exp ship 7950 ok 7950 bad 0.
3. Probe: revert-probe-run-002 vs state-003 -> "named 123/123 nofmt
   blocks ... crc32 tier 1 match / 112 mismatch"; 209/209 rows carry
   t3_crc32 (2 sha256-inherited); block 147 t3_check =
   match:sweep:d2exp:...CinematicsSelectionEXP.dc6.
4. make poc test runtime -> exit 0 (32x "PASS runtime/").
5. python3 tools/repo_guard.py tree -> "clean — no Blizzard
   binaries/assets tracked (0 violations)".
Also fixed docs/fleet/CRC_IDENTITY.md formatting (Reproduce section
had lost its block structure; headings now blank-line separated;
69 lines, within the 70-line cap).
