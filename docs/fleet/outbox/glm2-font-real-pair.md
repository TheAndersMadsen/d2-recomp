# outbox — glm2-font-real-pair (wave 44)

FILES:
- tests/glm_wave2/font_real_pair_test.py (new; the whole lane — Python
  unittest embedding the generated C harness)
- docs/fleet/FONT_REAL_PAIR.md (new; exactly 70 lines)
- docs/fleet/status/glm2-font-real-pair.md (new)
- docs/fleet/outbox/glm2-font-real-pair.md (this file)

No production file touched (tbl/font_tbl/dc6/font_raster/raster/
palette/address_space/user32_text_adapters/user32shim/winshim/dispatch/
cpu/pe_image are linked by the generated harness, never edited; no
Makefile change). Real font files live under gitignored
build/glm2-font-real-pair/run-001/font (extraction, READ-ONLY) and
run-<uniq>/ (harness + PPMs + evidence.txt). No boot runs; no game
bytes in tracked files (stdout/TSV/docs: counts, metrics, hashes only).

Extraction (explicit, budget-capped; ≤20 files / ≤5 MB budget — used
8 files / 331,089 B): d2data.mpq data\local\font\latin font16/24/30/42
.tbl + .DC6, sha256s:
  font16.tbl 364f807b8258e4aca6a653f72264da8ab978fc109dc4b476f2bd3c9caa6e22e7
  font24.tbl 379b8a284717e0b3e9ec1e1ae9973a4e5cf726ddca11d5dd157f5daa6ec03e2e
  font30.tbl 0b645bfa2b9245e6d919793de447cc1e139bb61bd4eed513f51f7f362ff5d22b
  font42.tbl e102017d6482b06bb32cef758798641abdaa2bdade6195db082342458b7d87e7
  font16.DC6 4ce4d453d11e6f143cb76a2b725a245665c0e5e234002781c0ed9a6d389856c3
  font24.DC6 1b0ccac735c27f299fbab66aa814d7f1e7cc0bac0d76b6134845db08ef7c6d90
  font30.DC6 56d7a9d37cade636e9103c96c632d9fcfa0fa0c6a9801e9bdd17accaa1c96597
  font42.DC6 ad932e6fb4d402188ffbd648c2e36ece9c0682103603e3d2b274092ac086d31c

VERIFY (repo root; real outputs):
1. Suite, real tier present:
   python3 tests/glm_wave2/font_real_pair_test.py
   -> Ran 9 tests in 5.385s  OK
   -> "font-real-pair: artifacts in build/glm2-font-real-pair/
      run-20261008-070958-69afb611"
   All 4 pairs PAIRED: pair counters all 0 (bad_at/code_mm/frame_mm/
   not_present/frame_oor/h_mm/lookup_mm); cells 14x16/22x26/29x30/
   39x41; 256/256 frames decoded per sheet, per-sheet FNVs
   6bf39c0a0a9010ff / 0a4dc08e9faf646c / 4bf11c191b5e0409 /
   8b06d1bf41843758 == Python mini-decoder. Render "SINGLE PLAYER"
   (13 cells, 0 misses, w=115/168/208/282, h=16/26/30/41): surface FNV
   d523ba36b58c6048 / 98871fa33ca21a00 / 6280d4dbc9fc6f77 /
   0099301211bb8566 — identical for font_raster, native TextOut-class,
   guest TextOutA and guest DrawTextA; extent == metrics; DrawTextA
   returns 10/15/19/27; PPMs byte-exact vs compose truth; FNVs stable
   across reruns x gcc/clang (test_05 asserts row-equality + PPM
   bytes).
2. SKIP proof (staging absent):
   FONT_REAL_PAIR_STAGING=/nonexistent python3 \
     tests/glm_wave2/font_real_pair_test.py
   -> Ran 9 tests in 0.000s  OK (skipped=5)
3. make poc test runtime -> exit 0, 53 PASS lines, tail:
   runtime unitcomp: PASS / user32shim_test: all checks passed /
   wavfile_test: 59 checks, 0 failures / runtime winshim: PASS
4. python3 tools/repo_guard.py tree
   -> repo_guard: clean — no Blizzard binaries/assets tracked
      (0 violations)

STATUS: done. Font tier AUTHORED -> REAL: structural pairing (every
glyph frame resolves in-sheet; stock-Latin code==record==frame
identity), 1,024/1,024 real frames decoded, real-pixel render evidence
through font_raster AND the user32 text adapters, deterministic across
compilers. Honesty documented: shapes are the game's art — no artistic
claim; record width = advance, sheets ship uniform cells (the
format-dims agreement the brief guessed does NOT hold on real files and
is documented as the advance-vs-ink-cell fact instead).

PROPOSALS:
- Makefile (not owned): none needed — harness self-compiles. If a
  tracked driver is wanted later, add a test-recomp-style target.
- menu-text-e2e owner: swap the authored font for these REAL pairs
  (staging paths compose: their TBL staging + this font staging) to
  make the e2e font REAL too.
- FONT_TBL.md owner: the "Real-asset verification path" section can now
  point at FONT_REAL_PAIR.md for the promoted real tier (it asked for
  exactly this promotion).

NEXT: menu-text-e2e over real strings + real fonts (full REAL menu-text
path); optionally extend FONTS to the remaining 10 latin pairs (one
budget raise, same harness).
