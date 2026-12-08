# outbox — glm2-celview-spotcheck (wave 44)

FILES:
- tests/glm_wave2/celview_spotcheck_test.py (new; entire lane — test-owned
  code embedding the generated C helper)
- docs/fleet/CELVIEW_SPOTCHECK.md (new)
- docs/fleet/status/glm2-celview-spotcheck.md (new)
- docs/fleet/outbox/glm2-celview-spotcheck.md (this file)

COLLISION: tools/celview.py already existed at lane start (pure-Python
DC6/DCC oracle, referenced by runtime/src/dc6_test.c as the cross-check
target). Per brief: NOT edited. Reused read-only as the independent oracle.
No extra tracked files were created (the C helper is generated into the
gitignored per-run dir from a string in the test, so nothing outside the
OWNED list was touched).

VERIFY (repo root; real outputs):
1. Spot-check suite over 14 census-OK DC6s (>=12 required), 300 frames:
   python3 tests/glm_wave2/celview_spotcheck_test.py -v
   -> Ran 4 tests in 1.7s  OK
   -> "celview spot-check: 14 samples PASS, golden exact, artifacts in
      build/glm2-celview/spotcheck-20261008-010852-29e2a623"
   PASS-table tail (family sha256 file dims frames fnv0, all invariants
   PASS): font dd740f21 fontformal10.DC6 15x15x256 a0f0720b; monster
   5ff1b8c9 OYTRLITTNHTH.dc6 56x66x12 c6a98af3; item d42f0eb9..9c9a81d4
   28x28(84)x1; ui LadderChoiceEXP 256x256x4 6902f26a; bnet.DC6
   256x256x12 2e5e3ce5; tabs 36x29x2. Full table: CELVIEW_SPOTCHECK.md.
2. Golden exact-match (hand-computed indices, both compilers):
   test_01_golden_hand_computed_pixels_exact_ppm ... ok
   (expected 116 PPM bytes == gcc == clang; opaque=20 skip=8 lit0=1 eol=5)
3. Both-compiler harness build (inside the suite, -Wall -Wextra -Werror):
   gcc + clang -std=c11 -O2 over harness + runtime/src/{dc6,d2pal,
   address_space}.c -> byte-identical decode records and PPMs per sample.
4. python3 tools/repo_guard.py tree -> clean
5. make runtime tail -> all PASS (untouched shared paths; no new files
   under runtime/src/)

STATUS: done — pixel tier added for 14 sampled census-OK DC6s (300 frames):
canvas semantics, byte-exact transparency accounting (independent RLE
walk), palette roundtrip, FNV determinism (reruns/compilers/celview.py
import+CLI), end-to-end PPM == pure-Python recomposition, plus the
hand-computed golden case.

PROPOSALS: none requiring other owners' files. (Optional, celview.py owner:
a `--ppm OUT` flag would let the C decoder's PPM and the Python renderer
share one output path for one-command diffing.)

NEXT: DCC pixel spot-checks (679 census-OK DCCs are still only decode-tier);
celview.py already carries the independent Python DCC decoder to diff
against.
