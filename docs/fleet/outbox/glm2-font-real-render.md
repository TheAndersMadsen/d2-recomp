# outbox — glm2-font-real-render (wave 44)

FILES:
- tests/glm_wave2/font_real_render_test.py (new; the whole lane —
  stdlib unittest + generated C harness under build/)
- docs/fleet/FONT_REAL_RENDER.md (new; exactly 70 lines)
- docs/fleet/status/glm2-font-real-render.md (new)
- docs/fleet/outbox/glm2-font-real-render.md (this file)

No production file touched: tbl/font_tbl/dc6/font_raster/raster/
palette/address_space/user32_text_adapters/user32shim/winshim/dispatch/
cpu/pe_image are linked by the generated harness, never edited; no
Makefile change. Both feeding stagings reused READ-ONLY (no
re-extraction): build/glm2-font-real-pair/run-001/font +
build/glm2-tbl-real-verify/run-001/tbl. Unique run dirs under
build/glm2-font-real-render/run-<uniq>/ (gitignored). No boot runs; no
game bytes in tracked files (record numbers, lengths, metrics, hashes
only — strings/PPMs stay under build/).

VERIFY (repo root; real outputs):
1. Suite, real tier present:
   python3 tests/glm_wave2/font_real_render_test.py -v
   -> Ran 13 tests in 6.141s  OK (6 truth-model + 7 real-tier)
   -> "font-real-render: artifacts in
      build/glm2-font-real-render/run-20261008-164844-b6c11dc8"
   Real tier: 5391-record real TBL -> 12 real strings (len 1..12,
   records 3404/3345/777/713/766/704/716/776/686/823/731/786); all 4
   pairs PAIRED (pair counters all 0, cells 14x16/22x26/29x30/39x41);
   256/256 frames decoded per sheet, per-sheet FNVs 6bf39c0a0a9010ff /
   0a4dc08e9faf646c / 4bf11c191b5e0409 / 8b06d1bf41843758 == Python
   mini-decoder == the font-real-pair pins (cross-lane). 120 probe
   renders (each distinct string code alone, per font): byte-exact vs
   the Python compose of the real DC6 frame at the pen + literal
   per-pixel PPM read-back. 144 string renders cell-exact vs the
   sequential compose (FNV + rgb FNV + metrics + PPM bytes). 96 miss
   rows (0x100 absent-code at vlen/2): SKIP == miss-deleted, STOP ==
   prefix. DrawTextA: rc == 10/15/19/27, FNV == font_raster on 48/48.
   Stable across reruns x gcc/clang; PPMs byte-identical.
2. SKIP proof (staging absent):
   FONT_REAL_PAIR_STAGING=/nonexistent FONT_REAL_RENDER_TBL=/nonexistent \
     python3 tests/glm_wave2/font_real_render_test.py
   -> Ran 13 tests in 0.000s  OK (skipped=7)
3. make poc test runtime -> exit 0; tail:
   wavfile_test: 59 checks, 0 failures / PASS runtime/wavfile /
   d2r: UnhandledExceptionFilter hit at 00001234 / runtime winshim:
   PASS / PASS runtime/winshim
4. python3 tools/repo_guard.py tree
   -> repo_guard: clean — no Blizzard binaries/assets tracked
      (0 violations)

STATUS: done. The composed lane is real end to end: real game strings,
real game fonts, our raster + DrawTextA bodies, deterministic, with
glyph-level (per-pixel, per-frame) rendered evidence. Honesty held:
this is NOT pixel-truth vs the original renderer — that comparison
belongs to the render lane; documented in FONT_REAL_RENDER.md.

PROPOSALS:
- Makefile (not owned): none needed — the harness self-compiles.
- menu-text-e2e owner (terminal lane): its authored-font half is now
  superseded by this lane for real-font renders; no action required.
- town-palette-check owner: the natural next compose is this lane's
  surfaces through the real ACT palette (grayscale identity today).
- render-lane owners: when original-renderer captures exist, this
  lane's 264 pinned renders are the ready-made comparison corpus.

NEXT: nothing blocking the text vertical; if a follow-on is wanted,
extend FONTS to the remaining 10 latin pairs (one staging budget
raise, same harness) or hand the pinned corpus to the render lane.
