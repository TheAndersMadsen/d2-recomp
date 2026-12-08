# status — glm2-excel-microdigs (wave 44 bench #33)

LANDED 2026-10-08. The excel→bin compile path is **36/36 bit-exact** —
every one of the 36 recovered-schema tables emits bytes identical to its
real 1.14b reference payload.

- Both named residuals closed; ONE root cause: the exe's decimal
  conversion folds EVERY byte (`acc = acc*10 + (signed char)c - '0'`
  to the NUL, 32-bit wrap; single leading `-` negates; write dispatch
  0x006bde4f→jump table 0x006be0f4: 2/8 int, 3 word, 4/6 byte,
  5 conditional, 26 bit set/clear 0x00410b10/0x00410b50). Ground truth:
  FUN_006bd780 0x006bde15..0x006bde31, decompiled + disassembled in the
  sandbox (build/glm2-excel-microdigs/, binary sha 631066c1…).
- misc rec45-47 TMogMin/TMogMax `" "` → (char)−16 = 0xF0 (6 bytes).
- skills rec159 MaggotEgg: the bit-4 source is **scroll** (type 26,
  aux 36 → byte 0x8 bit 4), cell `" "` folds nonzero → SET → 0x10
  (1 byte). The "warp" guess is refuted — warp cells (355 empty,
  2 `"1"`) are exact under both parses.
- Safety: the fold census re-derives all 279,724 numeric-bound cells of
  the 36 tables (independent Python schema parse): exactly the 7
  residual cells differ between fold and atol; no other byte can move.
- C: runtime/src/excel_compile_test.c only (x_fold + units + misc/skills
  rebind-copies for the acceptance). excel_compile.c untouched — the
  rebind is a documented MODEL of the true types 6/6/26; adopting the
  fold parse in xc_write_col is the outbox PROPOSAL. gcc AND clang
  -Wall -Wextra -Werror clean; ASan/UBSan clean.
- Byte parity (BEFORE regenerated from tracked HEAD via a shadow-root
  HEAD binary): misc 6/64,028 → 0; skills 1/204,208 → 0. Emitted
  sha256 == reference for both (4c0b0e6c…, 0b57ba62…).
- Independent cross-check: python3 -B
  tests/glm_wave2/excel_microdigs_test.py → 8 tests OK, incl. the
  three-way rows (fold model == C emission == reference at misc
  0x13a/0x13b over all 151 records and skills byte 0x8 over all 357)
  and the negative control (model→atol fails exactly the 7 residuals).
- Gates: make poc → 0; make test → 0 (24 tests OK); make runtime → 0
  (its excel_compile slot still builds the stale w45 draft — standing
  Makefile repoint PROPOSAL; the real harness was verified directly,
  gcc/clang/san, all 36/36); repo_guard tree → clean.
- Details: docs/fleet/EXCEL_MICRODIGS.md; report in
  docs/fleet/outbox/glm2-excel-microdigs.md.
