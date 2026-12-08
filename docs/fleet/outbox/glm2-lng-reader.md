# outbox — glm2-lng-reader (wave 44)

FILES:
- runtime/include/d2r/lng.h (new)
- runtime/src/lng.c (new)
- runtime/src/lng_test.c (new; roster said tests/glm_wave2/lng_test.c —
  moved to runtime/src/ so the Makefile wildcard auto-builds it, no
  Makefile edit needed)
- docs/fleet/LNG_READER.md (new)
- docs/fleet/status/glm2-lng-reader.md (new)
- docs/fleet/outbox/glm2-lng-reader.md (this file)

VERIFY:
- make runtime → "PASS runtime/lng" (10,593 checks) + 29 sibling PASSes,
  0 FAIL ("30/30")
- gcc and clang -std=c11 -Wall -Wextra -Werror: clean builds, PASS;
  ASan+UBSan (both compilers): PASS, no reports
- python3 tools/repo_guard.py tree → "clean — no Blizzard binaries/assets
  tracked (0 violations)"
- make poc test → OK (24 tests)
- repeated direct runs byte-identical PASS (determinism)

STATUS: done. Real-evidence smoke included: priv/game/1.14d/D2.LNG walked
read-only in-test (SKIP when absent) — 2 leaves: RT_ACCELERATOR
(name 100, lang 0x409, 8 B) + RT_MESSAGETABLE (name 1, lang 0x409,
0x134 B; ids 0xEFFF0001..8, ANSI, lengths verified, content withheld).
Facts only in docs; no game bytes in tracked files.

PROPOSALS (files I do not own):
1. pe_image.h: add a raw-view/RVA-read accessor for loaded images (e.g.
   `const void *d2r_pe_raw(const d2r_pe_image *img, size_t *len)` for
   d2r_pe_load_datafile results, or `int d2r_pe_read(img, rva, n, out)`),
   plus Makefile `DEPS_lng := runtime/src/pe_image.c` — enables an
   in-arena composition test (load datafile → walk its resources) and
   later FindResourceA-style adapters over live images.
2. glm2-rsrc-localalloc (kernel32_rsrc_adapters, in flight): LNG_READER.md
   documents the tested walker semantics — esp. that ALL entry offsets
   (subdir, data entry, inline name) are .rsrc-base-relative, and that
   leaves hang off depth-2 dirs. Cross-reference before implementing
   FindResourceA to reuse the format facts.

NEXT: other language packs' LNGs (RT_STRING-shaped) through the already
landed d2r_lng_string/utf8 path; launcher-error adapter over
d2r_lng_msg → user32 text path once menu integration starts.
