# status — glm2-excel-formula-bytecode (wave 44)

Lane: close the formula-bytecode residual (the top-value excel→bin
residual: misc, skills, skilldesc — 3 of the 4 remaining table DIFFs).
Successor lane to glm2-excel-cubemain (landed cubemain bit-exact,
32/36 tables) using its proven recipe: decompile the 1.14d callbacks,
confirm every branch against ALL records, then the three-way
python == C == reference proof.

## State: LANDED (formula bytecode closed; 33/36 tables; skilldesc
bit-exact end to end)

- Grammar recovered from Game.exe 1.14d FUN_006c1ae0 (shunting-yard
  formula compiler) + FUN_006c11c0 (tokenizer) + FUN_006118b0 (bytecode
  cache append — the record u32 is the pre-append cache size, caches
  restart per table), decompiled via Ghidra and validated against all
  22,889 type-25 formula cells of the three tables.
- C compile path: runtime/src/excel_compile_test.c gained the `xf_*`
  compiler family + `xc_formula` caches (succession edit into the
  txtbin-lane harness where all column grammar lives; excel_compile.c
  needed NO changes). Also fixed two harness pool defects exposed by
  the now-correct formula bytes: the missiles pool cap (512 < 682
  rows) and the pettype pool source column ('petType' vs the real
  'pet type' header).
- Independent cross-check (fleet rule):
  tests/glm_wave2/excel_formula_bytecode_test.py re-derives the whole
  compiler in structurally different Python; it caught two real C bugs
  (unterminated name buffer; comparison opcodes mapped in token order
  instead of executor order — invisible to the .bin diff).
- Byte parity: misc 2898/64028 → 6; skills 3604/204208 → 1;
  skilldesc 3479/63652 → 0 (100.0000%).

## Verify

    gcc|clang -std=c11 -O1 -Wall -Wextra -Werror -Iruntime/include \
        -o build/glm2-excel-formula-bytecode/canon_test \
        runtime/src/excel_compile_test.c runtime/src/excel_compile.c \
        && build/glm2-excel-formula-bytecode/canon_test
      → units: 51 checks, 0 failures; ACCEPTANCE 33/36 bit-exact
    python3 tests/glm_wave2/excel_formula_bytecode_test.py  # 12 tests OK
    make poc test runtime                            # exit 0
    python3 tools/repo_guard.py tree                 # clean

## Named residuals left (all non-formula, documented in
## EXCEL_FORMULA_BYTECODE.md)

- monstats2 0x25 aggregate byte (own bench lane; out of scope).
- misc rec45-47 TMogMin/TMogMax ' ' cells → exe 240 vs model 0 (6 B).
- skills rec159 warp bit byte → exe 0x10 vs model 0 (1 B).
