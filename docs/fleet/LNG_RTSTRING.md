# LNG_RTSTRING — the RT_STRING (STRINGTABLE) decode path (wave 44, glm2-lng-rtstring)

Status: LANDED (test-side). The decoder `d2r_lng_string` was already in
`runtime/src/lng.c` (lng-reader lane); this lane proves it with a
dedicated authored-fixture suite: `tests/glm_wave2/lng_rtstring_test.c`
— 391 checks, gcc+clang `-Wall -Wextra -Werror` clean, ASan/UBSan
clean, deterministic (repeated runs + cross-compiler output identical).

## Format as implemented (Win32 STRINGTABLE)

An RT_STRING leaf (= one STRINGTABLE block, one resource NAME id)
holds EXACTLY 16 slots back to back, no header: each slot is `u16 cch`
(code UNITS, not bytes) followed by `cch` UTF-16LE code units; an empty
slot is a single `0x0000` count. Strings never span leaves — string IDS
do: the LoadString caller mapping is leaf NAME = `(id >> 4) + 1`,
slot = `id & 15`; consecutive ids 15 -> 16 cross the block boundary.
No terminator is stored; trailing bytes beyond slot 16 are never read.
Error contract: bad index/NULLs/foreign entry -> ARG; count prefix or
body past the leaf's declared extent -> BAD_OFFSET; empty slot ->
NOT_FOUND (a skip, not an error). `d2r_lng_utf8` completes the path
(cap >= 4*cch + 1 always suffices; surrogates paired, lone rejected).

## API exercised

    d2r_lng_open / count / at / find          (walker, lng-reader lane)
    d2r_lng_string(t, st, slot, &u16, &cch)   slot in [0,16), borrowed view
    d2r_lng_utf8(u16, cch, out, cap)          UTF-16LE -> UTF-8, no alloc

## Test matrix (all in-test authored PE32, no Blizzard bytes)

Fixture: resource-only PE, one .rsrc, three RT_STRING leaves —
name 1 (ids 0..15, FULL block, all slots non-empty: ASCII fill,
14 x U+00E9, surrogate pair U+1F638 + 'z'*14), name 2 (ids 16..31,
PARTIAL: slots 0..5 filled, 6..15 single-0x0000 empty), name 257
(id 4097 = 4097-char string, all 15 neighbour slots empty).
Coverage: byte-exact UTF-16 memcmp per slot vs authored expectations;
cch counted in units incl. surrogates; empty-slot skip proven by
decoding slots on BOTH sides of every gap; id->(block,slot) sweep for
ids 0..31 + 4096..4111; the 4097-char string end-to-end incl. the
utf8 truncation boundary (cap 4098 = OK, 4097 = TRUNCATED with
maximal prefix); damaged leaves (cut data-entry size, inflated count
prefix, 2-byte leaf) -> BAD_OFFSET; all-empty 16x0x0000 block ->
NOT_FOUND per slot, never an error; borrowed-view semantics (patched
body byte surfaces); NULL/ARG/provenance; determinism x3. Real
D2.LNG smoke (SKIP when priv/ absent): 2 leaves, NONE is RT_STRING —
confirming the 1.14d launcher tier and that STRINGTABLE serves the
other language packs.

## Localization path

RT_STRING leaf -> d2r_lng_string (u16 view) -> d2r_lng_utf8 -> same
UTF-8 consumer tier as tbl.c -> font .tbl glyphs -> DC6 frames ->
font_raster.c blit -> user32_text_adapters.c surfaces. UI strings
proper still live in MPQ `*.tbl`; RT_STRING is the LNG/launcher tier
(other-language packs ship STRINGTABLE LNGs — decoder is ready and
fixture-proven for when one arrives; D2.LNG 1.14d has none).

Run: gcc/clang -std=c11 -Wall -Wextra -Werror -Iruntime/include
tests/glm_wave2/lng_rtstring_test.c runtime/src/lng.c
(the tests/ tree is not in the make runtime wildcard — direct runs).
