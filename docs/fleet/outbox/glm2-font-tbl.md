# outbox — glm2-font-tbl (wave 44)

FILES:
- runtime/include/d2r/font_tbl.h — font .tbl reader API: d2r_font_tbl
  handle (borrowed buffer + header fields version/locale/height/width +
  derived glyph_count), d2r_font_glyph {code, width(=advance), height,
  present, frame, index}, d2r_font_tbl_open (signature + geometry
  validation, header-only tables legal), d2r_font_tbl_count,
  d2r_font_tbl_at (record order), d2r_font_tbl_lookup (codepoint scan,
  first wins), d2r_font_tbl_text_width (D2Win-style advance sum,
  missing glyphs contribute 0), d2r_font_tbl_errstr. House error enum:
  OK/ARG/TRUNCATED/BAD_MAGIC/NOT_FOUND. Decoupled DC6 contract: frame
  reference only; the sheet stays owned by dc6.c callers.
- runtime/src/font_tbl.c — implementation: exact "Woo!\x01" signature
  gate (rejects the real text-format impostors shipped alongside the
  fonts), derived count (len-12)/14 (format has no record-count field;
  aligned truncations are valid shorter tables by construction),
  u16 frame index @record+8 per D2MOO D2CharStrc (Go reader agrees;
  riiablo's u8 read compatible for stock ≤255 frames), linear lookup,
  offset arithmetic on proven bounds only, no allocation/globals.
- runtime/src/font_tbl_test.c — authored fixtures only: minimal
  1-glyph + header-only; multi-glyph non-identity indirection,
  duplicate codes (first wins, at() reaches the rest), code 0,
  width 0 (real exocet8 has zero-advance glyphs), width/height 255,
  frame 0xFFFF, unsorted order, present=0; impostor heads (#\r\n# /
  0000) + 6 near-miss spoofs; truncation at EVERY byte offset with
  per-cut expectations; per-byte garble sweep (per-byte expected
  codes, follow-ups safe under ASan/UBSan); text-width; NULL args;
  weak-linked DC6 compose-smoke (font record -> authored DC6 frame,
  dims agree, decode == w*h) — SKIP in the default link (218 checks),
  live when dc6.c is linked (248 checks).
- docs/fleet/FONT_TBL.md — ≤80-line brief: format-as-implemented with
  record table, API, test matrix, menu-text path status, real-asset
  verification path + read-only sweep evidence.
- docs/fleet/status/glm2-font-tbl.md, docs/fleet/outbox/glm2-font-tbl.md.
- artifacts (gitignored): build/glm2-font-tbl/ (draft iterations,
  both-compiler builds, sanitizer runs, MPQ-extracted evidence files).

VERIFY:
- make runtime: 49 PASS / 0 FAIL; "PASS runtime/font_tbl
  (218 checks)"; make-built ./build/font_tbl_test prints
  "runtime font_tbl: PASS (218 checks)" with the compose-smoke SKIP
  note (dc6.c not in the pattern-rule link).
- Direct gcc AND clang builds, both link modes: 218 checks (make
  parity) / 248 checks (dc6-linked, compose-smoke live) — all PASS.
- ASan/UBSan (detect_leaks=1, halt_on_error=1): clean, 248 checks.
- python3 tools/repo_guard.py tree: "clean — no Blizzard
  binaries/assets tracked (0 violations)".
- Real-asset evidence (READ-ONLY, build/ only): mpq.py extraction of
  data\local\font\latin\*.tbl from priv/game/1.14d/d2data.mpq — 14/14
  "Woo!\x01" tables decode (all 3,596 B = 12 + 256×14, version 1,
  code==record==frame); DEFAULT.TBL/FONTER.TBL impostors rejected
  BAD_MAGIC. Sample: font16.tbl 'A' -> w12 h10 frame 65.

PROPOSALS:
- Makefile (owner): add `DEPS_font_tbl := runtime/src/dc6.c` — one
  line, turns the compose-smoke from SKIP into a live 30-check block
  under `make runtime`. Verified green with it via direct both-compiler
  and sanitizer links; without it the test still passes (218 checks).
- TEXT_STACK.md owner: step 3 (fonts) can be marked done — string TBL
  ✅ → font TBL ✅ → DC6 ✅; only the rendering adapter remains.

NEXT: rendering-adapter lane (tbl.h + font_tbl.h + dc6.c -> raster
path, menu palette); unicode font tables once non-Latin MPQ extraction
is sanctioned; real-table golden test as a tracked SKIP-when-absent
fixture harness.
