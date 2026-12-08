# outbox — glm2-lng-rtstring (wave 44)

FILES:
- tests/glm_wave2/lng_rtstring_test.c (new; only file with code)
- docs/fleet/LNG_RTSTRING.md (new)
- docs/fleet/status/glm2-lng-rtstring.md (new)
- docs/fleet/outbox/glm2-lng-rtstring.md (this file)
- runtime/src/lng.c: UNTOUCHED — d2r_lng_string/utf8 were already
  landed; the untested path needed coverage, not code.

VERIFY (real output):
- gcc -std=c11 -Wall -Wextra -Werror -Iruntime/include
    -o build/glm2-lng-rtstring/rtstring_gcc
    tests/glm_wave2/lng_rtstring_test.c runtime/src/lng.c
  clang (same flags) -> BOTH_COMPILE_CLEAN
- build/glm2-lng-rtstring/rtstring_gcc && ..._clang:
    runtime lng-rtstring: PASS (391 checks)   [both; plus ASan+UBSan
    variants of both compilers PASS, no reports; repeated runs
    byte-identical: md5 0c919494a7fc84389e47e6a2e452aa76 x3]
- make runtime -> exit 0, 31/31 "PASS runtime/<mod>" incl.
    runtime lng: PASS (10593 checks) / PASS runtime/lng; 0 FAIL
  (one earlier run hit a transient "Error 2" with no FAIL runtime
  line — clean on immediate rerun and with -k; likely a build-dir
  race with a concurrent fleet lane; worth watching, not mine)
- make poc test -> "Ran 24 tests ... OK"
- python3 tools/repo_guard.py tree -> "clean — no Blizzard
  binaries/assets tracked (0 violations)"

STATUS: done. RT_STRING path (d2r_lng_string + d2r_lng_utf8) is now
fixture-proven: full/partial/4097-char blocks, empty-slot skips
byte-exact on both sides of every gap, LoadString id->(block,slot)
mapping incl. the 15->16 block boundary, damaged leaves -> BAD_OFFSET,
all-empty block -> NOT_FOUND x16, borrowed-view semantics. Real
D2.LNG smoke confirms it ships NO RT_STRING (accelerator+messagetable
only) — the path exists for other language packs' LNGs.

PROPOSALS (files I do not own):
1. If a wave wants `make runtime` to cover this suite: move/symlink
   the test to runtime/src/lng_rtstring_test.c (wildcard auto-builds
   it; links lng.c + address_space.c per the generic rule) — I kept
   the OWNED path per brief. No Makefile edit needed for that route.
2. kernel32_rsrc_adapters lane: FindResourceA/LoadStringA(W) over a
   live image should reuse these format facts (block name = (id>>4)+1,
   slot = id&15; empty slot = NOT_FOUND; count is code units) — see
   docs/fleet/LNG_RTSTRING.md; my fixture builder can seed a
   composition test once pe_image exposes a raw-view accessor (the
   lng-reader outbox PROPOSAL 1).

NEXT: real RT_STRING evidence — run the decoder over an actual
non-English LNG/language DLL from the 1.14d pack (READ-ONLY walk,
facts-only doc update) to confirm the fixture model against Blizzard
bytes, and the launcher-error adapter (d2r_lng_msg -> user32 text
path) when menu integration starts.
