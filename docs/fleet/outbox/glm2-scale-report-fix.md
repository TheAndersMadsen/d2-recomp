# outbox — glm2-scale-report-fix (wave 44)

FILES:
- tools/recomp/difftest/scale.py: cmd_report summary `order` list gains
  "RECORD-ARTIFACT" (after "UNTRIAGED-LIVENESS", ~line 517) so the
  column appears whenever a report carries record-artifact rows;
  CATEGORY dict pins `"record-artifact": "RECORD-ARTIFACT"` explicitly
  (behaviorally identical to the old `.upper()` fallback, now
  self-documenting); module docstring documents the category per
  FLAG_POLICY.md.
- tests/glm_wave2/scale_report_test.py (new, 4 fast tests, authored
  fixtures only): summary column appears for record-artifact rows with
  exact row/total cells; column order UNTRIAGED-LIVENESS <
  RECORD-ARTIFACT < DIVERGED; reports WITHOUT record-artifact rows gain
  no column (rounds 1–3 tables byte-identical behavior); a
  record-artifact row carrying triage facts still renders its notes.
  Scratch: build/glm2-scale-report/test/run-*/ (unique, removed).
- docs/fleet/status/glm2-scale-report-fix.md, this outbox.

VERIFY:
- python3 tests/glm_wave2/scale_report_test.py
  -> Ran 4 tests in 0.003s — OK
- round-4 roll-up (six real report.json paths as widen4 used):
  python3 tools/recomp/difftest/scale.py report \
    gameexe114d=build/glm2-compare-fixes/gameexe-run1/report.json \
    gameexe114dfloat=build/glm2-gameexe-float/float-run2-fallback/report.json \
    gameexe114d-widen=build/glm2-gameexe-widen/widen-merged-fp80/report.json \
    gameexe114d-widen2=build/glm2-gameexe-widen2/widen2-run2-fallback/report.json \
    gameexe114d-widen3=build/glm2-gameexe-widen3/widen3-run2-fallback/report.json \
    gameexe114d-widen4=build/glm2-gameexe-widen4/widen4-run2-fallback/report.json \
    --md build/glm2-scale-report/widen4_tables_record_artifact.md
  ->
  | module | VERIFIED-IDENTICAL | UNTRIAGED-LIVENESS | RECORD-ARTIFACT | DIVERGED | UNSUPPORTED-OPS | TOTAL |
  |---|---|---|---|---|---|---|
  | gameexe114d | 21 | 3 | 0 | 0 | 0 | 24 |
  | gameexe114d-widen | 84 | 6 | 0 | 2 | 4 | 96 |
  | gameexe114d-widen2 | 89 | 4 | 0 | 3 | 0 | 96 |
  | gameexe114d-widen3 | 88 | 5 | 0 | 3 | 0 | 96 |
  | gameexe114d-widen4 | 86 | 9 | 1 | 0 | 0 | 96 |
  | gameexe114dfloat | 22 | 3 | 0 | 1 | 0 | 26 |
  | **total** | **390** | **30** | **1** | **9** | **4** | **434** |
  (widen4's row now carries the RECORD-ARTIFACT 1 — 0x00666e00 seed 1 —
  previously counted out-of-band; detail table unchanged.)
- gate suites (result lines):
  tools/recomp/difftest/test_difftest.py -> Ran 23 tests — OK
  tools/recomp/difftest/test_context.py   -> Ran 3 tests — OK
  compare_fixes_test.py      -> Ran 18 tests — OK
  difftest_recover_test.py   -> Ran 12 tests — OK
  difftest_scale_test.py     -> Ran 6 tests — OK
  flag_policy_test.py        -> Ran 19 tests — OK
  float_lift_test.py         -> OK (fp80-standalone lift PASS)
  gameexe_corpus_test.py     -> Ran 12 tests — OK
  gameexe_float_corpus_test.py -> Ran 12 tests — OK
  gameexe_widen_test.py      -> Ran 12 tests — OK
  gameexe_widen2_test.py     -> Ran 10 tests — OK
  gameexe_widen3_test.py     -> Ran 11 tests — OK
  gameexe_widen4_test.py     -> Ran 12 tests — OK
  scale_report_test.py       -> Ran 4 tests — OK (new)
- make poc test runtime -> exit 0 (103 PASS lines; poc + unit tests +
  all runtime/* suites PASS)
- python3 tools/repo_guard.py tree
  -> repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)

STATUS: done. The verdict column rendering was already safe
(CATEGORY.get(..., upper()) fallback) — the only real gap was the
summary `order` list, now fixed; rounds 1–3 tables are unaffected (the
column only appears when a record-artifact row exists).

PROPOSALS:
1. (carried, cosmetic) scale.py prepare's IJL11.DLL name-vs-ordinal
   meta note reproduces (widen4 PROPOSALS 4).
2. (carried) priv/manifest.json Game.exe stale sha256 (widen4
   PROPOSALS 3).

NEXT: Nothing blocking. If round 5 runs, `scale.py report` needs no
further changes — re-run the six-module roll-up (now seven paths) and
the column persists; a natural extension would fold
build/glm2-scale-report/widen4_tables_record_artifact.md into
GAMEEXE_WIDEN4.md's roll-up section (widen4 lane's file, so theirs to
edit).
