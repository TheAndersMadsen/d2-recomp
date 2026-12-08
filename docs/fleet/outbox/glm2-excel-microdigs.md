# Outbox — glm2-excel-microdigs (wave 44 bench #33, endgame excel lane)

FILES: `tests/glm_wave2/excel_microdigs_test.py` (new, owned),
`runtime/src/excel_compile_test.c` (succession edit — `x_fold`, units,
and the misc/skills acceptance rebind copies; carries the cubemain +
formula + monstats2 grammar unregressed, per the established pattern;
`excel_compile.c` UNCHANGED),
`docs/fleet/EXCEL_MICRODIGS.md`,
`docs/fleet/status/glm2-excel-microdigs.md`, this file.
Scratch/evidence under `build/glm2-excel-microdigs/` (reflink Game114d.exe
copy sha 631066c1…, FUN_006bd780 decompile + disassembly excerpts, the
bit-helper decompiles, a HEAD shadow root with the BEFORE emission,
before/after bin snapshots, gcc/clang/ASan harness binaries, FOLD_EVIDENCE.md).

STATUS: LANDED. Both named excel→bin residuals are closed by one
recovered rule; the compile path is **36/36 bit-exact**.

Evidence (all commands re-run fresh this session, real output):

- Mechanism 1/2 (misc 6 B): FUN_006bd780's numeric case is a FOLD, not
  atol — 0x006bde15..0x006bde31: `acc = acc*10 + (signed char)c - '0'`
  over EVERY byte to the NUL (no whitespace skip / digit filter / '+'),
  then one leading '-' negates (0x006bde39/0x006bde3e NEG). TMogMin/
  TMogMax (type 6 → byte write 0x006bde06) on rec45-47 `" "` cells:
  (char)−16 = 0xF0 = 240, exactly the reference bytes at 0x13a/0x13b.
- Mechanism 2/2 (skills 1 B): same fold drives the type-26 branch
  (0x006bde7c TEST EAX,EAX; nonzero → SET 0x00410b10, zero → CLEAR
  0x00410b50; byte dst+aux>>3, bit aux&7, masks 0x006ce268/0x006ce2e8).
  MaggotEgg rec159's bit-4 (0x10) at byte 0x8 comes from the **scroll**
  descriptor (type 26, aux 36 → bit 4) whose cell is `" "` — folds to
  −16 ≠ 0 → SET. The prior lane's 'warp' hypothesis is refuted by data:
  warp is 355×"" + 2×"1", bit 6, exact under both parses.
- Byte parity (BEFORE regenerated from tracked HEAD this run — git-show
  sources, shadow root, fresh run): misc 6/64,028 B (99.9906%) →
  0/64,028 (100.0000%); skills 1/204,208 B (99.9995%) → 0 (100.0000%).
  Emitted sha256 == reference: misc 4c0b0e6c2f888847b7a71225d15caf8708c
  1dd33a9cc8420b6cbbf594963bc1b; skills 0b57ba62b6b5c74be6a579adb932764
  1ecfe880ebc0c217d341c9d5bba89043b.
- Independent cross-check (fleet rule): `python3 -B
  tests/glm_wave2/excel_microdigs_test.py` → 8 tests OK — hand-derived
  fold vectors, THE CENSUS (279,724 numeric-bound cells across all 36
  tables; exactly 7 differ between fold and atol, all named), warp
  non-involvement, and per-record three-way provenance (fold model ==
  C emission == reference at misc 0x13a/0x13b over all 151 records and
  skills byte 0x8 over all 357 records × all 7 bit descriptors).
  Negative control: degenerating the Python model to atol fails
  EXACTLY (45,240,0)(46,240,0)(47,240,0) + (159,16,0) — the suite
  cannot mask the residuals it exists to catch.
- Gates: `make poc` → 0; `make test` → 0 (24 tests OK); `make runtime`
  → 0; `python3 tools/repo_guard.py tree` → clean. Direct harness:
  gcc AND clang `-Wall -Wextra -Werror` clean (81 checks, 0 failures,
  ACCEPTANCE 36/36) + ASan/UBSan clean run. Known standing shadow:
  make runtime's excel slot builds the stale w45 draft (Makefile lines
  ~1092) — the Makefile repoint remains with its owner; the canonical
  acceptance is the direct compile above (same caveat as the three
  predecessor lanes' reports).

PROPOSALS (files not owned by this lane):

1. excel_compile.c (owner: txtbin-compiler lane, terminal; root to
   route): adopt the fold parse in `xc_write_col` — replace the
   `xc_parse_ll` call for types 2/3/4/6/8/26 with the recovered fold
   (a 10-line change mirroring harness `x_fold`, incl. the type-26
   set/clear on fold != 0). The census proves this changes exactly the
   7 residual bytes; after it lands, the harness's md_patch() rebind
   copies + XVA_FOLD_* callbacks can be deleted (they are a documented
   MODEL of the true types 6/6/26 until then).
2. Makefile (build-rules owner): repoint EXCEL_COMPILE_TEST_SRC from
   tests/astra_wave45/excel_compile_test.c to
   runtime/src/excel_compile_test.c so `make runtime` runs THE
   acceptance (carried from the txtbin lane's report, still open).

NEXT: the excel→bin vertical is closed at 36/36. Natural follow-ons:
(1) adopt PROPOSAL 1 to move the fold parse into the production writer
and retire the harness rebind; (2) a D2Common .bin READER lane (parse
the 36 payloads back into rows — the inverse of this now-proven
compiler) to unlock diffing arbitrary future table edits.
