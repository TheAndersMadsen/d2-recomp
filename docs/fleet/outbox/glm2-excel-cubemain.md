# Outbox — glm2-excel-cubemain (wave 44)

FILES: `tests/glm_wave2/excel_cubemain_test.py` (new, owned),
`runtime/src/excel_compile_test.c` (succession edit — the C acceptance
harness where all type-23 callback grammar lives; see PROPOSALS 3),
`docs/fleet/EXCEL_CUBEMAIN.md`, `docs/fleet/status/glm2-excel-cubemain.md`,
this file. Scratch/evidence under `build/glm2-excel-cubemain/`
(reflink sandbox: 1.14b patch MPQ, fresh cubemain.txt/cubemain_ref.bin
extraction, 1.14d Game.exe copy for decompile).

STATUS: LANDED. The cubemain grammar residual is closed; the excel→bin
compile path emits the real 1.14b cubemain.bin byte-for-byte.

Evidence (all commands run, real output):

- Grammar ground truth: decompiled Game.exe 1.14d (sha 631066c1…)
  `FUN_00668600` (input, via 0x00669080) and `FUN_00668a90` (output,
  via 0x006690B0) with the Ghidra MCP service; every branch then
  confirmed against the 151-record reference payload. Headline
  recoveries: u16 flag words (inputs: items/itemtypes/nos/sock/eth/noe/
  uniq-upg/bas/exc/eli/nru; outputs: mod/sock/eth/uns/rem/reg/exc/eli/
  rep/rch + 8 for set-unique), `<5` head-length gate on pool lookups,
  itemtypes-before-items on inputs vs items-before-itemtypes on outputs,
  quality enum 1 low … 9 tmp with `set`=5 completing it, unique/set
  name resolution (pool id = row+1, registered pre-marker-filter),
  portals "Cow/Pandemonium/Pandemonium Finale Portal" = 1/2/3, pre=/suf=
  packing successive u16s at +0x0c/+0x12, set/unique output lvl byte at
  +0xb, unknown-tag-stops-scan.
- C path: `ACCEPTANCE 32/36 bit-exact` (gcc AND clang, `-Wall -Wextra
  -Werror` clean), `units: 35 checks, 0 failures`. cubemain's
  FIRST-DIFF line is gone from the acceptance output.
- Byte parity: BEFORE 325/49,532 B differed (99.3439% parity, 82/151
  records) — regenerated from the tracked HEAD harness to be exact;
  AFTER 0/49,532 (100.0000%), emitted sha256 == reference
  (a907396dc4c5e20eb3a1f0848ec9a525eae71486402fd640949feebb7e540fdd).
- Independent cross-check (the rule that caught the monstats2
  terminator bug): `python3 tests/glm_wave2/excel_cubemain_test.py` →
  22 tests OK, including the three-way row
  `python == C == reference (49532 bytes, 151 records)`. The Python
  side is structurally different (dict pools, pure span functions,
  struct.pack) and found one real fact the C path already encoded
  correctly (itemtypes pool = per-row overwrite, row-index valued).
- Gates: `make poc test runtime` → EXIT=0 (32 runtime modules PASS,
  0 FAIL); `python3 tools/repo_guard.py tree` → clean.

PROPOSALS (files not owned by this lane):

1. Formula-bytecode compiler (0x00611BD0/0x00611C70/0x00631530)
   remains the top residual: misc, skills, skilldesc (3 of the 4
   remaining DIFFs). Unchanged from the txtbin-compiler lane's
   proposal; this lane adds no new owner.
2. monstats2's 0x25 aggregate byte (rec0) is the last non-formula
   DIFF. The cubemain callback work suggests the same
   decompile-plus-data-diff recipe would close it quickly.
3. Ownership note for the orchestrator: the cubemain callback grammar
   lives in `runtime/src/excel_compile_test.c` (txtbin-compiler lane's
   file, landed/terminal). This lane edited it as the successor — the
   alternative (moving the grammar into excel_compile.c as built-in
   writers keyed by callback VA) would need the env to expose four more
   pool links; happy to do that refactor if the compiler lane prefers
   the grammar production-side. The w45 `test-excel-compile` target
   still compiles the stale tests/astra_wave45 draft (txtbin outbox
   PROPOSAL 4 stands).

NEXT: monstats2 0x25 aggregate (same recipe); then the formula
bytecode lane; loader-order RE at 0x00619300 if the string-pool work
for non-recovered tables is wanted.
