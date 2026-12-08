# EXCEL_MICRODIGS — the fold parse: misc 6 B + skills 1 B closed, 36/36

Lane `glm2-excel-microdigs` (wave 44 bench #33, the endgame excel lane),
2026-10-08. The excel→bin compile path is **36/36 bit-exact**: all 36
tables with a recovered schema emit bytes identical to the real 1.14b
reference payloads (build/glm2-txt-bin/run-001/bins/). Acceptance
history: 31/36 (txtbin-compiler) → 32/36 (cubemain) → 33/36 (formula)
→ 34/36 (monstats2-aggregate) → **36/36 (this lane)**.

## One root cause, two residuals

Both named residuals were the SAME mechanism: the exe's decimal
conversion in the record compiler FUN_006bd780 is NOT atol-like.
Disassembly 0x006bde15..0x006bde31 folds EVERY byte up to the NUL —
`acc = acc*10 + (signed char)c - '0'`, 32-bit wraparound, no whitespace
skip / digit filter / `+` rule — and a single leading `-` negates the
whole fold (0x006bde39 CMP 0x2d / 0x006bde3e NEG). The write dispatch
(0x006bde4f/0x006bde56, jump table 0x006be0f4, index bytes 0x006be10c =
type−2) stores per descriptor type: 2/8 int (0x006bde5d), 3 word
(0x006bdeed), 4/6 byte (0x006bde06), 5 conditional byte (0x006bde64),
26 bit set/clear (0x006bde7c) via FUN_00410b10/FUN_00410b50 with mask
tables 0x006ce268/0x006ce2e8 (byte dst + aux>>3, bit aux&7).

A whitespace-only cell therefore folds to nonzero: `" "` → 0x20−0x30 =
−16. That is both residuals:

1. **misc 6 bytes** — rec45-47 (KhalimEye/Heart/Brain) TMogMin/TMogMax
   (type 6, bytes 0x13a/0x13b) are `" "`; (char)−16 = 0xF0 = 240.
2. **skills 1 byte** — rec159 (MaggotEgg) `scroll` (type 26, aux 36 →
   bit 4 of byte 0x8) is `" "`; fold −16 ≠ 0 → SET bit → 0x10. The
   formula lane's "warp bit" guess is refuted: warp (aux 38 → bit 6)
   has 355 empty + 2 `"1"` cells, exact under both parses.
## The fold census (why this is safe)

tests/glm_wave2/excel_microdigs_test.py re-derives every numeric-bound
cell (types 2/3/4/6/8/26, schemas parsed independently out of the
registry): **279,724 cells, exactly 7 read differently under the fold
rule than under atol** — the seven residual cells above; no other byte
of any table can change. (No type-5 descriptor exists in the 36 tables;
the conditional-byte case is unreached.)

## Implementation

- Harness (runtime/src/excel_compile_test.c): `x_fold` + units (12 fold
  vectors, byte/bit write shapes, misc/skills model fixtures); the
  acceptance compiles misc + skills with rebind copies of their registry
  schemas routing TMogMin/TMogMax/scroll through callback writers that
  apply the recovered fold semantics. The three true exe types are
  6/6/26; the rebind is a MODEL, adopted only because the production
  writer (excel_compile.c `xc_parse_ll`) still atol-scans — the census
  proves it byte-identical to the fold rule on every real cell.
  excel_compile.c UNCHANGED (succession rule); adopting `x_fold` in
  `xc_write_col` is outbox PROPOSAL 1.
- Cross-check: per-record provenance — fold model vs reference bins at
  misc 0x13a/0x13b (all 151 records) and skills byte 0x8 (all 357
  records, all seven bit columns), and vs the C emission (three-way).
  Negative control: model→atol fails exactly the seven residual cells.

## Verify

    gcc|clang -std=c11 -O1 -Wall -Wextra -Werror -Iruntime/include \
        -o canon runtime/src/excel_compile_test.c runtime/src/excel_compile.c
    ./canon    # units: 81 checks, 0 failures; ACCEPTANCE 36/36 bit-exact
    python3 -B tests/glm_wave2/excel_microdigs_test.py   # 8 tests OK
    make poc test runtime ; python3 tools/repo_guard.py tree

Byte parity (BEFORE from tracked HEAD, gcc, shadow root): misc
6/64,028 B → 0 (sha256 4c0b0e6c…==reference); skills 1/204,208 B → 0
(0b57ba62…==reference).
