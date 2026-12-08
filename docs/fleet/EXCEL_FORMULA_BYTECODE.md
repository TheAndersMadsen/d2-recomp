# EXCEL_FORMULA_BYTECODE — the recovered D2 formula compiler

Lane `glm2-excel-formula-bytecode` (wave 44), 2026-10-08. Closes the
formula-bytecode residual of the excel-compile path: the type-25
calc/param columns of misc, skills and skilldesc now compile to the
exe's exact bytecode-cache offsets. skilldesc is bit-exact end to end;
skills is 1 byte and misc 6 bytes from exact (both residuals named and
non-formula, below).

## Ground truth (Game.exe 1.14d, sha 631066c1…)

- Wrappers FUN_00611BD0 / FUN_00611C70 / FUN_00631530: compile the
  cell with FUN_006c1ae0 (1 KiB scratch); on success append the bytes
  to the table's bytecode cache (FUN_006118b0) and store the
  pre-append size as the record u32. Empty/failed cells = 0xFFFFFFFF,
  no cache growth. Caches restart per table (offsets start at 0).
- Tokenizer FUN_006c11c0: skips whitespace AND '"'; numbers wrap u32;
  'name(' (optional space run) = function call, consuming the '(';
  '.'-subfields always resolve as NUMBER tokens (an unresolved one
  ends the stream); <= >= == != two-char; lone '='/'!' and unknown
  chars end the stream.
- Compiler FUN_006c1ae0: shunting-yard, op stack max 64 ('(' pushes
  sentinel 0x02, functions push marker 0x01 + id), precedence
  DAT_006fc874, shunt FUN_006c18a0 pops >= precedence (',' shunts
  pop-only as token 3; ':' emits nothing). Balance counter = operand
  discipline: const/name emitters FUN_006c19c0/FUN_006c1a50 +1 each,
  pops -arity (FUN_006c1820: comparisons/arith 2, unary minus 1,
  '?' 3, function via arity_fn — sklvl 3, else 2). ')' emits ops down
  to the sentinel; function markers emit 01 <id-low-byte>. Final
  flush NUL-terminates.
- Fold: expressions with NO name/function token are evaluated
  (FUN_006c0bc0, no table) and replaced by one const (op 7/8/9 by
  signed magnitude; i32 wrap, IDIV trunc, /0 -> 0, signed compares,
  pow right<=0 -> 1; unknown opcode stops at stack top).
- Names: inside skill()/sklvl()/miss()/stat() the argument hits the
  skills/missiles/itemstatcost string pools -> NUMBER(row id)
  ("base"->1, "mod"->2); everything else fourccs (4 chars, space-
  padded) into skillcalc/misscalc -> NAME token (op 4/5/6); a total
  miss compiles constant 0. Resolver flags: 0 -> NAME (blocks fold),
  1 -> NUMBER (foldable). Functions: min/max/accr both paths, plus
  skill/miss/stat/sklvl (skills) / stat (items); rand() is NOT one.

## Implementation + proof

- C: runtime/src/excel_compile_test.c (`xf_*` family + `xc_formula`),
  the txtbin-lane harness per the cubemain succession pattern;
  excel_compile.c unchanged. gcc AND clang -Wall -Wextra -Werror
  clean; ASan/UBSan clean.
- Python: tests/glm_wave2/excel_formula_bytecode_test.py re-derives
  the whole compiler (dict pools, pure functions) — the fleet
  independent cross-check; it caught two real C bugs (unterminated
  name buffer before the function-table check; comparison opcodes
  mapped in token order instead of executor order — invisible to the
  .bin diff, which stores only cache offsets).
- Byte parity (BEFORE regenerated from tracked HEAD): misc
  2898/64028 -> 6; skills 3604/204208 -> 1; skilldesc 3479/63652 -> 0.
- Three-way: python == C == reference at all 22,889 formula cells
  (misc 755, skills 12852, skilldesc 9282). Also fixed en route: the
  missiles pool cap (512 < 682 rows) and the pettype pool column
  ('pet type', not 'petType').

## Named residuals (NOT formula bytecode; out of scope here)

- monstats2 0x25 aggregate byte — own bench lane.
- misc rec45-47 (Khalim organs) TMogMin/TMogMax: ' ' cells compile to
  0xF0 in the exe vs 0 in the model (6 bytes; rule unrecovered).
- skills rec159 (MaggotEgg) byte 0x8: exe 0x10 vs model 0 (1 byte;
  'warp' type-26 bit source unrecovered).
