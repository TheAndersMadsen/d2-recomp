# status — glm2-excel-cubemain (wave 44)

Lane: close the cubemain grammar residual in the excel→bin compile path.
Successor lane to glm2-txtbin-compiler (landed 31/36; cubemain was one
of the two non-formula residuals).

## State: LANDED (cubemain bit-exact, 32/36 tables)

- Grammar recovered from Game.exe 1.14d FUN_00668600 (input writer) +
  FUN_00668a90 (output writer), decompiled via Ghidra and validated
  against all 151 records of the real 1.14b cubemain.bin.
- C compile path: runtime/src/excel_compile_test.c cubemain callbacks
  rewritten to the recovered grammar (succession edit into the
  txtbin-compiler lane's harness — the module where all type-23
  grammar lives by design; excel_compile.c itself needed NO changes).
- Independent cross-check (fleet rule): tests/glm_wave2/excel_cubemain_test.py
  re-derives the whole table with a structurally different Python
  implementation; three-way agreement python == C == reference.
- Byte parity: 325/49,532 B differed before (82/151 records) → 0/49,532
  after; emitted sha256 == reference sha256 (a907396d…).

## Verify

    gcc|clang -std=c11 -Wall -Wextra -Werror -DXC_REPO="<repo>" \
        -Iruntime/include -o /tmp/xc runtime/src/excel_compile_test.c \
        runtime/src/excel_compile.c && /tmp/xc
      → units: 35 checks, 0 failures; ACCEPTANCE 32/36 bit-exact
    python3 tests/glm_wave2/excel_cubemain_test.py   # 22 tests
    make poc test runtime                            # exit 0
    python3 tools/repo_guard.py tree                 # clean

## Sandbox / provenance

build/glm2-excel-cubemain/ (gitignored): reflink-copied 1.14b patch
MPQ, cubemain.txt + cubemain_ref.bin re-extracted fresh (hash matches
the glm2-txt-bin corpus), 1.14d Game.exe copy used for the decompile.
No game bytes in tracked files.

## Remaining (out of this lane's scope)

Formula-bytecode DIFFs (misc rec0 calc1, skilldesc rec6 desccalca1,
skills rec7 EDmgSymPerCalc) and the monstats2 0x25 aggregate byte —
see EXCEL_COMPILE.md / glm2-txtbin-compiler proposals.
