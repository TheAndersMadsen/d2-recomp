# outbox — glm2-menu-text-e2e (wave 44)

FILES:
- tests/glm_wave2/menu_text_e2e_test.py (new; entire lane — Python
  unittest embedding the generated C harness)
- docs/fleet/MENU_TEXT_E2E.md (new; exactly 70 lines)
- docs/fleet/status/glm2-menu-text-e2e.md (new)
- docs/fleet/outbox/glm2-menu-text-e2e.md (this file)

No production file touched (tbl/font_tbl/dc6/font_raster/raster/palette/
address_space are linked, never edited; no Makefile change). The C
harness is generated per run into gitignored build/glm2-menu-text-e2e/
run-<uniq>/ (PPMs + evidence.txt live there too). No boot runs; no game
bytes in tracked files (stdout/TSV/docs: record numbers, lengths,
metrics, hashes only).

VERIFY (repo root; real outputs):
1. Suite with real TBL staging:
   python3 tests/glm_wave2/menu_text_e2e_test.py -v
   -> Ran 11 tests in 1.705s  OK
   -> "menu-text e2e: artifacts in build/glm2-menu-text-e2e/
      run-20261008-063731-64e5b8f3"
   Real tier: eng_string (5391 records, 8 strings) + eng_patch (869/8),
   48 renders — every surface FNV, rgb FNV, metrics and PPM bytes equal
   the Python compose truth; 95/95 frame FNVs equal the pattern; FNV
   table tail (rec/len asis|skip|stop): 686/9 15ec82562e7cf4c3|
   e2baa42da57a6943|5f29f7eb56f9cd03 · 724/17 7e9b819efdc0df4e|
   f2fae1ebc932062a|893ecce2d437022a; eng_patch asis 0/15
   3121012f46ba1218 (full 48-row table: run-*/evidence.txt).
2. SKIP-proven run (staging absent):
   MENU_TEXT_STAGING=/tmp/opencode/nonexistent python3 \
     tests/glm_wave2/menu_text_e2e_test.py -v
   -> Ran 11 tests in 0.004s  OK (skipped=5)  [real tier SKIPs, truth
      model still runs]
3. gcc AND clang harness builds (inside the suite): -std=c11 -O2
   -Wall -Wextra -Werror -pedantic over the harness + runtime/src/
   {tbl,font_tbl,dc6,font_raster,raster,palette,address_space}.c —
   both clean; selection/frame/render records and PPM bytes identical
   across reruns and compilers (test_05).
4. make poc -> lift+build OK; make test -> Ran 24 tests in 53.463s OK;
   make runtime -> 51 PASS / 0 FAIL (tail: "PASS runtime/tbl ... 612
   checks; PASS runtime/raster ... PASS runtime/pe_image").
5. python3 tools/repo_guard.py tree -> "repo_guard: clean — no Blizzard
   binaries/assets tracked (0 violations)"

STATUS: done — real game strings through the real landed pipeline
(tbl ITERATION -> font_tbl -> dc6 -> font_raster -> raster) to PPM +
FNV evidence; glyph-cell exactness proven against hand-derivable compose
truth; SKIP/STOP fallback proven with documented miss code 0x7F; honest
tiering (strings real, font authored) stated in the doc.

PROPOSALS: none — no shared file needed changes.

NEXT: real font pairs (data\local\font\latin\*.tbl + .DC6 extraction)
to upgrade the FONT tier from authored to real, wired through the landed
user32 text adapters (see MENU_TEXT_E2E.md "Remaining path"); tbl-hash
RE remains the lookup successor but is not a blocker (iteration works).
