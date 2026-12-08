# Status — glm2-excel-production-closure (wave 44 bench #40)

- Lane: glm2-excel-production-closure (native, GLM flash)
- Started: 2026-10-08
- Owner files: runtime/src/excel_compile.c, runtime/src/excel_compile_test.c,
  Makefile (excel block), tests/glm_wave2/excel_production_closure_test.py,
  docs/fleet/EXCEL_PRODUCTION_CLOSURE.md, this file, lane outbox.
- Mission: adopt the fold parse in the production writer (succession to
  terminal txtbin via root routing); retire the harness md_patch rebind;
  repoint Makefile EXCEL_COMPILE_TEST_SRC to the canonical harness.
- State: **LANDED** (all three closures verified; gates green).

Evidence anchors:

- Production `xc_fold` replaces `xc_parse_ll` (types 2/3/4/6/8/26;
  type-26 set AND clear mirrored); registry untouched.
- Harness rebind surface deleted; acceptance uses registry schemas;
  units 81 → 75 checks, 0 failures; ACCEPTANCE 36/36 bit-exact
  (gcc + clang + ASan/UBSan).
- Makefile: stale w45 draft has no live reference; make runtime /
  test-excel-compile / -sanitize all run the canonical harness
  (75 checks + 36/36; before: the w45 draft's 26-check output).
- Fresh make-invoked run: 36/36 emitted payloads sha256 == reference
  (misc 4c0b0e6c…, skills 0b57ba62… — the EXCEL_MICRODIGS.md records).
- Suite `tests/glm_wave2/excel_production_closure_test.py`: 14 tests OK
  (adoption, retirement, repoint, census oracle re-run, make-invoked
  acceptance + sha256 parity + residual-byte probes).
- Full gates `make poc test runtime` exit 0 after EVERY edit (baseline,
  post-adoption, post-retirement, post-repoint); repo_guard tree clean.

Stale pins honestly recorded (pre-existing/expected, owner root):
w46 registration gate 6/9 (pins the retired link set + draft output
string); test-excel-linkers host-gcc `unused-but-set-variable` in the
untouched w47 test file (reproduces against HEAD shadow).
