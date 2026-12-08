# EXCEL_MONSTATS2 — the recovered monstats2 selector + aggregate grammar

Lane `glm2-monstats2-aggregate` (wave 44 bench #13, r2), 2026-10-08.
Closes the monstats2 0x25 aggregate-byte residual of the excel→bin
compile path. monstats2 is bit-exact end to end; the excel acceptance
stands at 34/36 tables with two named non-formula micro-residuals
(misc 6 bytes, skills 1 byte — different lanes' residuals, out of
scope here).

## Ground truth (Game.exe 1.14d, sha 631066c1…)

Callback FUN_00657010 — the type-23 selector callback, invoked once
per monstats2 composite column (sel = 0..15 in column order HDv, TRv,
LGv, Rav, Lav, RHv, LHv, SHv, S1v..S8v), decompiled with the Ghidra
MCP service and confirmed against ALL 609 records of the real 1.14b
monstats2.bin (u32 count + 609 × 308 B records):

- record stride 308 (NOT cubemain's 328, NOT skilldesc's 288 —
  derived from the reference payload: 4 + 609·308 = 187,576 exactly)
- entry resets, whether or not the cell is NULL: count byte at
  0x15+sel = 0; the 12-byte component window at 0x26+12·sel = 0xFF×12
- cell prep: strip ONE leading '"'; every later '"' becomes NUL
  (observable behavior: truncate at the first following quote)
- comma tokens; an EMPTY token or a >4-char token ends the scan
  UNCOUNTED (act2male S1v trailing comma: 10 tokens, count 9); at
  most 12 codes stored (`0xb < n` break)
- each token is space-padded to a fourcc and probed against the
  compcode pool (compcode.txt 'code', distinct, first-wins); the
  probed byte lands at 0x26+12·sel+n, pool miss = 0xFF
- count byte = tokens stored, written AFTER the scan
- AGGREGATE (the closed residual): when sel == 15 (S8v) AND the cell
  is non-NULL, byte 0x25 = sum of (count−1) over all 16 count bytes
  0x15..0x24 with count > 1, clamped to 0xFE (unreachable under the
  12-token cap: 16×12 = 176). A NULL S8v cell leaves 0x25 at the
  record's zero-init.

## Implementation + proof

- C: `runtime/src/excel_compile_test.c`, the txtbin-lane harness
  (`x_callback` monstats2 branch), per the cubemain/formula succession
  pattern; `excel_compile.c` unchanged. gcc AND clang `-Wall -Wextra
  -Werror` clean; ASan/UBSan clean.
- Python: `tests/glm_wave2/excel_monstats2_test.py` re-derives the
  whole table compile independently (regex scalar parse, dict pools,
  split-based token scan, struct.pack) — the fleet cross-check.
- Byte parity (BEFORE regenerated from tracked HEAD): monstats2
  149/187,576 B differed (99.9206%) → 0 (100.0000%). The 149 were
  148× the 0x25 aggregate + 1× the act2male S1v count byte (the old
  scan counted the trailing-comma empty token).
- Acceptance: 33/36 → 34/36 bit-exact. Emitted monstats2.bin sha256
  == reference:
  9d605ca4a2039ce99d899a884fb6a44b4d6ad39d0286299bf5221472e8875d84.
- Three-way cross-check: python == C == reference at every one of the
  187,576 bytes (609 records); the aggregate rule verified per-record
  over all 609 (0 mismatches); 461 records carry aggregate 0, 148
  nonzero, max 49 (skeleton1).
