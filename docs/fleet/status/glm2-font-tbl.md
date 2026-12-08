# status — glm2-font-tbl (wave 44)

Date: 2026-10-08
Lane: font .tbl decoder per formats.md §6 (the "Woo!\x01" format — NOT
the string-TBL format of tbl.c).

Delivered:
- runtime/include/d2r/font_tbl.h — font-TBL reader API (open/count/at/
  lookup/text_width/errstr), d2r_font_glyph {code,width,height,present,
  frame,index}, house error enum (OK/ARG/TRUNCATED/BAD_MAGIC/
  NOT_FOUND), borrowed-buffer zero-allocation handle, decoupled DC6
  contract documented (frame reference only, never opens the sheet).
- runtime/src/font_tbl.c — decoder: 5-byte signature check, 12-byte
  header, derived glyph count ((len-12)/14, no count field in format),
  u16 frame index @record+8 (D2MOO + Go agree; riiablo's u8 read is
  compatible for stock ≤255), linear codepoint lookup (first wins),
  u64-safe bounds math, no allocation/globals, fuzz-clean.
- runtime/src/font_tbl_test.c — 218 checks in the make-runtime link,
  248 with dc6.c linked: authored 1-glyph/multi-glyph/edge-metric
  fixtures, duplicate-code first-wins, impostor signatures (incl. the
  real text-format DEFAULT.TBL/FONTER.TBL heads), truncation at every
  byte offset with per-cut expectations (aligned cuts ARE shorter
  tables — format fact), per-byte garble sweep, text-width, NULL args,
  weak-linked DC6 compose-smoke (SKIP in the default link, live with
  DEPS_font_tbl).
- docs/fleet/FONT_TBL.md — format-as-implemented, API, test matrix,
  menu-text path (string TBL ✅ → font TBL ✅ → DC6 ✅ → render adapter
  = remaining), real-asset path.

Evidence:
- make runtime: 49 PASS / 0 FAIL incl. "PASS runtime/font_tbl"
  (218 checks).
- gcc AND clang -Wall -Wextra -Werror clean; direct runs identical in
  both link modes (218 / 248 checks).
- ASan/UBSan (leak=1, halt_on_error=1): clean, 248 checks.
- python3 tools/repo_guard.py tree: clean (0 violations).
- Real-asset sweep (READ-ONLY via tools/mpq.py into gitignored build/):
  14/14 d2data.mpq font tables decode (all 3,596 B = 12+256×14, ver 1,
  code==record==frame); 2 same-dir impostors rejected. Facts only in
  FONT_TBL.md; no game bytes tracked.

PROPOSAL (Makefile, one line, owner decision): DEPS_font_tbl :=
runtime/src/dc6.c — flips the compose-smoke from SKIP to live under
`make runtime` (verified green with it via direct both-compiler links;
without it the test still passes at 218 checks).

Honest limits: locale/header height-width semantics unconfirmed
(OpenD2 FIXME); unicode (>255-code) tables unverified against real
files; rendering adapter out of scope (remaining menu-text step).
