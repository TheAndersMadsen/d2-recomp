# outbox — glm2-dcc-pixel-tier (wave 44)

FILES:
- tests/glm_wave2/dcc_spotcheck_test.py (new; entire lane — test-owned
  code embedding the generated C helper + the golden authoring)
- docs/fleet/DCC_SPOTCHECK.md (new; 90 lines)
- docs/fleet/status/glm2-dcc-pixel-tier.md (new)
- docs/fleet/outbox/glm2-dcc-pixel-tier.md (this file)

No files outside the OWNED list were touched: tools/celview.py (the
independent Python DCC oracle) reused READ-ONLY; runtime/src/dcc.c READ-
ONLY (helper links the shipped source); priv/** and game-derived bytes
READ-ONLY (decodes/bins/PPMs/report.json only under gitignored
build/glm2-dcc-pixel/spotcheck-<uniq>/; tracked docs carry hashes,
dimensions and verdicts only).

VERIFY (repo root; real outputs):
1. python3 tests/glm_wave2/dcc_spotcheck_test.py -v
   -> Ran 5 tests in 2.2s — OK
   -> "dcc spot-check: 16 samples PASS, golden exact, artifacts in
      build/glm2-dcc-pixel/spotcheck-20261008-014217-d89bb22c"
   Sample-table tail (family sha256 file dirs×fpd frames, all PASS):
   AI/S1 26c5ce6b AIS1MEDNUBOW.dcc 16x8 128; DZ/LA 6da52f78
   DZLALITTN2HS.dcc 16x10 160; AI/HD 939b11a1 AIHDBHMNUHTH.dcc 1x8 8;
   ... BA/HD c7e82bc4 BAHDBA1NUHTH.dcc 1x8 8; DZ/HD 0cbc5f06
   DZHDBHMNUHTH.dcc 1x6 6. Full table: docs/fleet/DCC_SPOTCHECK.md.
2. Both-decoder agreement totals: 16 files / 46 directions / 398 frames,
   C vs celview.py BYTE-IDENTICAL on every frame (full-blob compare);
   equal-cell bits 4410 + encoding/raw bits 1531 exercised; compression
   flags 1, 2, 3 all occur; endpad max 7 (< 8) on all directions; gcc ==
   clang == reruns. No disagreement -> nothing to classify.
3. Golden (hand-derived indices, authored DCC): test_01 ... ok under gcc
   AND clang; .bin/allbin == Python oracle == hand literals; pcd 84
   bits, endpad 5, palette 29; celview CLI idxhash matches.
4. make poc test runtime -> exit 0; "runtime dcc: PASS / PASS runtime/dcc"
   (dcc_test.c untouched and green).
5. python3 tools/repo_guard.py tree
   -> "repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)"

STATUS: done — DCC assets moved from decode-tier to pixel-tier evidence:
16 sampled census-OK DCCs (>=12 required) verified frame-exact against
the independent Python decoder; structural invariants incl. an
independent trailing-bit accounting on bit-packed data; hand-derived
golden; determinism across reruns/compilers.

PROPOSALS:
- celview.py (owner glm2-celview-spotcheck, read-only to me): its
  equal-cell copy loop is top-first while dcc.c copies bottom-first when
  a cell moves down; overlapping downward moves could diverge. Never
  triggered on this sample; dcc_test.c covers the case in C. Optional
  alignment for future cross-checks.
- FLEET_WAVE44 bench list: glm2-dcc-full-sweep — run the same harness
  over all 679 census-OK DCCs (~2 min estimated) for exhaustive
  pixel-tier coverage.

NEXT: full-sweep option above, or close the lane as landed.
