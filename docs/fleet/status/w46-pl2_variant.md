# w46-pl2_variant

READY TO COMMIT (scoped implementation; root review required):
- runtime/src/d2pal.c
- runtime/include/d2r/d2pal.h
- runtime/src/d2pal_test.c
- docs/fleet/W46_PL2_VARIANT.md
- docs/fleet/status/w46-pl2_variant.md
- docs/fleet/outbox/w46-pl2_variant.md

Exact-size AUTO plus explicit CLASSIC/MODERN API. Trailing bytes rejected;
exact-classic-length ambiguity documented, explicit MODERN prevents fallback.

Verify: `nice -n 10 python3 build/w46-pl2_variant/verify.py`
GCC and Clang PASS; 17 pinned files (1 classic, 16 modern), 220/220 text LUT
hashes match independent slices; modern-minus-one ERR_SIZE; DRIFT 0 0.
Final evidence: build/w46-pl2_variant/20261008-085603-b66c1606/.
`python3 tools/repo_guard.py tree`: clean (0 violations).

No aggregate/boot run or completion claim. Aggregate belongs to w45-build_audit.
