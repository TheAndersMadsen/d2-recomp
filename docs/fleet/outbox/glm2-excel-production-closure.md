# Outbox — glm2-excel-production-closure (wave 44 bench #40)

FILES: `runtime/src/excel_compile.c` (production fold adoption),
`runtime/src/excel_compile_test.c` (rebind retirement),
`Makefile` (EXCEL_COMPILE_TEST_SRC repoint + block comment),
`tests/glm_wave2/excel_production_closure_test.py` (new, owned),
`docs/fleet/EXCEL_PRODUCTION_CLOSURE.md`,
`docs/fleet/status/glm2-excel-production-closure.md`, this file.
Scratch/evidence under `build/glm2-excel-production-closure/`
(gcc/clang/ASan harness binaries, HEAD shadow compiler copy).

STATUS: LANDED. All three closures verified; the excel→bin vertical is
36/36 bit-exact with the fold parse in the PRODUCTION writer and THE
acceptance harness running under `make runtime`.

VERIFY (all commands re-run fresh this session, real output):

- BEFORE shadow proof: `make runtime-module-excel_compile` printed the
  stale w45 draft's `synthetic+registry: 26 checks, 0 failures`.
- Production adoption: `gcc|clang -std=c11 -O1 -Wall -Wextra -Werror
  -Iruntime/include -o canon runtime/src/excel_compile_test.c
  runtime/src/excel_compile.c && ./canon` →
  `units: 75 checks, 0 failures` + `ACCEPTANCE 36/36 bit-exact`
  (75 = 81 minus the six deleted rebind self-checks; gcc, clang and
  ASan/UBSan all clean and agreeing).
- Rebind retirement: `grep -n "md_patch\|md_rebind\|md_schema\|XVA_FOLD"
  runtime/src/excel_compile_test.c` → no matches; the acceptance
  resolves schemas through `d2r_xc_schema_by_name` (registry originals).
- Makefile repoint: `grep astra_wave45/excel_compile_test Makefile` →
  comment-only (retirement note); no live assignment/prerequisite/
  recipe references. AFTER: `make test-excel-compile`,
  `make test-excel-compile-sanitize` and
  `make runtime-module-excel_compile` all print
  `units: 75 checks, 0 failures` + `ACCEPTANCE 36/36 bit-exact`
  (+ `PASS runtime/excel_compile`).
- Census oracle: `python3 -B tests/glm_wave2/excel_microdigs_test.py`
  → Ran 8 tests, OK (the 279,724-cell census + per-record provenance
  re-derived against the adopted tree).
- Lane suite: `python3 -B
  tests/glm_wave2/excel_production_closure_test.py` → Ran 14 tests, OK
  (adoption greps + independent 7-cell re-derivation, retirement
  greps, repoint checks, oracle subprocess, make-invoked acceptance,
  36/36 sha256 parity, residual-byte probes).
- Make-invoked byte parity: fresh `make runtime-module-excel_compile`
  then sha256 over all 36 emitted payloads vs
  build/glm2-txt-bin/run-001/bins/ → 36/36 identical; misc
  4c0b0e6c…==reference, skills 0b57ba62…==reference (the
  EXCEL_MICRODIGS.md records); residual bytes in place (misc rec45-47
  0x13a/0x13b = 0xF0 ×6, skills rec159 byte 0x8 = 0x10).
- Full gates ×4: `make poc test runtime` exit 0 after the baseline and
  after EVERY edit (adoption / retirement / repoint; 33/33
  `PASS runtime/*` each); `python3 tools/repo_guard.py tree` → clean.

PROPOSALS (files not owned by this lane):

1. tests/glm_wave46/excel_registration_test.py (owner: terminal
   w46/w51 lanes → root): the repoint intentionally retires its pins.
   6/9 checks pass; to re-green, update (a) SOURCES to
   `("runtime/src/excel_compile_test.c", "runtime/src/excel_compile.c")`
   in test_1, and (b) test_4/test_5's expected output from
   `"synthetic: PASS"` to `"units: "` (or `"ACCEPTANCE 36/36
   bit-exact"`). The focused runs themselves already exit 0 and execute
   the canonical harness; the block marker, no-argument recipe bytes,
   sanitizer convention, failure propagation and mutation gates all
   still pass untouched. Standalone suite — no make aggregate runs it.
2. tests/astra_wave47/excel_linker_test.c (owner: w47/w50 registration
   successors → root): `make test-excel-linkers` fails to COMPILE on
   this host's gcc — `unused-but-set-variable` at
   excel_linker_test.c:127 (`d2r_excel_column d[]`), reproducible with
   this lane's changes reverted (verified against a HEAD shadow
   compiler copy), so PRE-EXISTING and unrelated to the repoint. Fix
   belongs to that file's owner: use `d` or drop it. Manual opt-in
   target, not in any aggregate; full gates unaffected.
3. docs/fleet/EXCEL_COMPILE.md + docs/fleet/EXCEL_MICRODIGS.md
   (owner: txtbin/microdigs lanes, terminal → root): both describe the
   rebind as a standing MODEL and carry the direct-cc caveat "make
   runtime's excel slot builds the stale w45 draft" — now historical;
   EXCEL_PRODUCTION_CLOSURE.md is the superseding record. A one-line
   "superseded by" pointer at each doc's Verify section would close the
   loop (doc-only, no code).

NEXT: the excel→bin vertical is closed end-to-end (production parse ==
harness model == census == reference bytes, exercised by make). The
microdigs outbox's follow-on stands: a D2Common .bin READER lane (parse
the 36 payloads back into rows) to unlock diffing future table edits;
plus a host-gcc sweep over registered manual opt-ins (PROPOSAL 2
class of pre-existing compile warnings) before the next audit.
