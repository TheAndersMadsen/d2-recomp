# Outbox — glm2-monstats2-aggregate (wave 44 bench #13, r2)

FILES: `tests/glm_wave2/excel_monstats2_test.py` (new, owned),
`runtime/src/excel_compile_test.c` (succession edit — the monstats2
selector branch of `x_callback` + header residual note; carries the
cubemain + formula-grammar harness unregressed, per the established
pattern; `excel_compile.c` unchanged),
`docs/fleet/EXCEL_MONSTATS2.md`, `docs/fleet/status/glm2-monstats2-aggregate.md`,
this file. Scratch/evidence under `build/glm2-monstats2-aggregate/`
(reflink Game114d.exe copy, FUN_00657010 decompile JSON, HEAD-shadow
before-emission + after-emission snapshots, gcc/clang/ASan harness
binaries, the prior attempt's test partial this run finalized).

STATUS: LANDED. The monstats2 0x25 aggregate byte is closed;
monstats2 is bit-exact end to end; the excel→bin compile path stands
at 34/36 tables (residuals: misc 6 bytes + skills 1 byte, both named,
both non-formula, out of scope).

Evidence (all commands re-run fresh this session, real output):

- Recipe carried from the formula lane, applied: diff FULL records
  first, attribute columns after; derive monstats2's real stride from
  the reference bin — 4 + 609·308 = 187,576 exactly (stride 308;
  skilldesc is 288, cubemain 328 — checked, not assumed).
- Grammar ground truth: FUN_00657010 decompiled (build/glm2-
  monstats2-aggregate/dec_00657010.json): entry resets count 0x15+sel
  and window 0x26+12·sel to 0xFF×12 BEFORE the NULL guard; quote
  strip/truncate; comma scan where an empty or >4-char token ends the
  scan UNCOUNTED; ≤12 codes; fourcc space-pad + compcode-pool probe
  (miss 0xFF); count written after the scan; sel==15 with a non-NULL
  cell writes 0x25 = Σ(count−1) over counts 0x15..0x24 with count>1,
  clamp 0xFE (unreachable: 16·12 = 176). Every branch confirmed
  against ALL 609 reference records: aggregate rule 0 mismatches.
- Byte parity (BEFORE regenerated from tracked HEAD this run via a
  HEAD-shadow harness in build/glm2-monstats2-aggregate/): monstats2
  149/187,576 B differ (99.9206% parity) → 0 (100.0000%). The 149 =
  148× the 0x25 aggregate byte + 1× act2male S1v count (rec 195 off
  0x1D: old scan counted the trailing-comma empty token, exe gives
  9). Acceptance 33/36 → 34/36; emitted monstats2 sha256 == reference
  (9d605ca4a2039ce99d899a884fb6a44b4d6ad39d0286299bf5221472e8875d84).
- Independent cross-check (fleet rule): `python3 -B
  tests/glm_wave2/excel_monstats2_test.py` → 20 tests OK, including
  the three-way row `python == C == reference (187576 bytes, 609
  records)` plus per-record 0x25 provenance over all 609. The Python
  side is structurally different (regex scalar parse, dict pools,
  split-based scan, struct.pack).
- Gates: `make poc` EXIT=0; `make test` EXIT=0 (93 ok, 0 FAIL);
  `make runtime` EXIT=0 (PASS runtime/excel_compile);
  `python3 tools/repo_guard.py tree` → clean. gcc AND clang
  -Wall -Wextra -Werror clean; ASan/UBSan clean run.
- Relaunch honesty: the r1 attempt died in the 2026-10-08 server
  restart mid-`make test` (gate.log). Its C edit + snapshots survived
  uncommitted in the worktree; this run re-verified each from scratch
  (rebuilt all harness variants, regenerated the HEAD baseline,
  re-ran every gate) rather than trusting the stash. One lesson from
  the re-verification: a -DXC_REPO relative shadow-root binary must
  run with the matching cwd — the first HEAD rerun "failed" purely on
  that, worth remembering for before/after recipes.

PROPOSALS (files not owned by this lane): none new. The two standing
micro-digs remain as the formula lane left them (misc TMogMin/TMogMax
whitespace rule; skills rec159 warp bit-4 source) — after those, the
excel→bin path is bit-exact for all 36 tables.

NEXT: nothing left in this lane; the two micro-digs above are the
only named excel residuals.
