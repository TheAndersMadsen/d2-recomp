# outbox — glm2-dcc-roundtrip (wave 44)

FILES:
- tools/dcc_encode.py (NEW: clean-room strict DCC decoder mirroring
  runtime/src/dcc.c error semantics + two-tier byte-parity re-encoder;
  `roundtrip`/`probe`/`info` CLI; stdlib only)
- tests/glm_wave2/dcc_roundtrip_test.py (NEW: 18 tests — authored-fixture
  rules/rejections/property loop, real-corpus byte-parity tier, C
  cross-check tier vs runtime/src/dcc.c under cc and clang)
- docs/fleet/DCC_ROUNDTRIP.md (NEW: corpus provenance, pinned rules
  E1-E7 with corpus counts, results, truth labels, verify)
- docs/fleet/status/glm2-dcc-roundtrip.md (NEW)
- docs/fleet/outbox/glm2-dcc-roundtrip.md (this file)
- build/glm2-dcc-roundtrip/ (UNTRACKED: sandbox corpus — 189 real DCCs
  reflink-copied from the build/glm2-asset-sweep + census extracts,
  READ-ONLY; stage.py + manifest.json; per-run JSONL reports and
  crosscheck binaries under run-*/)

VERIFY:
- python3 tests/glm_wave2/dcc_roundtrip_test.py
  -> Ran 18 tests ... OK
  -> dcc roundtrip corpus: files=189 exact=189 (100.000% corpus,
     100.000% of decoded) semantic_gap=0 rejected=0
     structure_verified=189/189
  -> dc6-style C cross-check: 30 corpus files + 8 malformed fixtures
     x 2 compiler(s) ['/usr/bin/cc', 'clang'] — fields, errstr and
     per-frame pixel FNV all agree
- python3 tools/dcc_encode.py roundtrip --tree \
    build/glm2-dcc-roundtrip/sandbox
  -> --- files=189 exact=189 semantic_gap=0 reserialize_diff=0
     decode_rejected=0 parse_rejected=0 exact_pct=100.000
     decoded_exact_pct=100.000 structure_verified=189/189
- python3 tools/dcc_encode.py probe --tree \
    build/glm2-dcc-roundtrip/sandbox
  -> pass-1 chains 1754/1754 dirs; pass-2 codes 1754/1754; raw codes
     1754/1754; minimal mask 776160/776160 cells; encoding rule
     516880/516880 cells
- make poc test runtime -> rc=0 (0 FAIL lines)
- python3 tools/repo_guard.py tree -> clean (0 violations)
- determinism: full roundtrip rerun identical (exact same summary line);
  in-suite rerun-stability test re-roundtrips 12 files and diffs records

STATUS: done.
- Mission bars: >=40 real DCCs (189 across 5 asset classes, 4 archives,
  dirs 1/4/8/16/32); exact% reported corpus-wide (100.000%) and of
  strictly-decodable (100.000%); C-vs-Python field agreement on a
  30-file sample (>20 bar) before claiming VERIFIED; rerun stable x2
  (suite twice + two CLI runs with byte-identical JSONL reports).
- DCC-is-harder scope note: full parity was reached — no subset carve-out
  needed. The only replayed (non-derived) bits are the equal-cell policy
  bits (801,846 cells; and verbatim stream padding); the compression core
  (displacement chains, per-pixel cell codes, masks, raw/code selection)
  is re-derived and corpus-proven exact.
- Honesty: byte-truth for EXACT verdicts; pixel-truth vs runtime dcc.c is
  structural (FNV), not visual; 300 KB/file sample cap documented; no
  palette/RGB claims; no game bytes in tracked files (repo_guard clean).

PROPOSALS (files I do not own):
- runtime/include/d2r/dcc.h: doc comment says "seven 4-bit indices" after
  the 2-bit flags — correct, but the field list in the file header comment
  could name them in order (var0, width, height, xoffset, yoffset,
  optional, coded) to save the next implementer the off-by-one I hit; no
  code change implied — d2r_dcc_parse/decode_direction behavior is
  exactly right.
- docs/research/formats.md §2: worth one line noting the pass-1 stop
  marker (popcount(mask) > values => one 0 code) and that raw mode writes
  one byte per coded value INCLUDING the stop — both are load-bearing for
  byte-parity re-encoding and are absent from the current text.

NEXT:
- Lift the 300 KB/file cap and sweep the remaining ~21k census-OK DCCs
  with the same machinery (the dirs16-full lane's resumable pattern
  applies; probe+roundtrip are already corpus-scale at ~24 s / ~59 s per
  189 files), then hand dcc_encode.py to a future DCC writer/atlas-repack
  lane — the encoder is proven byte-exact on stock files.
