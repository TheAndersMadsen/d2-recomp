# Outbox — glm2-excel-formula-bytecode (wave 44)

FILES: `tests/glm_wave2/excel_formula_bytecode_test.py` (new, owned),
`runtime/src/excel_compile_test.c` (succession edit — the formula
compiler `xf_*` family + `xc_formula` caches live in the txtbin-lane
harness where all column grammar lives, per the cubemain precedent;
excel_compile.c unchanged),
`docs/fleet/EXCEL_FORMULA_BYTECODE.md`,
`docs/fleet/status/glm2-excel-formula-bytecode.md`, this file.
Scratch/evidence under `build/glm2-excel-formula-bytecode/` (reflink
Game114d.exe copy for the decompile, before/after emission snapshots,
the Python prototype `formula_sim.py` the tracked test was finalized
from, the Ghidra-assisted analysis notes).

STATUS: LANDED. The formula-bytecode residual is closed: the excel→bin
compile path emits the exe's exact bytecode-cache offsets for every
formula cell of misc, skills and skilldesc; skilldesc is bit-exact end
to end; skills is 1 byte and misc 6 bytes from exact (both residuals
named, neither is formula bytecode).

Evidence (all commands run, real output):

- Grammar ground truth: decompiled Game.exe 1.14d (sha 631066c1…)
  FUN_00611BD0/FUN_00611C70/FUN_00631530 (thin wrappers: compile cell
  -> append to the per-table bytecode cache -> store the pre-append
  size), FUN_006c1ae0 (shunting-yard driver), FUN_006c11c0 (tokenizer),
  FUN_006c18a0 (shunt), FUN_006c1820 + LAB_006119e0/LAB_00631490
  (arity), FUN_006c19c0/FUN_006c1a50 (const/name emitters),
  FUN_006c0bc0 (fold evaluator), FUN_006bd130/FUN_006bd3c0 (pool
  probes), LAB_00611930/LAB_00631430 (function tables:
  min/max/accr[/skill/miss/stat/sklvl] / [stat]), FUN_006119f0/
  FUN_006314a0 (name resolvers). Every branch then confirmed against
  ALL 22,889 type-25 formula cells (misc 755, skills 12852,
  skilldesc 9282). Headline recoveries: caches restart per table;
  empty/failed cells 0xFFFFFFFF with no cache growth; balance counter
  = operand discipline (emitters +1); fold only when no name/function
  token appeared, replacing the stream with one const (signed-magnitude
  op 7/8/9); inside skill()/sklvl()/miss()/stat() args the name hits
  the skills/missiles/itemstatcost pools as a NUMBER (row id), else
  fourcc into skillcalc/misscalc as a NAME token (index), total miss =
  constant 0; '.field' subpaths are always NUMBER tokens and an
  unresolved one truncates the stream; ':' emits nothing; ',' shunts
  pop-only as token 3; lone '='/'!' truncate; unknown identifiers are
  constant 0; rand() is not a function.
- Byte parity (BEFORE regenerated from the tracked HEAD harness):
  misc 2898/64028 B differ (95.4739% parity) -> 6 (99.9906%);
  skills 3604/204208 (98.2351%) -> 1 (99.9995%);
  skilldesc 3479/63652 (94.5343%) -> 0 (100.0000%).
- Independent cross-check (fleet rule):
  `python3 tests/glm_wave2/excel_formula_bytecode_test.py` -> 12 tests
  OK, including the three-way row python == C == reference at every
  formula cell. The Python side caught two real C bugs: (1) the
  tokenizer name buffer was not NUL-terminated before the function-
  table check (stack garbage decided whether `skill(` was a function —
  this also silently corrupted fold decisions), and (2) the comparison
  opcodes were mapped in token order instead of executor order
  ('<' emitted the '>' opcode); the .bin acceptance cannot see either
  because only cache offsets are stored — exactly the class of error
  the cross-check rule exists for. ASan/UBSan clean; gcc AND clang
  -Wall -Wextra -Werror clean.
- Also fixed in the harness (exposed by the now-correct formula bytes):
  the missiles linker pool cap was 512 against 682 missiles.txt rows
  (every srvmissile*/cltmissile*/descmissile* lookup of a row >= 512
  missed) and the pettype pool was built from a nonexistent 'petType'
  column header (the real header is 'pet type'), so ALL pettype lookups
  missed. skills went 1617 -> 1 residual byte, skilldesc 1227 -> 0.
- Gates: `make poc test runtime` -> EXIT=0;
  `python3 tools/repo_guard.py tree` -> clean.

PROPOSALS (files not owned by this lane):

1. misc rec45-47 (Khalim Eye/Heart/Brain) TMogMin/TMogMax: the cells
   are a single space and the exe compiles 0xF0 (240) where any parse
   of ' ' gives 0. 6 bytes. Needs the exe's type-4/6 whitespace-cell
   rule (or a runtime-table override) — a small dedicated dig.
2. skills rec159 (MaggotEgg) byte 0x8: exe 0x10 vs model 0. 'warp'
   (type 26, aux 38) is empty in the txt; the bit-4 source is
   unrecovered. 1 byte. Same dig style as (1).
3. monstats2 0x25 aggregate byte remains the last non-formula DIFF —
   unchanged proposal, own bench lane (monstats2-aggregate).
4. For the monstats2-aggregate lane: the 0x25 byte sits in a hole of
   the transcribed schema (like this lane's warp byte) — the recipe
   that worked here was diffing the FULL record bytes first and only
   then attributing columns; column-order assumptions cost me several
   dead ends (including a wrong stride assumption — skilldesc is 288,
   not the 328 documented for cubemain).

NEXT: monstats2-aggregate (0x25) then the two micro-digs above; after
that the excel->bin path is fully bit-exact for all 36 tables.
