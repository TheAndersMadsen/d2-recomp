# status — glm2-asset-census (wave 44)

Lane: validate the shipped decoder stack against REAL extracted game data
(2026-10-08).

## State: DONE (patch payload)

- Harness `tests/glm_wave2/asset_census_harness.c`: self-test PASS under
  gcc AND clang (`-Wall -Wextra -Werror`); census mode links only the
  shipped decoder sources (dc6/dcc/dt1/ds1/d2pal + address_space).
- Driver `tools/asset_census.py` (stdlib only): compile gate, self-test
  gate, sha256 (hashes only), nice+timeout per file, budget, SKIP-when-absent
  (verified exit 0 on the candidate-free default root), census.json/md out.
- Real census (run-001, 971 files from patch_d2.mpq + d2data pal.dat):
  951 OK / 20 FAIL / 0 timeout — dc6 151/171, dcc 679/679, dt1 5/5,
  ds1 99/99, dat 17/17. All 20 failures analyzed: damaged/repacked DC6
  bytes (missing EOL markers, one corrupted frame-length field), decoders
  rejected cleanly with exact error strings. Details:
  docs/fleet/ASSET_CENSUS.md.

## Evidence pointers

- build/glm2-asset-census/run-001/census.{json,md} (full per-file records
  with sha256, dimensions, details)
- build/glm2-asset-census/gate-001{,-clang} (self-test binaries)
- build/glm2-asset-census/extract-001/ (extracted sample; gitignored)

## Not done / next

- Full-MPQ census (d2data/d2exp/d2char sprite+map assets) — pipeline is
  ready; budget is the only constraint.
- DC6 tolerant-EOL variant: PROPOSED, not implemented (read-only lane).
