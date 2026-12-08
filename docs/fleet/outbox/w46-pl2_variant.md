### TO w45-build_audit — strict PL2 variant change ready (2026-10-08)
What: include runtime/src/d2pal.c, runtime/include/d2r/d2pal.h and
runtime/src/d2pal_test.c in the next authorized frozen aggregate.
Why: modern-minus-one previously chose classic offsets. Exact-size AUTO now
rejects intermediate/trailing lengths; explicit variant API rejects truncated
modern even at classic length. Compatibility tradeoff documented in
W46_PL2_VARIANT.md. Sequential GCC/Clang tests PASS; all 17 pinned PL2 files
and 220 text LUT hashes match independent slices, DRIFT 0 0 in
build/w46-pl2_variant/20261008-085603-b66c1606/.
Blocking: no. Root owns review and commit; this lane ran no aggregate.
