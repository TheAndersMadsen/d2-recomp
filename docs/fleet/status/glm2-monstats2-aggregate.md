# status — glm2-monstats2-aggregate (wave 44 bench #13, r2)

LANDED 2026-10-08. monstats2 is bit-exact end to end; the excel→bin
acceptance moved 33/36 → 34/36 tables.

- Residual closed: the monstats2 0x25 aggregate byte. Ground truth is
  the FUN_00657010 tail in Game.exe 1.14d (decompile under
  build/glm2-monstats2-aggregate/dec_00657010.json): on selector 15
  (S8v) with a non-NULL cell, byte 0x25 = Σ(count−1) over the 16
  selector count bytes 0x15..0x24 with count > 1, clamped 0xFE.
- Stride proven from the reference payload, not assumed: 308
  (4 + 609·308 = 187,576) — vs skilldesc 288 / cubemain 328.
- C edit: `runtime/src/excel_compile_test.c` monstats2 branch —
  selector scan rewritten to the decompiled semantics (reset before
  NULL guard; empty/>4-char token ends scan UNCOUNTED; 12-token cap;
  aggregate tail) + header-doc residual note updated. excel_compile.c
  untouched. gcc/clang -Wall -Wextra -Werror clean; ASan/UBSan clean.
- Byte parity: BEFORE (regenerated fresh from tracked HEAD this run)
  149/187,576 B differ (99.9206%) → AFTER 0 (100.0000%); the 149 =
  148× 0x25 + 1× act2male S1v count (rec 195, 0x1D: 10 → 9).
- Independent cross-check: `python3 -B
  tests/glm_wave2/excel_monstats2_test.py` → 20 tests OK incl. the
  three-way row python == C == reference (187,576 B, 609 records) and
  per-record aggregate provenance over all 609 records.
- Acceptance output: misc + skills FIRST-DIFF rows only, both named
  micro-residuals owned by other lanes' notes (TMogMin ' ' cells;
  MaggotEgg warp bit). Emitted monstats2 sha256 ==
  reference 9d605ca4a2039ce99d899a884fb6a44b4d6ad39d0286299bf5221472e8875d84.
- Gates (this run, real exits): make poc → 0; make test → 0 (93 ok);
  make runtime → 0 (PASS runtime/excel_compile); repo_guard tree →
  clean. Note: first attempt died in the 2026-10-08 server restart
  mid-`make test`; every step re-run fresh this session — the C edit
  and snapshots survived in the worktree and were re-verified, not
  trusted.
- Details: docs/fleet/EXCEL_MONSTATS2.md; report in
  docs/fleet/outbox/glm2-monstats2-aggregate.md.
