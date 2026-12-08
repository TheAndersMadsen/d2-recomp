# EXCEL_PRODUCTION_CLOSURE — the fold parse is production, 36/36 via make

Lane `glm2-excel-production-closure` (wave 44 bench #40, root-routed
ownership handoff from terminal txtbin), 2026-10-08. The excel→bin
compiler's PRODUCTION writer now carries the recovered fold parse, the
harness rebind model is RETIRED, and `make runtime` runs THE acceptance.
Acceptance stays **36/36 bit-exact** through every path.

## 1. Production adoption (excel_compile.c)

`xc_parse_ll` (atol-like: whitespace skip, sign, digit filter) is
replaced by `xc_fold` — the exe's conversion, FUN_006bd780 numeric case
0x006bde15..0x006bde31: `acc = acc*10 + (signed char)c - '0'` over EVERY
byte to the NUL (no whitespace skip / digit filter / '+' rule), 32-bit
wraparound, a single leading '-' negating the whole fold
(0x006bde39/0x006bde3e). All four numeric write sites route through it:
types 2/8 int, 3 word, 4/6 byte; type 26 keeps byte = off + aux/8,
bit = aux%8 and now mirrors BOTH helpers (0x00410b10 set on fold != 0,
0x00410b50 clear otherwise; on zeroed records the clear is a no-op, as
in the exe). Type 5 (conditional byte) remains unrepresented — no
descriptor of the 36 tables uses it. The registry arrays are untouched.

## 2. Rebind retirement (excel_compile_test.c)

md_patch()/md_rebind()/md_schema() and the XVA_FOLD_BYTE/XVA_FOLD_BIT
model callbacks are DELETED; the acceptance compiles the registry
schemas directly (`d2r_xc_schema_by_name`). x_fold + the 12 fold vectors
and the skills/misc fold fixtures stay as the unit-level pin of the
parse, now exercising the production writer. Checks: 81 → 75 (the six
rebind self-checks went with the rebind).

## 3. Makefile repoint (the w45 shadow retired)

`EXCEL_COMPILE_TEST_SRC := runtime/src/excel_compile_test.c
runtime/src/excel_compile.c` — the stale w45 draft
(tests/astra_wave45/excel_compile_test.c) has no live Makefile
reference left. Three make paths now run THE acceptance harness:
`make runtime` (runtime-module-excel_compile), `make test-excel-compile`
and its sanitizer twin. BEFORE this lane, the runtime slot printed the
w45 draft's `synthetic+registry: 26 checks`; AFTER it prints
`units: 75 checks, 0 failures` + `ACCEPTANCE 36/36 bit-exact`. The
block's historical "## Wave-46 registration" heading and no-argument
recipe bytes are preserved (w46/w51 registration-gate invariants).

## Verify

    gcc|clang -std=c11 -O1 -Wall -Wextra -Werror -Iruntime/include \
        -o canon runtime/src/excel_compile_test.c runtime/src/excel_compile.c
    ./canon    # units: 75 checks, 0 failures; ACCEPTANCE 36/36 bit-exact
    python3 -B tests/glm_wave2/excel_production_closure_test.py  # 14 tests OK
    python3 -B tests/glm_wave2/excel_microdigs_test.py           # 8 tests OK
    make poc test runtime ; python3 tools/repo_guard.py tree

Byte parity (fresh make-invoked run, gcc): all 36 emitted payloads
sha256-identical to build/glm2-txt-bin/run-001/bins/, including the two
former residual tables — misc 4c0b0e6c…==reference, skills
0b57ba62…==reference — and the seven adopted bytes verified in place
(misc rec45-47 0x13a/0x13b = 0xF0; skills rec159 byte 0x8 = 0x10).
ASan/UBSan clean; gcc and clang agree.

Known stale pins (pre-existing / expected, owner = root):
tests/glm_wave46/excel_registration_test.py: 6/9 pass; test_1 pins the
OLD link set and test_4/test_5 expect the w45 draft's
"synthetic: PASS" output — all three are the retirement's intended
effect (the focused runs themselves exit 0 and now execute the
canonical harness). Standalone suite, no make aggregate runs it.
`make test-excel-linkers` (manual opt-in, not in any aggregate) fails
to compile on this host's gcc: the w47 test file's own
`unused-but-set-variable` at excel_linker_test.c:127, reproducible
with or without this lane's changes (verified against a HEAD shadow).
