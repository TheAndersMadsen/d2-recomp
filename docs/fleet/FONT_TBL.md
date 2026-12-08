# FONT_TBL — font .tbl reader (wave 44, glm2-font-tbl)

Status: LANDED (`runtime/src/font_tbl.c`, `runtime/include/d2r/
font_tbl.h`, `runtime/src/font_tbl_test.c`; 218 checks in the
`make runtime` link / 248 with dc6.c linked, gcc+clang
`-Wall -Wextra -Werror` clean, ASan/UBSan clean). Same `.tbl` extension
as string tables, completely different format — do NOT confuse with
`d2r/tbl.h` (string TBLs hash keys; fonts map codepoints).

## Format as implemented (formats.md §6 + D2MOO D2CharStrc/D2FontStrc)

Header, 12 bytes LE: `"Woo!\x01"` (magic 4 + version byte; version u16
@4 = 0x0001), u32 locale @6, u8 height @10, u8 width @11. Then N ×
14-byte glyph records, NO record-count field — count is derived
`(len-12)/14`. Record: u16 code @0 (unicode; == record # in stock, not
required), u8 — @2, u8 width @3 (cell width == advance), u8 height @4,
u8 present @5 (1 in stock), u16 — @6, u16 frame @8 (DC6 frame index in
the paired sheet), u32 — @0A. No CRC (unlike string TBLs); no hash
table — lookup is a linear scan on the u16 code, first record wins.
Frame is u16 @8 per D2MOO (decompiled) + the Go reader; riiablo's u8
read is identical for stock ≤255 frames. Aligned truncations are valid
shorter tables (no count field); anything shorter/misaligned is
TRUNCATED; bad signature is BAD_MAGIC. Borrowed buffer, reentrant.

## API (runtime/include/d2r/font_tbl.h)

    d2r_font_tbl_open(t, data, len);      d2r_font_tbl_count(t);
    d2r_font_tbl_at(t, n, &g);            /* record order             */
    d2r_font_tbl_lookup(t, code, &g);     /* codepoint scan, 1st wins */
    d2r_font_tbl_text_width(t, codes, n); d2r_font_tbl_errstr(err);
`d2r_font_glyph` = {code, width(=advance), height, present, frame, index}.
Errors (house tbl/dcc convention): OK, ERR_ARG, ERR_TRUNCATED,
ERR_BAD_MAGIC, ERR_NOT_FOUND. Decoupling contract: the reader NEVER
opens the DC6 — callers parse the paired sheet via d2r_dc6_parse and
index it with glyph.frame (d2r_dc6_decode_frame for pixels).

## Test matrix (font_tbl_test.c — authored fixtures only)

- 1-glyph minimal + header-only; header metadata round-trips.
- Multi-glyph: non-identity code→frame indirection, duplicate codes
  (first wins; at() reaches the second), code 0, width 0 (real
  fontexocet8.tbl ships zero-advance glyphs), width/height 255, frame
  0xFFFF, unsorted order, present=0; text-width; NULL args.
- Impostor signatures: real text-format `#\r\n#` (DEFAULT.TBL) and
  `0000` (FONTER.TBL) heads from the same MPQ dir + 6 near-miss
  spoofs → BAD_MAGIC.
- Truncation at EVERY byte offset (non-aligned → TRUNCATED, aligned →
  valid shorter table, exact derived count); per-byte garble sweep
  with per-byte expected codes, follow-ups safe under ASan/UBSan.
- Compose-smoke: font record → authored 3-frame DC6 via the real
  d2r_dc6_parse/decode_frame/free — frame refs honored verbatim, glyph
  dims == referenced frame dims, decode == w*h. dc6.c is not in the
  default `%_test` link, so dc6 entries are weak-declared: SKIP (with
  proposal note) when absent, live when linked (248 checks).

## Menu-text path status

1. String TBL ✅ (tbl.c, 612 checks) → 2. Font TBL ✅ (THIS) →
3. DC6 font sheet ✅ (dc6.c) → 4. Rendering adapter = REMAINING step
   (tbl.h strings + font_tbl.h advances + dc6.c frames through the
   existing raster/present path).
Pairing: `data\local\font\latin\<name>.tbl` pairs `<name>.DC6` in the
same dir (stock Latin: 256 frames, code==record==frame — an identity
the decoder never relies on).

## Real-asset verification path + evidence (READ-ONLY, facts only)

Sweep via `python3 tools/mpq.py extract priv/game/1.14d/d2data.mpq
'data\local\font\latin\<f>.tbl' build/glm2-font-tbl/evidence/<f>`
(gitignored; repo_guard clean, no game bytes tracked): 14/14
`Woo!\x01` tables decode OK; all exactly 3,596 B = 12+256×14, version
0x0001, locale 0x01000000, unknowns {0,1,0,0}, code==record==frame,
per-file uniform height. Samples through d2r_font_tbl_open: font16 'A'
w12 h10 frame 65; font42 'A' w30 h27; fontexocet8 'A' w9 h13 + a
zero-width glyph. 2 same-extension impostors (DEFAULT.TBL 8,922 B
`#\r\n#`, FONTER.TBL 2,304 B `0000`) rejected BAD_MAGIC.
Future: promote the sweep to a tracked SKIP-when-absent test; confirm
`locale` semantics on non-Latin tables; unicode codes >0xFF unverified
against real files.
