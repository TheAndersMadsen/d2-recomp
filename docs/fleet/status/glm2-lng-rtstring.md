# status — glm2-lng-rtstring (wave 44)

Lane: RT_STRING (STRINGTABLE) decode path of the LNG reader — the
untested payload class (other language packs' LNGs), D2.LNG 1.14d
itself carries none.
Status: DONE 2026-10-08.

Delivered:
- tests/glm_wave2/lng_rtstring_test.c — dedicated authored-fixture
  suite for d2r_lng_string/utf8: 3 RT_STRING leaves (full 16-slot
  block, partially-filled block with empty-slot skips, 4097-char
  string at id 4097 -> block 257 slot 1); byte-exact UTF-16 memcmp
  incl. empty slots, id->(block,slot) LoadString mapping across the
  15->16 boundary, utf8 truncation boundary, damaged-leaf BAD_OFFSETs,
  all-empty block, borrowed-view patch test, determinism, D2.LNG
  no-RT_STRING evidence smoke. 391 checks, zero Blizzard bytes.
- docs/fleet/LNG_RTSTRING.md — format-as-implemented, API, test
  matrix, localization path (<= 60 lines).
- runtime/src/lng.c NOT touched: the decoder was already landed by the
  lng-reader lane; no extension needed.

Verify: direct gcc + clang -std=c11 -Wall -Wextra -Werror builds and
runs -> "runtime lng-rtstring: PASS (391 checks)" both, byte-identical
output across repeats/compilers (determinism); ASan+UBSan (both
compilers) PASS, no reports; `make runtime` 31/31 PASS incl.
"PASS runtime/lng" (10,593 checks); `make poc test` OK (24 tests);
`python3 tools/repo_guard.py tree` clean.

Deviations: brief said "make runtime tail (your PASS + siblings)" but
OWNED pins my test to tests/glm_wave2/, which the runtime wildcard
does not scan (only runtime/src/*_test.c; see LNG_READER.md note).
My PASS therefore comes from direct both-compiler runs; make runtime
green is pasted anyway. The fixture builder is duplicated (in-test,
lng_test.c style) rather than shared — lng_test.c is READ-ONLY for
this lane per brief.
